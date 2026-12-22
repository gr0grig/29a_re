/*
 * 29A issue #6 - reader (and, with READER_ISSUE = 7, issue #7).
 * "29A Reader, coded by GriYo"
 * Reconstructed from (Visual C++ 6, not packed; SHA-1)
 *   29A-6.EXE  0491c4dc9a6bbae28700c2528d55388ba49cb0b0
 *   29A-7.EXE  8e475d0007239d9b12462aa74a6d6c4d5b328a5e
 * The issue 7 file is the issue 6 binary with the title changed and one hand
 * made patch, 31 bytes in all; see open_link().
 *
 * Successor of the issue 5 reader: no fade-in, the window placement is kept in
 * CONFIG\READER.INI, and CONFIG\SECRET.DLL takes over the main window as the
 * "secret area" (key G or left icon).  Key S or the right icon asks for the
 * password of the encrypted article CONFIG\SDATA.29A.
 */
#ifndef READER_ISSUE
#define READER_ISSUE 6
#endif
#include <windows.h>
#include <commctrl.h>
#include <richedit.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "resource.h"
#include "blowfish.h"
#include "xaplayer.h"
#include "../win32/port_files.h"
#include "../win32/ui_scale.h"

#define WINDOW_CLASS   "Reader29AWndClass"
#if READER_ISSUE == 7
#define ISSUE_TITLE    "29A issue #7"
#else
#define ISSUE_TITLE    "29A issue #6"
#endif
#define INI_SECTION    "29AIssue"
#define MIN_WIDTH      640
#define MIN_HEIGHT     480
#define MAX_ARTICLES   255
#define NO_ARTICLE     (-1)

#define ID_INDEX       1000             /* "Index" button        */
#define ID_ABOUT       0x9c41           /* system menu           */
#define ID_TRAY        101
#define WM_TRAY        (WM_USER + 1)
#define ICON_SIZE      32               /* secret icons, bottom right */
#define SETTINGS       "Settings"

enum { STATE_INDEX = 0, STATE_ARTICLE = 1, STATE_SECRET_AREA = 3 };

/* Fixed nodes of the index tree */
enum {
    NODE_INDEX, NODE_EDITORIAL, NODE_ARTICLES, NODE_UTILITIES, NODE_VIRUSES,
    NODE_WIN9X, NODE_WINNT, NODE_WIN32, NODE_MISC, NODE_COUNT
};

static char       password[28];                 /* 0040fd18 */
static int        state;                        /* 0040fd38 */
static BOOL       have_richedit20;              /* 0040fd3c */
static HTREEITEM  nodes[NODE_COUNT + 2];        /* 0040fd40; + 2: see load_index() */
static HWND       header_window;                /* 0040fd64 */
static HIMAGELIST tree_images;                  /* 0040fd68 */
static char       secret_path[MAX_PATH + 20];   /* 0040fd6c */
static HWND       tree_window;                  /* 0040fe70 */
static HWND       index_button;                 /* 0040fe74 */
static HWND       main_window;                  /* 0040fe78 */
static char       secret_dll_path[MAX_PATH + 20]; /* 0040fe7c */
static HMODULE    secret_dll;                   /* 0040ff80 */
static HFONT      ui_font;                      /* 0040ff84 */
static char       bitmap_path[MAX_PATH + 20];   /* 0040ff88 */
static BITMAP     bitmap_info;                  /* 00410090 */
static HWND       secret_mark;                  /* 004100a8: static "secret", no such bitmap here */
static HINSTANCE  app_instance;                 /* 004100b0 */
static HMODULE    richedit_dll;                 /* 004100b4 */
static HPALETTE   bitmap_palette;               /* 0041014c */
static char       ini_path[MAX_PATH + 20];      /* 00410154 */
static WNDPROC    old_tree_proc;                /* 00410260 */
static DWORD      start_time;                   /* 00410268, not used */
static XaPlayer  *music;                        /* 0041026c */
static HWND       text_window;                  /* 00410270 */
static HBITMAP    background;                   /* 00410274 */
static char       music_path[MAX_PATH + 20];    /* 00410278 */

/* Exports of CONFIG\SECRET.DLL, all __cdecl (the callers clean the stack). */
static void (__cdecl *secret_area_init)(void);                       /* 004100ac */
static void (__cdecl *secret_area_draw)(HDC, int, int, int, int);    /* 00410258 */
static void (__cdecl *secret_area_tick)(HWND);                       /* 0041025c */
static void (__cdecl *secret_area_key)(HWND, WPARAM);                /* 00410264 */
static void (__cdecl *secret_area_close)(void);                      /* 0041037c */

static void show_child(HWND window, BOOL visible)
{
    ShowWindow(window, visible ? SW_SHOW : SW_HIDE);
    EnableWindow(window, visible);
}

/* 00403cf0 */
static void layout(int width, int height)
{
    const UINT keep = SWP_NOZORDER | SWP_NOREDRAW | SWP_NOACTIVATE;
    static const int icons[3] = { IDI_READER, IDI_FOLDER, IDI_ARTICLE };

    if (scale_ui(width, height, app_instance, tree_window, old_tree_proc, &tree_images, icons, 32, text_window)) {
        HFONT old_font = ui_font;
        ui_font = scaled_font("Tahoma", 24);
        SendMessageA(header_window, WM_SETFONT, (WPARAM)ui_font, FALSE);
        SendMessageA(index_button, WM_SETFONT, (WPARAM)ui_font, FALSE);
        DeleteObject(old_font);
    }

    SetWindowPos(tree_window, NULL, 0, 0, width - 60, height - 60, keep | SWP_NOMOVE);
    SetWindowPos(secret_mark, NULL, width - 14, height - 14, 0, 0, keep | SWP_NOSIZE);
    SetWindowPos(header_window, NULL, 0, 0, width, scaled(50), keep | SWP_NOMOVE);
    SetWindowPos(index_button, NULL, width - scaled(80), scaled(5), scaled(75), scaled(40), keep);
    SetWindowPos(text_window, NULL, 0, scaled(50), width, height - scaled(50), keep);
    InvalidateRect(main_window, NULL, TRUE);
}

static void layout_to_client(void)
{
    RECT rect;
    GetClientRect(main_window, &rect);
    layout(rect.right - rect.left, rect.bottom - rect.top);
}

/* this sequence is repeated inline in the original */
static void show_article_view(void)
{
    show_child(tree_window, FALSE);
    show_child(secret_mark, FALSE);
    show_child(text_window, TRUE);
    show_child(header_window, TRUE);
    show_child(index_button, TRUE);
    SetFocus(text_window);
    layout_to_client();
}

/* 004032b0 */
static BOOL load_bitmap(const char *file, HBITMAP *bitmap, HPALETTE *palette)
{
    RGBQUAD colors[256];
    LOGPALETTE *log_palette;
    HGDIOBJ old;
    HDC dc;
    int i;

    *bitmap = NULL;
    *palette = NULL;
    *bitmap = LoadImageA(NULL, file, IMAGE_BITMAP, 0, 0,
                         LR_CREATEDIBSECTION | LR_DEFAULTSIZE | LR_LOADFROMFILE);
    if (*bitmap == NULL)
        return FALSE;
    GetObjectA(*bitmap, sizeof bitmap_info, &bitmap_info);
    if (bitmap_info.bmBitsPixel * bitmap_info.bmPlanes <= 8) {
        dc = CreateCompatibleDC(NULL);
        old = SelectObject(dc, *bitmap);
        GetDIBColorTable(dc, 0, 256, colors);
        log_palette = malloc(sizeof(LOGPALETTE) + 256 * sizeof(PALETTEENTRY));
        log_palette->palVersion = 0x300;
        log_palette->palNumEntries = 256;
        for (i = 0; i < 256; i++) {
            log_palette->palPalEntry[i].peRed = colors[i].rgbRed;
            log_palette->palPalEntry[i].peGreen = colors[i].rgbGreen;
            log_palette->palPalEntry[i].peBlue = colors[i].rgbBlue;
            log_palette->palPalEntry[i].peFlags = 0;
        }
        *palette = CreatePalette(log_palette);
        free(log_palette);
        SelectObject(dc, old);
        DeleteDC(dc);
    } else {
        dc = GetDC(NULL);
        *palette = CreateHalftonePalette(dc);
        ReleaseDC(NULL, dc);
    }
    return TRUE;
}

/* 00403400: tree view drawn off screen, OR-ed with the stretched background */
static void paint_tree(void)
{
    RECT clip, client;
    HDC dc, back_dc, image_dc;
    HBITMAP back_bitmap;
    HGDIOBJ old_back, old_image;

    if (state != STATE_INDEX)
        return;
    dc = GetDC(tree_window);
    GetClipBox(dc, &clip);
    GetClientRect(tree_window, &client);
    back_dc = CreateCompatibleDC(dc);
    back_bitmap = CreateCompatibleBitmap(dc, client.right - client.left, client.bottom - client.top);
    old_back = SelectObject(back_dc, back_bitmap);
    image_dc = CreateCompatibleDC(dc);
    old_image = SelectObject(image_dc, background);
    if (GetDeviceCaps(dc, RASTERCAPS) & RC_PALETTE) {
        SelectPalette(dc, bitmap_palette, FALSE);
        RealizePalette(dc);
        SelectPalette(image_dc, bitmap_palette, FALSE);
    }
    CallWindowProcA(old_tree_proc, tree_window, WM_PAINT, (WPARAM)back_dc, 0);
    StretchBlt(back_dc, client.left, client.top, client.right - client.left, client.bottom - client.top,
               image_dc, 0, 0, bitmap_info.bmWidth, bitmap_info.bmHeight, SRCPAINT);
    BitBlt(dc, clip.left, clip.top, clip.right - clip.left, clip.bottom - clip.top,
           back_dc, clip.left, clip.top, SRCCOPY);
    SelectObject(image_dc, old_image);
    DeleteDC(image_dc);
    SelectObject(back_dc, old_back);
    DeleteObject(back_bitmap);
    DeleteDC(back_dc);
    ReleaseDC(tree_window, dc);
}

/* 00404050: subclass of the tree view */
static LRESULT CALLBACK tree_window_proc(HWND window, UINT msg, WPARAM wparam, LPARAM lparam)
{
    PAINTSTRUCT ps;
    RECT update;

    switch (LOWORD(msg)) {
    case WM_PAINT:
        if (GetUpdateRect(tree_window, &update, TRUE)) {
            BeginPaint(tree_window, &ps);
            paint_tree();
            EndPaint(tree_window, &ps);
        }
        break;                                  /* falls into the original handler too */
    case WM_ERASEBKGND:
        return 1;
    }
    return CallWindowProcA(old_tree_proc, window, LOWORD(msg), LOWORD(wparam), lparam);
}

/* 00404400: black background and the two "secret" icons */
static void paint_index_background(void)
{
    RECT client;
    HDC dc;

    GetClientRect(main_window, &client);
    dc = GetDC(main_window);
    BitBlt(dc, client.left, client.top, client.right - client.left, client.bottom - client.top,
           NULL, 0, 0, BLACKNESS);
    DrawIcon(dc, client.right - 2 * ICON_SIZE, client.bottom - ICON_SIZE,
             LoadIconA(app_instance, MAKEINTRESOURCEA(IDI_SECRET_AREA)));
    DrawIcon(dc, client.right - ICON_SIZE, client.bottom - ICON_SIZE,
             LoadIconA(app_instance, MAKEINTRESOURCEA(IDI_PASSWORD)));
    ReleaseDC(main_window, dc);
}

/* 00403f90 */
static DWORD CALLBACK stream_in(DWORD_PTR file, LPBYTE buffer, LONG size, LONG *done)
{
    ReadFile((HANDLE)file, buffer, size, (LPDWORD)done, NULL);
    return *done <= size ? 0 : *done;
}

/* 00403fc0 */
static HTREEITEM add_tree_item(char *text, HTREEITEM parent, UINT item_state, int image, LPARAM article)
{
    TVINSERTSTRUCTA insert;

    if (parent == NULL) {
        insert.hParent = TVI_ROOT;
        insert.hInsertAfter = TVI_ROOT;
    } else {
        insert.hParent = parent;
        insert.hInsertAfter = TVI_LAST;
    }
    insert.item.mask = TVIF_TEXT | TVIF_IMAGE | TVIF_PARAM | TVIF_STATE | TVIF_SELECTEDIMAGE;
    insert.item.state = item_state;
    insert.item.stateMask = 0x70;
    insert.item.pszText = text;
    insert.item.cchTextMax = (int)strlen(text);
    insert.item.iImage = image;
    insert.item.iSelectedImage = image;
    insert.item.lParam = article;
    return (HTREEITEM)SendMessageA(tree_window, TVM_INSERTITEMA, 0, (LPARAM)&insert);
}

static BOOL read_ini(const char *format, int article, char *value, DWORD size)
{
    char key[64];
    sprintf(key, format, article);
    GetPrivateProfileStringA(INI_SECTION, key, "*", value, size, ini_path);
    return value[0] != '*';
}

/* Second half of 00403580: fixed sections, then the articles of READER.INI */
static BOOL load_index(void)
{
    static const struct { char *text; int parent; UINT item_state; int image; } fixed[NODE_COUNT] = {
        { "Index",                  -1,           0x70, 0 },
        { "Editorial",              NODE_INDEX,   TVIS_BOLD, 1 },
        { "Articles",               NODE_INDEX,   TVIS_BOLD, 1 },
        { "Utilities",              NODE_INDEX,   TVIS_BOLD, 1 },
        { "Viruses",                NODE_INDEX,   TVIS_BOLD, 1 },
        { "Windows 95 / 98 / Me",   NODE_VIRUSES, TVIS_BOLD, 1 },
        { "Windows NT / 2000",      NODE_VIRUSES, TVIS_BOLD, 1 },
        { "Win32",                  NODE_VIRUSES, TVIS_BOLD, 1 },
        { "Misc viruses and worms", NODE_VIRUSES, TVIS_BOLD, 1 }
    };
    char title[256], author[256], label[768], key[64];
    int i, section;

    for (i = 0; i < NODE_COUNT; i++) {
        nodes[i] = add_tree_item(fixed[i].text, fixed[i].parent < 0 ? NULL : nodes[fixed[i].parent],
                                 fixed[i].item_state, fixed[i].image, NO_ARTICLE);
        if (nodes[i] == NULL)
            return FALSE;
    }
    for (i = 0; i < MAX_ARTICLES; i++) {
        if (!read_ini("TITLE%02d", i, title, sizeof title) ||
            !read_ini("AUTHOR%02d", i, author, sizeof author))
            break;
        sprintf(key, "SECTION%02d", i);
        section = GetPrivateProfileIntA(INI_SECTION, key, -1, ini_path);
        if (section == -1 || section > 8)
            break;
        sprintf(label, "%s (%s)", title, author);
        /* "Viruses" itself is skipped.  Sections 7 and 8 pass the check but lie
           behind the last node: the original reads the next two globals. */
        if (add_tree_item(label, nodes[section < 3 ? section + 1 : section + 2], 0, 2, i) == NULL)
            break;
    }
    return TRUE;
}

/* 00403d90 */
static BOOL open_article(int article, const char *section)
{
    char title[256], author[256], file[260], text[768];
    EDITSTREAM stream;
    POINT origin;
    OFSTRUCT of;
    HANDLE handle;

    if (!read_ini("TITLE%02d", article, title, 256) || !read_ini("AUTHOR%02d", article, author, 256))
        return FALSE;
    sprintf(text, "%s... %s\nBy %s", section, title, author);
    SetWindowTextA(header_window, text);
    if (!read_ini("FILE%02d", article, file, 256) || GetCurrentDirectoryA(MAX_PATH, text) == 0)
        return FALSE;
    strcat(text, file);                         /* FILEnn starts with '\' */
    handle = (HANDLE)OpenFile(text, &of, OF_READ);
    if (handle == NULL)                         /* sic: failure is HFILE_ERROR */
        return FALSE;
    origin.x = 0;
    origin.y = 0;
    SendMessageA(text_window, EM_SETSCROLLPOS, 0, (LPARAM)&origin);
    stream.dwCookie = (DWORD_PTR)handle;
    stream.dwError = 0;
    stream.pfnCallback = stream_in;
    SendMessageA(text_window, EM_STREAMIN, SF_TEXT, (LPARAM)&stream);
    CloseHandle(handle);
    return TRUE;
}

/* 00404150: decrypt SDATA.29A; the right password yields a text starting with "****" */
static BOOL open_secret_article(void)
{
    DWORD size, done;
    HANDLE file;
    Blowfish *cipher;
    char *text;
    BOOL ok;

    if (password[0] == '\0')
        return FALSE;
    file = CreateFileA(secret_path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                       FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return FALSE;
    size = GetFileSize(file, NULL);
    if (size == INVALID_FILE_SIZE ||
        (text = VirtualAlloc(NULL, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)) == NULL) {
        CloseHandle(file);
        return FALSE;
    }
    ok = ReadFile(file, text, size + 0x40, &done, NULL);        /* sic: size + 0x40 */
    CloseHandle(file);
    if (ok && done == size) {
        cipher = blowfish_new();
        blowfish_set_key(cipher, (unsigned char *)password, (int)strlen(password));
        if (size & 1)
            size++;
        /* one block more than needed is decrypted */
        blowfish_decode(cipher, (unsigned char *)text, (unsigned char *)text, (int)size / 8 * 8 + 8);
        blowfish_delete(cipher);
        if (memcmp(text, "****", 4) == 0) {
            state = STATE_ARTICLE;
            SetWindowTextA(text_window, text + 4);
            show_article_view();
            SetWindowTextA(header_window, "Secret area");
            VirtualFree(text, 0, MEM_RELEASE);          /* original flags: 0xc000 */
            return TRUE;
        }
    }
    VirtualFree(text, 0, MEM_RELEASE);
    return FALSE;
}

/* 004040e0 */
static INT_PTR CALLBACK password_dialog_proc(HWND dialog, UINT msg, WPARAM wparam, LPARAM lparam)
{
    (void)lparam;
    if (msg == WM_INITDIALOG)
        return TRUE;
    if (msg != WM_COMMAND)
        return FALSE;
    if (LOWORD(wparam) == IDOK) {
        GetDlgItemTextA(dialog, IDC_PASSWORD, password, sizeof password);
        EndDialog(dialog, IDOK);
    } else if (LOWORD(wparam) == IDCANCEL) {
        EndDialog(dialog, IDCANCEL);
    }
    return TRUE;
}

/* 00403580: WM_CREATE */
static BOOL on_create(void)
{
    char edit_class[32];
    CHARFORMAT2A format;
    LOGFONTA font;
    HMENU menu;

    music = xaplayer_new(app_instance);
    if (music != NULL) {
        control_message_send(music->player, XA_MSG_COMMAND_INPUT_OPEN, music_path);
        control_message_send(music->player, XA_MSG_COMMAND_PLAY);
    }
    if (!load_bitmap(bitmap_path, &background, &bitmap_palette)) {
        MessageBoxA(NULL, "Failed to load background image", "Error", MB_ICONHAND);
        return FALSE;
    }
    ZeroMemory(&font, sizeof font);
    font.lfHeight = 24;
    font.lfWeight = 200;
    lstrcpyA(font.lfFaceName, "Tahoma");
    ui_font = CreateFontIndirectA(&font);

    tree_images = ImageList_Create(16, 16, ILC_MASK, 1, 1);
    ImageList_SetBkColor(tree_images, CLR_NONE);
    ImageList_ReplaceIcon(tree_images, -1, LoadIconA(app_instance, MAKEINTRESOURCEA(IDI_READER)));
    ImageList_ReplaceIcon(tree_images, -1, LoadIconA(app_instance, MAKEINTRESOURCEA(IDI_FOLDER)));
    ImageList_ReplaceIcon(tree_images, -1, LoadIconA(app_instance, MAKEINTRESOURCEA(IDI_ARTICLE)));

    header_window = CreateWindowExA(0, "STATIC", "", WS_CHILD, 0, 0, 0, 0,
                                    main_window, NULL, app_instance, NULL);
    SendMessageA(header_window, WM_SETFONT, (WPARAM)ui_font, TRUE);
    index_button = CreateWindowExA(0, "BUTTON", "Index", WS_CHILD | BS_CENTER, 0, 0, 0, 0,
                                   main_window, (HMENU)ID_INDEX, app_instance, NULL);
    SendMessageA(index_button, WM_SETFONT, (WPARAM)ui_font, TRUE);
    secret_mark = CreateWindowExA(0, "STATIC", "secret", WS_CHILD | SS_BITMAP, 0, 0, 0, 0,
                                  main_window, NULL, app_instance, NULL);

    tree_window = CreateWindowExA(0, WC_TREEVIEWA, "",
                                  WS_CHILD | WS_VISIBLE | TVS_HASLINES | TVS_LINESATROOT | TVS_TRACKSELECT |
                                  TVS_SINGLEEXPAND | TVS_NOSCROLL,
                                  25, 25, 0, 0, main_window, NULL, app_instance, NULL);
    if (tree_window == NULL)
        return FALSE;
    SendMessageA(tree_window, TVM_SETINDENT, 32, 0);
    SendMessageA(tree_window, TVM_SETIMAGELIST, TVSIL_NORMAL, (LPARAM)tree_images);
    SendMessageA(tree_window, TVM_SETBKCOLOR, 0, RGB(0, 0, 0));
    SendMessageA(tree_window, TVM_SETTEXTCOLOR, 0, RGB(255, 255, 255));
    SendMessageA(tree_window, TVM_SETLINECOLOR, 0, RGB(200, 200, 200));
    SendMessageA(tree_window, TVM_SETINSERTMARKCOLOR, 0, RGB(255, 255, 255));
    old_tree_proc = (WNDPROC)SetWindowLongPtrA(tree_window, GWLP_WNDPROC, (LONG_PTR)tree_window_proc);

    strcpy(edit_class, have_richedit20 ? "RichEdit20A" : "RichEdit");
    text_window = CreateWindowExA(0, edit_class, "", WS_CHILD | WS_VSCROLL | ES_READONLY | ES_MULTILINE,
                                  0, 50, 0, 0, main_window, NULL, app_instance, NULL);
    if (text_window == NULL)
        return FALSE;
    SendMessageA(text_window, EM_SETOPTIONS, ECOOP_OR, ECO_AUTOWORDSELECTION | ECO_AUTOVSCROLL);
    SendMessageA(text_window, EM_SETEVENTMASK, 0, ENM_LINK | ENM_MOUSEEVENTS);
    SendMessageA(text_window, EM_SETBKGNDCOLOR, 0, RGB(0, 0, 0));
    if (have_richedit20) {
        SendMessageA(text_window, EM_SETTEXTMODE, TM_RICHTEXT, 0);
        SendMessageA(text_window, EM_AUTOURLDETECT, TRUE, 0);
        SendMessageA(text_window, EM_CANREDO, 0, 0);
    }
    ZeroMemory(&format, sizeof format);         /* not cleared in the original */
    format.cbSize = have_richedit20 ? sizeof(CHARFORMAT2A) : sizeof(CHARFORMATA);
    format.dwMask = CFM_SIZE | CFM_COLOR | CFM_FACE | CFM_CHARSET |
                    CFM_BOLD | CFM_ITALIC | CFM_UNDERLINE | CFM_STRIKEOUT;
    format.yHeight = 170;
    format.crTextColor = RGB(255, 255, 255);
    format.bCharSet = DEFAULT_CHARSET;
    lstrcpyA(format.szFaceName, "Lucida console");
    SendMessageA(text_window, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&format);

    if (!load_index())
        return FALSE;
    menu = GetSystemMenu(main_window, FALSE);
    if (menu != NULL) {
        AppendMenuA(menu, MF_SEPARATOR, 0, NULL);
        AppendMenuA(menu, MF_STRING, ID_ABOUT, "About 29A reader");
    }
    return TRUE;
}

static void save_setting(const char *key, int value)
{
    char text[256];
    sprintf(text, "%d", value);
    WritePrivateProfileStringA(SETTINGS, key, text, ini_path);
}

/* 004028a0 */
static void cleanup(void)
{
    WINDOWPLACEMENT placement;                  /* sic: .length is never set */
    NOTIFYICONDATAA icon;

    if (GetWindowPlacement(main_window, &placement)) {
        const RECT *r = &placement.rcNormalPosition;
        save_setting("posx", r->left);
        save_setting("posy", r->top);
        save_setting("width", r->right - r->left);
        save_setting("height", r->bottom - r->top);
        save_setting("status", placement.showCmd);
    }
    if (state == STATE_SECRET_AREA)
        secret_area_close();
    if (ui_font != NULL)
        DeleteObject(ui_font);
    icon.cbSize = NOTIFYICONDATAA_V1_SIZE;
    icon.hWnd = main_window;
    icon.uID = ID_TRAY;
    Shell_NotifyIconA(NIM_DELETE, &icon);
    if (secret_dll != NULL)
        FreeLibrary(secret_dll);
    if (music != NULL) {
        control_message_send(music->player, XA_MSG_COMMAND_STOP);
        control_message_send(music->player, XA_MSG_COMMAND_INPUT_CLOSE);
        xaplayer_delete(music);
    }
}

/* 00403250: click on the tray icon toggles the window */
static void on_tray(WPARAM id, LPARAM event)
{
    if (event != WM_LBUTTONDOWN || id != ID_TRAY)
        return;
    if (IsWindowVisible(main_window)) {
        ShowWindow(main_window, SW_HIDE);
    } else {
        ShowWindow(main_window, SW_SHOW);
        ShowWindow(main_window, SW_RESTORE);
        BringWindowToTop(main_window);
    }
}

/*
 * Opens the double-clicked URL.  Issue 7 only: at 00402c7c the call was replaced
 * by a jump to 00409d0f, where a few added instructions skip ShellExecute if
 * the URL text is empty.
 */
static void open_link(const char *url)
{
#if READER_ISSUE == 7
    if (*(const DWORD *)url == 0)               /* sic: compares four bytes */
        return;
#endif
    ShellExecuteA(main_window, "open", url, NULL, NULL, SW_SHOW);
}

static void on_notify(NMHDR *header)
{
    if (header->hwndFrom == text_window) {
        ENLINK *link = (ENLINK *)header;        /* sic: header->code is not checked */
        if (link->msg == WM_LBUTTONDBLCLK) {
            char url[260];
            TEXTRANGEA range;
            range.chrg = link->chrg;
            range.lpstrText = url;
            SendMessageA(text_window, EM_GETTEXTRANGE, 0, (LPARAM)&range);
            open_link(url);
        }
    } else if (header->hwndFrom == tree_window) {
        NMTREEVIEWA *change = (NMTREEVIEWA *)header;
        if (header->code == TVN_ITEMEXPANDINGA) {
            InvalidateRect(main_window, NULL, FALSE);
        } else if (header->code == TVN_SELCHANGEDA && change->itemNew.lParam != NO_ARTICLE) {
            char section[256];
            TVITEMA item;
            state = STATE_ARTICLE;
            item.mask = TVIF_TEXT;
            item.hItem = (HTREEITEM)SendMessageA(tree_window, TVM_GETNEXTITEM, TVGN_PARENT,
                                                 (LPARAM)change->itemNew.hItem);
            item.pszText = section;
            item.cchTextMax = sizeof section;
            SendMessageA(tree_window, TVM_GETITEMA, 0, (LPARAM)&item);
            open_article((int)change->itemNew.lParam, section);
            show_article_view();
        }
    }
}

/* "Index" button: back to the tree, with the section of the article selected */
static void on_index_button(void)
{
    LRESULT item;

    state = STATE_INDEX;
    item = SendMessageA(tree_window, TVM_GETNEXTITEM, TVGN_CARET, 0);
    if (item != 0 && (item = SendMessageA(tree_window, TVM_GETNEXTITEM, TVGN_PARENT, item)) != 0) {
        SendMessageA(tree_window, TVM_SELECTITEM, TVGN_CARET, item);
        SendMessageA(tree_window, TVM_EXPAND, TVE_EXPAND, item);
    }
    show_child(text_window, FALSE);
    show_child(header_window, FALSE);
    show_child(secret_mark, TRUE);
    show_child(index_button, FALSE);
    show_child(tree_window, TRUE);
}

/* inline in the original, once for the key and once for the icon */
static void ask_password(void)
{
    INT_PTR answer = DialogBoxParamA(app_instance, MAKEINTRESOURCEA(IDD_SECRET), main_window,
                                     password_dialog_proc, 0);
    _strlwr(password);                          /* open-coded, ASCII only */
    if (answer == IDOK && !open_secret_article()) {
        ShowWindow(main_window, SW_SHOWMINIMIZED);
        MessageBoxA(main_window, "Failed to load secret article!", "Secret area",
                    MB_ICONHAND | MB_SYSTEMMODAL | MB_SETFOREGROUND);
        ShowWindow(main_window, SW_RESTORE);
    }
}

static void enter_secret_area(void)
{
    state = STATE_SECRET_AREA;
    show_child(tree_window, FALSE);
    show_child(secret_mark, FALSE);
    secret_area_init();
    InvalidateRect(main_window, NULL, TRUE);
}

static void on_key(WPARAM key)
{
    if (state == STATE_SECRET_AREA) {
        if (key == 'X') {
            secret_area_close();
            state = STATE_INDEX;
            show_child(tree_window, TRUE);
            show_child(secret_mark, TRUE);
        } else {
            secret_area_key(main_window, key);
        }
    } else if (state == STATE_INDEX) {
        if (key == 'G')
            enter_secret_area();
        else if (key == 'S')
            ask_password();
    }
}

static void on_click(int x, int y)
{
    RECT rect;

    /* sic: works in every state */
    GetClientRect(main_window, &rect);
    if (x <= rect.right - 2 * ICON_SIZE || y <= rect.bottom - ICON_SIZE)
        return;
    if (x > rect.right - ICON_SIZE)
        ask_password();
    else
        enter_secret_area();
}

static void on_paint(void)
{
    PAINTSTRUCT ps;
    RECT rect;

    BeginPaint(main_window, &ps);
    GetClientRect(main_window, &rect);
    if (state == STATE_SECRET_AREA)
        secret_area_draw(ps.hdc, rect.left, rect.top, rect.right, rect.bottom);
    EndPaint(main_window, &ps);
}

/* 00402a70 */
static LRESULT CALLBACK main_window_proc(HWND window, UINT msg, WPARAM wparam, LPARAM lparam)
{
    switch (msg) {
    case WM_CREATE:
        main_window = window;
        if (on_create())
            break;
        cleanup();
        PostQuitMessage(0);
        return 0;
    case WM_DESTROY:
        SetWindowLongPtrA(tree_window, GWLP_WNDPROC, (LONG_PTR)old_tree_proc);
        DeleteObject(background);
        DeleteObject(bitmap_palette);
        cleanup();
        PostQuitMessage(0);
        return 0;
    case WM_SIZE:
        if (wparam == SIZE_MINIMIZED) {         /* minimise to tray */
            ShowWindow(main_window, SW_HIDE);
            return 0;
        }
        layout(LOWORD(lparam), HIWORD(lparam));
        break;
    case WM_PAINT:
        on_paint();
        break;
    case WM_ERASEBKGND:
        if (state == STATE_INDEX) {
            paint_index_background();
            paint_tree();
            return 1;
        }
        break;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)lparam)->ptMinTrackSize.x = MIN_WIDTH;
        ((MINMAXINFO *)lparam)->ptMinTrackSize.y = MIN_HEIGHT;
        break;
    case WM_NOTIFY:
        on_notify((NMHDR *)lparam);
        break;
    case WM_COMMAND:
        if (LOWORD(wparam) == ID_INDEX)
            on_index_button();
        break;
    case WM_SYSCOMMAND:
        if (wparam == ID_ABOUT) {
            ShowWindow(main_window, SW_SHOWMINIMIZED);
            MessageBoxA(main_window, "29A Reader\n\nCoded by GriYo\n\n", "About...",
                        MB_ICONINFORMATION | MB_SYSTEMMODAL | MB_SETFOREGROUND);
            ShowWindow(main_window, SW_RESTORE);
        }
        break;
    case WM_KEYUP:
        on_key(wparam);
        break;
    case WM_LBUTTONUP:
        on_click(LOWORD(lparam), HIWORD(lparam));
        break;
    case WM_TRAY:
        on_tray(wparam, lparam);
        break;
    }
    return DefWindowProcA(window, msg, wparam, lparam);
}

/* 004023e0 */
static void register_class(HINSTANCE instance)
{
    WNDCLASSA wc;

    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = main_window_proc;
    wc.cbClsExtra = 0;
    wc.cbWndExtra = 0;
    wc.hInstance = app_instance;
    wc.hIcon = LoadIconA(instance, MAKEINTRESOURCEA(IDI_READER));
    wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(0, 0, 0));
    wc.lpszMenuName = NULL;
    wc.lpszClassName = WINDOW_CLASS;
    RegisterClassA(&wc);
}

static BOOL load_secret_dll(void)
{
    secret_dll = LoadLibraryA(secret_dll_path);
    if (secret_dll == NULL)
        return FALSE;
    secret_area_init = (void (__cdecl *)(void))GetProcAddress(secret_dll, "SecretAreaInit");
    secret_area_tick = (void (__cdecl *)(HWND))GetProcAddress(secret_dll, "SecretAreaTick");
    secret_area_key = (void (__cdecl *)(HWND, WPARAM))GetProcAddress(secret_dll, "SecretAreaKey");
    secret_area_draw = (void (__cdecl *)(HDC, int, int, int, int))GetProcAddress(secret_dll, "SecretAreaDraw");
    secret_area_close = (void (__cdecl *)(void))GetProcAddress(secret_dll, "SecretAreaClose");
    if (secret_area_init != NULL && secret_area_tick != NULL && secret_area_key != NULL &&
        secret_area_draw != NULL && secret_area_close != NULL)
        return TRUE;
    FreeLibrary(secret_dll);
    FreeLibrary(richedit_dll);
    return FALSE;
}

/* 00402460.  Without a complete SECRET.DLL the reader exits silently. */
static BOOL create_main_window(HINSTANCE instance)
{
    NOTIFYICONDATAA icon;
    RECT area;
    int x, y, width, height, show;

    have_richedit20 = TRUE;
    richedit_dll = LoadLibraryA("RICHED20.DLL");
    if (richedit_dll == NULL) {
        have_richedit20 = FALSE;
        richedit_dll = LoadLibraryA("RICHED32.DLL");
        if (richedit_dll == NULL) {
            MessageBoxA(NULL, "Failed to initialize RICHEDIT library", "Error", MB_ICONHAND);
            return FALSE;
        }
    }
    if (GetCurrentDirectoryA(MAX_PATH, bitmap_path) == 0) {
        FreeLibrary(richedit_dll);
        return FALSE;
    }
    strcpy(ini_path, bitmap_path);
    strcpy(music_path, bitmap_path);
    strcpy(secret_path, bitmap_path);
    strcpy(secret_dll_path, port_program_folder());     /* ours, not the one in CONFIG */
    strcat(ini_path, "\\CONFIG\\READER.INI");
    strcat(bitmap_path, "\\CONFIG\\BG.BMP");
    strcat(music_path, "\\CONFIG\\MUSIC.MP3");
    strcat(secret_path, "\\CONFIG\\SDATA.29A");
    strcat(secret_dll_path, "secret.dll");
    if (!load_secret_dll())
        return FALSE;

    SystemParametersInfoA(SPI_GETWORKAREA, 0, &area, 0);
    x = GetPrivateProfileIntA(SETTINGS, "posx", (area.right - area.left - MIN_WIDTH) / 2, ini_path);
    y = GetPrivateProfileIntA(SETTINGS, "posy", (area.bottom - area.top - MIN_HEIGHT) / 2, ini_path);
    width = GetPrivateProfileIntA(SETTINGS, "width", MIN_WIDTH, ini_path);
    height = GetPrivateProfileIntA(SETTINGS, "height", MIN_HEIGHT, ini_path);
    show = GetPrivateProfileIntA(SETTINGS, "status", SW_SHOWNORMAL, ini_path);
    if (CreateWindowExA(0, WINDOW_CLASS, ISSUE_TITLE, WS_OVERLAPPEDWINDOW, x, y, width, height,
                        NULL, NULL, instance, NULL) == NULL) {
        MessageBoxA(NULL, "Failed to create main app window", "Error", MB_ICONHAND);
        FreeLibrary(secret_dll);
        FreeLibrary(richedit_dll);
        return FALSE;
    }

    icon.cbSize = NOTIFYICONDATAA_V1_SIZE;
    icon.uFlags = NIF_MESSAGE | NIF_ICON;
    icon.hIcon = LoadIconA(instance, MAKEINTRESOURCEA(IDI_READER));
    icon.hWnd = main_window;
    icon.uID = ID_TRAY;
    icon.uCallbackMessage = WM_TRAY;
    Shell_NotifyIconA(NIM_ADD, &icon);

    ShowWindow(main_window, show);
    UpdateWindow(main_window);
    return TRUE;
}

/* 004022d0 */
int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command_line, int show)
{
    MSG msg;

    (void)command_line; (void)show;
    port_enter_issue_folder();
    if (previous != NULL)
        return 0;
    InitCommonControls();
    main_window = NULL;
    app_instance = instance;
    richedit_dll = NULL;
    ui_font = NULL;
    music = NULL;
    state = STATE_INDEX;
    password[0] = '\0';
    start_time = GetTickCount();
    register_class(instance);
    if (!create_main_window(instance))
        return 0;
    for (;;) {
        if (PeekMessageA(&msg, NULL, 0, 0, PM_NOREMOVE)) {
            if (GetMessageA(&msg, NULL, 0, 0) <= 0)
                break;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        } else if (state == STATE_SECRET_AREA && main_window != NULL) {
            secret_area_tick(main_window);
        }
        Sleep(1);
    }
    return (int)msg.wParam;
}
