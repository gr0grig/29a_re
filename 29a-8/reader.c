/*
 * 29A issue #8 - reader.  "29A Reader, coded by GriYo"
 * Reconstructed from 29a-8.exe (UPX, Visual C++ 6), SHA-1
 * 324795823e630921d9ba40de17b56b5878f69d79.
 *
 * The index is a full-window tree view painted over Config\Theme.bmp, the
 * articles are shown in a rich edit control.  Contents come from
 * Config\Issue.ini, music is Config\Theme.mp3 restarted every five minutes.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <mmsystem.h>
#include <richedit.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "resource.h"
#include "xaplayer.h"
#include "../win32/port_files.h"
#include "../win32/ui_scale.h"

#define WINDOW_CLASS     "READER29A8"
#define ISSUE_TITLE      "29A issue #8"
#define CONFIG_DIR       "Config"
#define MIN_WIDTH        640
#define MIN_HEIGHT       480
#define MAX_ITEMS        1000

#define ID_TREE          1000
#define ID_TEXT          1001
#define ID_ABOUT         1002
#define ID_TRAY          101
#define WM_TRAY          (WM_USER + 1)
#define MUSIC_TIMER      0x29a29a
#define MUSIC_PERIOD     300000         /* ms */

static HTREEITEM  tree_items[MAX_ITEMS];        /* 0040bb80, 1-based; [0] = NULL: root */
static char       path_buffer[MAX_PATH + 1];    /* 0040b960 */
static BOOL       have_richedit20;              /* 0040cc80 */
static int        reading;                      /* 0040cc84: article on screen */
static WNDPROC    old_tree_proc;                /* 0040cc88 */
static MMRESULT   mm_timer;                     /* 0040cc8c */
static HFONT      title_font;                   /* 0040cc90 */
static XaPlayer  *music;                        /* 0040cc94 */
static HPALETTE   theme_palette;                /* 0040cc98 */
static BITMAP     theme_info;                   /* 0040cc9c */
static HBITMAP    theme_bitmap;                 /* 0040ccb4 */
static HIMAGELIST tree_images;                  /* 0040ccb8 */
static HWND       text_window;                  /* 0040ccbc */
static HWND       tree_window;                  /* 0040ccc0 */
static HMODULE    richedit_dll;                 /* 0040ccc4 */

static LRESULT CALLBACK main_window_proc(HWND, UINT, WPARAM, LPARAM);
static LRESULT CALLBACK tree_window_proc(HWND, UINT, WPARAM, LPARAM);

/* 00402044: "<current directory>\<dir>\<file>" in a static buffer */
static char *build_path(const char *file, const char *dir)
{
    DWORD length = GetCurrentDirectoryA(MAX_PATH, path_buffer);

    if (length == 0) {
        strcpy(path_buffer, file);
    } else {
        if (path_buffer[length] != '\\')        /* sic: always true, [length] is the NUL */
            strcat(path_buffer, "\\");
        strcat(path_buffer, dir);
        strcat(path_buffer, "\\");
        strcat(path_buffer, file);
    }
    return path_buffer;
}

/* 00402298 */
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

    GetObjectA(*bitmap, sizeof theme_info, &theme_info);
    if (theme_info.bmBitsPixel * theme_info.bmPlanes <= 8) {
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

static void play_theme(void)
{
    control_message_send(music->player, XA_MSG_SET_PLAYER_MODE, 1);
    control_message_send(music->player, XA_MSG_COMMAND_INPUT_OPEN, build_path("Theme.mp3", CONFIG_DIR));
    control_message_send(music->player, XA_MSG_SET_PRIORITY, 0x20);
    control_message_send(music->player, XA_MSG_COMMAND_PLAY);
}

/* 00402738 */
static void show_index(void)
{
    reading = 0;
    ShowWindow(text_window, SW_HIDE);
    EnableWindow(text_window, FALSE);
    EnableWindow(text_window, TRUE);            /* sic */
    ShowWindow(tree_window, SW_SHOW);
    EnableWindow(tree_window, TRUE);
    SetFocus(tree_window);
}

/* 00402794 */
static void show_text(void)
{
    reading = 1;
    ShowWindow(tree_window, SW_HIDE);
    EnableWindow(tree_window, FALSE);
    ShowWindow(text_window, SW_SHOW);
    EnableWindow(text_window, TRUE);
    SetFocus(text_window);
}

/* 00402870 */
static void on_key(char key)
{
    if (key == VK_ESCAPE && reading == 1)
        show_index();
}

/* 0040283c */
static DWORD CALLBACK stream_in(DWORD_PTR file, LPBYTE buffer, LONG size, LONG *done)
{
    ReadFile((HANDLE)file, buffer, size, (LPDWORD)done, NULL);
    return *done <= size ? 0 : *done;
}

/* 00402428 */
static HTREEITEM add_tree_item(char *text, HTREEITEM parent, UINT state, int image, LPARAM item)
{
    TVINSERTSTRUCTA insert;

    if (parent == NULL) {
        insert.hParent = TVI_ROOT;
        insert.hInsertAfter = TVI_ROOT;
    } else {
        insert.hParent = parent;
        insert.hInsertAfter = TVI_LAST;
    }
    insert.item.mask = TVIF_TEXT | TVIF_IMAGE | TVIF_SELECTEDIMAGE | TVIF_STATE | TVIF_PARAM;
    insert.item.state = state;
    insert.item.stateMask = 0x70;
    insert.item.pszText = text;
    insert.item.cchTextMax = (int)strlen(text);
    insert.item.iImage = image;
    insert.item.iSelectedImage = image;
    insert.item.lParam = item;
    return (HTREEITEM)SendMessageA(tree_window, TVM_INSERTITEMA, 0, (LPARAM)&insert);
}

/*
 * 0040211c: fill the tree from Issue.ini.
 *   [itemNNN] name=, info= (author), parent= (item number), file=, tab=
 * An item without file= is a folder: image 1 and lParam 0.
 */
static BOOL load_index(void)
{
    char section[256], name[256], info[32], label[800], file[MAX_PATH];
    const char *ini = build_path("Issue.ini", CONFIG_DIR);
    int number, image, parent;
    LPARAM article;

    for (number = 1; number < MAX_ITEMS; number++) {
        sprintf(section, "item%03d", number);
        GetPrivateProfileStringA(section, "name", "*", name, sizeof name, ini);
        if (name[0] == '*')
            return TRUE;
        GetPrivateProfileStringA(section, "info", "*", info, sizeof info, ini);
        if (info[0] == '*')
            strcpy(label, name);
        else
            sprintf(label, "%s (%s)", name, info);

        parent = GetPrivateProfileIntA(section, "Parent", 0, ini);
        GetPrivateProfileStringA(section, "file", "*", file, sizeof file, ini);
        if (file[0] == '*') {
            image = 1;
            article = 0;
        } else {
            image = 2;
            article = number;
        }
        tree_items[number] = add_tree_item(label, tree_items[parent], 0, image, article);
        if (tree_items[number] == NULL)
            break;
    }
    return TRUE;
}

/* 00402500: explore the folder that holds the article */
static void open_article_folder(HWND window, int number)
{
    char section[256], file[MAX_PATH], *p, *slash = NULL;
    const char *ini = build_path("Issue.ini", CONFIG_DIR);

    sprintf(section, "item%03d", number);
    GetPrivateProfileStringA(section, "file", "*", file, sizeof file, ini);
    if (file[0] == '*')
        return;
    for (p = file; *p != '\0'; p++)
        if (*p == '\\')
            slash = p;
    if (slash != NULL)
        *slash = '\0';
    ShellExecuteA(window, "Explore", file, NULL, NULL, SW_SHOW);
}

/* 004025b4 */
static void open_article(HWND window, int number)
{
    char section[256], name[256], file[MAX_PATH];
    const char *ini = build_path("Issue.ini", CONFIG_DIR);
    EDITSTREAM stream;
    OFSTRUCT of;
    HANDLE handle;
    POINT origin;
    UINT tab;

    sprintf(section, "item%03d", number);
    GetPrivateProfileStringA(section, "name", "*", name, sizeof name, ini);
    if (name[0] == '*')
        return;
    GetPrivateProfileStringA(section, "file", "*", file, sizeof file, ini);
    if (file[0] == '*')
        return;
    tab = GetPrivateProfileIntA(section, "tab", 16, ini);
    SetWindowTextA(window, name);

    /* The directory part is "", which gives "<cwd>\\\<file>"; Windows accepts it.
       OpenFile reports failure as -1, which this test does not catch. */
    handle = (HANDLE)OpenFile(build_path(file, ""), &of, OF_READ);
    if (handle == NULL)
        return;
    stream.dwCookie = (DWORD_PTR)handle;
    stream.dwError = 0;
    stream.pfnCallback = stream_in;
    SendMessageA(text_window, EM_STREAMIN, SF_TEXT, (LPARAM)&stream);
    CloseHandle(handle);
    SendMessageA(text_window, EM_SETTABSTOPS, 1, (LPARAM)&tab);
    origin.x = 0;
    origin.y = 0;
    SendMessageA(text_window, EM_SETSCROLLPOS, 0, (LPARAM)&origin);
}

/* 00401a74: tree view drawn off screen, OR-ed with the stretched theme bitmap */
static void paint_tree(HWND window)
{
    PAINTSTRUCT ps;
    RECT ps_client, clip, client;
    HDC dc, back_dc, theme_dc;
    HBITMAP back_bitmap;
    HGDIOBJ old_back, old_theme;

    BeginPaint(window, &ps);
    GetClientRect(window, &ps_client);
    dc = GetDC(window);
    GetClipBox(dc, &clip);
    GetClientRect(window, &client);

    back_dc = CreateCompatibleDC(dc);
    back_bitmap = CreateCompatibleBitmap(dc, client.right - client.left, client.bottom - client.top);
    old_back = SelectObject(back_dc, back_bitmap);
    theme_dc = CreateCompatibleDC(dc);
    old_theme = SelectObject(theme_dc, theme_bitmap);
    if (GetDeviceCaps(dc, RASTERCAPS) & RC_PALETTE) {
        SelectPalette(dc, theme_palette, FALSE);
        RealizePalette(dc);
        SelectPalette(theme_dc, theme_palette, FALSE);
    }

    CallWindowProcA(old_tree_proc, tree_window, WM_PAINT, (WPARAM)back_dc, 0);
    StretchBlt(back_dc, client.left, client.top, client.right - client.left, client.bottom - client.top,
               theme_dc, 0, 0, theme_info.bmWidth, theme_info.bmHeight, SRCPAINT);
    SetBkMode(back_dc, TRANSPARENT);
    SelectObject(back_dc, title_font);
    SetTextColor(back_dc, RGB(255, 255, 255));
    TextOutA(back_dc, client.right - scaled(256), client.bottom - scaled(56), ISSUE_TITLE, 12);
    BitBlt(dc, clip.left, clip.top, clip.right - clip.left, clip.bottom - clip.top,
           back_dc, clip.left, clip.top, SRCCOPY);

    SelectObject(theme_dc, old_theme);
    DeleteDC(theme_dc);
    SelectObject(back_dc, old_back);
    DeleteObject(back_bitmap);
    DeleteDC(back_dc);
    ReleaseDC(window, dc);
    EndPaint(window, &ps);
}

/* 004024b8: subclass of the tree view */
static LRESULT CALLBACK tree_window_proc(HWND window, UINT msg, WPARAM wparam, LPARAM lparam)
{
    switch (LOWORD(msg)) {
    case WM_PAINT:
        paint_tree(window);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    }
    return CallWindowProcA(old_tree_proc, window, LOWORD(msg), LOWORD(wparam), lparam);
}

/* 0040286c: 25 ms multimedia timer, does nothing */
static void CALLBACK timer_tick(UINT id, UINT msg, DWORD_PTR user, DWORD_PTR r1, DWORD_PTR r2)
{
    (void)id; (void)msg; (void)user; (void)r1; (void)r2;
}

/* 004018f4: WM_CREATE */
static BOOL on_create(HWND window)
{
    LOGFONTA font;

    title_font = NULL;
    mm_timer = 0;
    ZeroMemory(&font, sizeof font);
    font.lfHeight = 48;
    font.lfWeight = 200;
    lstrcpyA(font.lfFaceName, "Tahoma");
    title_font = CreateFontIndirectA(&font);
    if (title_font == NULL)
        return FALSE;
    mm_timer = timeSetEvent(25, 0, timer_tick, (DWORD_PTR)window, TIME_PERIODIC);
    return mm_timer != 0;
}

/* 004019bc: WM_DESTROY */
static void on_destroy(HWND window)
{
    NOTIFYICONDATAA icon;

    icon.cbSize = NOTIFYICONDATAA_V1_SIZE;
    icon.hWnd = window;
    icon.uID = ID_TRAY;
    Shell_NotifyIconA(NIM_DELETE, &icon);

    if (old_tree_proc != NULL)
        SetWindowLongPtrA(tree_window, GWLP_WNDPROC, (LONG_PTR)old_tree_proc);
    if (theme_bitmap != NULL)
        DeleteObject(theme_bitmap);
    if (theme_palette != NULL)
        DeleteObject(theme_palette);
    if (mm_timer != 0)
        timeKillEvent(mm_timer);
    if (title_font != NULL)
        DeleteObject(title_font);
    if (music != NULL) {
        control_message_send(music->player, XA_MSG_COMMAND_STOP);
        control_message_send(music->player, XA_MSG_COMMAND_INPUT_CLOSE);
        xaplayer_delete(music);
    }
}

/* 00401c7c: WM_SIZE */
static void on_size(int width, int height)
{
    const UINT flags = SWP_NOMOVE | SWP_NOZORDER | SWP_NOREDRAW | SWP_NOACTIVATE;
    static const int icons[3] = { IDI_READER, IDI_FOLDER, IDI_ARTICLE };

    if (tree_window != NULL && text_window != NULL &&
        scale_ui(width, height, GetModuleHandleA(NULL), tree_window, old_tree_proc, &tree_images, icons, 48, text_window)) {
        DeleteObject(title_font);
        title_font = scaled_font("Tahoma", 48);
    }

    if (tree_window != NULL)
        SetWindowPos(tree_window, NULL, 0, 0, width, height, flags);
    if (text_window != NULL)
        SetWindowPos(text_window, NULL, 0, 0, width, height, flags);
}

/* 004027e4: click on the tray icon toggles the window */
static void on_tray(HWND window, WPARAM id, LPARAM event)
{
    if (event != WM_LBUTTONDOWN || id != ID_TRAY)
        return;
    if (IsWindowVisible(window)) {
        ShowWindow(window, SW_HIDE);
    } else {
        ShowWindow(window, SW_SHOW);
        ShowWindow(window, SW_RESTORE);
        BringWindowToTop(window);
    }
}

/* lParam (article number) of a tree item, 0 for folders */
static LPARAM tree_item_param(HWND tree, HTREEITEM item)
{
    TVITEMA info;

    ZeroMemory(&info, sizeof info);
    info.mask = TVIF_PARAM;
    info.hItem = item;
    SendMessageA(tree, TVM_GETITEMA, 0, (LPARAM)&info);
    return info.lParam;
}

static void on_tree_click(HWND window, NMHDR *header)
{
    TVHITTESTINFO hit;
    HTREEITEM item;
    LPARAM article;
    POINT cursor;
    HMENU menu;
    int command;

    ZeroMemory(&hit, sizeof hit);
    GetCursorPos(&hit.pt);
    ScreenToClient(header->hwndFrom, &hit.pt);
    item = (HTREEITEM)SendMessageA(header->hwndFrom, TVM_HITTEST, 0, (LPARAM)&hit);
    if (item == NULL || !(hit.flags & TVHT_ONITEM))
        return;
    article = tree_item_param(header->hwndFrom, item);
    if (article == 0)
        return;

    if (header->code != NM_RCLICK) {
        open_article(window, (int)article);
        show_text();
        return;
    }
    GetCursorPos(&cursor);
    menu = LoadMenuA(NULL, MAKEINTRESOURCEA(IDM_ARTICLE));
    if (menu == NULL)
        return;
    command = TrackPopupMenu(GetSubMenu(menu, 0), TPM_RETURNCMD, cursor.x, cursor.y, 0,
                             header->hwndFrom, NULL);
    if (command == ID_READ) {
        open_article(window, (int)article);
        show_text();
    } else if (command == ID_OPEN_FOLDER) {
        open_article_folder(window, (int)article);
    }
    DestroyMenu(menu);
}

/* 00401cc0: WM_NOTIFY */
static void on_notify(HWND window, int id, NMHDR *header)
{
    char url[1024];
    HTREEITEM item;
    LPARAM article;

    if (id == ID_TREE) {
        switch (header->code) {
        case TVN_ITEMEXPANDINGA:
            InvalidateRect(header->hwndFrom, NULL, FALSE);
            break;
        case TVN_KEYDOWN:
            on_key((char)((NMTVKEYDOWN *)header)->wVKey);
            break;
        case NM_RETURN:
            item = (HTREEITEM)SendMessageA(header->hwndFrom, TVM_GETNEXTITEM, TVGN_CARET, 0);
            if (item != NULL && (article = tree_item_param(header->hwndFrom, item)) != 0) {
                open_article(window, (int)article);
                show_text();
            }
            break;
        case NM_CLICK:
        case NM_RCLICK:
            on_tree_click(window, header);
            break;
        }
    } else if (id == ID_TEXT) {
        if (header->code == EN_LINK) {
            ENLINK *link = (ENLINK *)header;
            if (link->msg == WM_LBUTTONDBLCLK) {
                TEXTRANGEA range;
                range.chrg = link->chrg;
                range.lpstrText = url;
                SendMessageA(text_window, EM_GETTEXTRANGE, 0, (LPARAM)&range);
                ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOW);
            }
        } else if (header->code == EN_MSGFILTER) {
            MSGFILTER *filter = (MSGFILTER *)header;
            if (filter->msg == WM_KEYUP)
                on_key((char)filter->wParam);
        }
    }
}

/* 004011d0 */
static LRESULT CALLBACK main_window_proc(HWND window, UINT msg, WPARAM wparam, LPARAM lparam)
{
    switch (msg) {
    case WM_CREATE:
        if (!on_create(window)) {
            PostQuitMessage(0);
            return 0;
        }
        break;
    case WM_DESTROY:
        on_destroy(window);
        PostQuitMessage(0);
        return 0;
    case WM_SIZE:
        if (wparam == SIZE_MINIMIZED) {         /* minimise to tray */
            ShowWindow(window, SW_HIDE);
            return 0;
        }
        on_size(LOWORD(lparam), HIWORD(lparam));
        break;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)lparam)->ptMinTrackSize.x = MIN_WIDTH;
        ((MINMAXINFO *)lparam)->ptMinTrackSize.y = MIN_HEIGHT;
        break;
    case WM_NOTIFY:
        on_notify(window, (int)wparam, (NMHDR *)lparam);
        break;
    case WM_KEYUP:
        on_key((char)wparam);
        break;
    case WM_SYSCOMMAND:
        if (wparam == ID_ABOUT) {
            ShowWindow(window, SW_SHOWMINIMIZED);
            MessageBoxA(window, "29A Reader\n\nCoded by GriYo\n\n", "About...",
                        MB_ICONINFORMATION | MB_TOPMOST);
            ShowWindow(window, SW_RESTORE);
        }
        break;
    case WM_TIMER:
        play_theme();
        break;
    case WM_TRAY:
        on_tray(window, wparam, lparam);
        break;
    }
    return DefWindowProcA(window, msg, wparam, lparam);
}

static void set_text_format(void)
{
    if (!have_richedit20) {
        CHARFORMATA format;
        ZeroMemory(&format, sizeof format);
        format.cbSize = sizeof format;
        format.dwMask = CFM_SIZE | CFM_COLOR | CFM_FACE | CFM_CHARSET |
                        CFM_BOLD | CFM_ITALIC | CFM_UNDERLINE | CFM_STRIKEOUT;
        format.yHeight = 170;
        format.crTextColor = RGB(255, 255, 255);
        format.bCharSet = DEFAULT_CHARSET;
        lstrcpyA(format.szFaceName, "Lucida console");
        SendMessageA(text_window, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&format);
    } else {
        CHARFORMAT2A format;
        SendMessageA(text_window, EM_SETTEXTMODE, TM_RICHTEXT, 0);
        SendMessageA(text_window, EM_AUTOURLDETECT, TRUE, 0);
        SendMessageA(text_window, EM_CANREDO, 0, 0);
        ZeroMemory(&format, sizeof format);
        format.cbSize = sizeof format;
        format.dwMask = CFM_SIZE | CFM_COLOR | CFM_FACE | CFM_CHARSET |
                        CFM_BOLD | CFM_ITALIC | CFM_UNDERLINE | CFM_STRIKEOUT;
        format.yHeight = 170;
        format.crTextColor = RGB(255, 255, 255);
        format.bCharSet = DEFAULT_CHARSET;
        lstrcpyA(format.szFaceName, "Lucida console");
        SendMessageA(text_window, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&format);
    }
}

/* 00401368 */
static BOOL create_windows(HINSTANCE instance)
{
    char edit_class[32];
    NOTIFYICONDATAA icon;
    HWND window;
    HMENU menu;
    RECT area;

    music = NULL;
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &area, 0);
    window = CreateWindowExA(0, WINDOW_CLASS, ISSUE_TITLE, WS_OVERLAPPEDWINDOW,
                             (area.right - area.left - MIN_WIDTH) / 2,
                             (area.bottom - area.top - MIN_HEIGHT) / 2,
                             MIN_WIDTH, MIN_HEIGHT, NULL, NULL, instance, NULL);
    if (window == NULL)
        return FALSE;

    tree_images = ImageList_Create(16, 16, ILC_MASK, 1, 1);
    if (tree_images == NULL)
        return FALSE;
    ImageList_SetBkColor(tree_images, CLR_NONE);
    ImageList_ReplaceIcon(tree_images, -1, LoadIconA(instance, MAKEINTRESOURCEA(IDI_READER)));
    ImageList_ReplaceIcon(tree_images, -1, LoadIconA(instance, MAKEINTRESOURCEA(IDI_FOLDER)));
    ImageList_ReplaceIcon(tree_images, -1, LoadIconA(instance, MAKEINTRESOURCEA(IDI_ARTICLE)));

    strcpy(edit_class, have_richedit20 ? "RichEdit20A" : "RichEdit");
    text_window = CreateWindowExA(0, edit_class, "", WS_CHILD | WS_VSCROLL | ES_READONLY | ES_MULTILINE,
                                  0, 0, 0, 0, window, (HMENU)ID_TEXT, instance, NULL);
    if (text_window == NULL)
        return FALSE;
    SendMessageA(text_window, EM_SETOPTIONS, ECOOP_OR, ECO_AUTOWORDSELECTION | ECO_AUTOVSCROLL);
    SendMessageA(text_window, EM_SETEVENTMASK, 0, ENM_LINK | ENM_MOUSEEVENTS | ENM_KEYEVENTS);
    SendMessageA(text_window, EM_SETBKGNDCOLOR, 0, RGB(0, 0, 0));
    set_text_format();

    tree_window = CreateWindowExA(0, WC_TREEVIEWA, "",
                                  WS_CHILD | WS_VISIBLE | WS_VSCROLL |
                                  TVS_HASLINES | TVS_LINESATROOT | TVS_SINGLEEXPAND,
                                  0, 0, 0, 0, window, (HMENU)ID_TREE, instance, NULL);
    if (tree_window == NULL)
        return FALSE;
    old_tree_proc = (WNDPROC)SetWindowLongPtrA(tree_window, GWLP_WNDPROC, (LONG_PTR)tree_window_proc);
    SendMessageA(tree_window, TVM_SETINDENT, 48, 0);
    SendMessageA(tree_window, TVM_SETIMAGELIST, TVSIL_NORMAL, (LPARAM)tree_images);
    SendMessageA(tree_window, TVM_SETIMAGELIST, TVSIL_STATE, (LPARAM)tree_images);
    SendMessageA(tree_window, TVM_SETBKCOLOR, 0, RGB(0, 0, 0));
    SendMessageA(tree_window, TVM_SETTEXTCOLOR, 0, RGB(255, 255, 255));
    SendMessageA(tree_window, TVM_SETLINECOLOR, 0, RGB(255, 255, 255));
    SendMessageA(tree_window, TVM_SETINSERTMARKCOLOR, 0, RGB(255, 255, 255));

    music = xaplayer_new(instance);
    if (music != NULL) {
        play_theme();
        SetTimer(window, MUSIC_TIMER, MUSIC_PERIOD, NULL);
    }

    if (!load_index())
        return FALSE;
    menu = GetSystemMenu(window, FALSE);
    if (menu != NULL) {
        AppendMenuA(menu, MF_SEPARATOR, 0, NULL);
        AppendMenuA(menu, MF_STRING, ID_ABOUT, "About 29A reader");
    }

    icon.cbSize = NOTIFYICONDATAA_V1_SIZE;
    icon.uFlags = NIF_MESSAGE | NIF_ICON;
    icon.hIcon = LoadIconA(instance, MAKEINTRESOURCEA(IDI_READER));
    icon.uID = ID_TRAY;
    icon.uCallbackMessage = WM_TRAY;
    icon.hWnd = window;
    Shell_NotifyIconA(NIM_ADD, &icon);

    ShowWindow(window, SW_SHOWNORMAL);
    UpdateWindow(window);
    InvalidateRect(tree_window, NULL, TRUE);
    return TRUE;
}

/* 00401000 */
int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command_line, int show)
{
    WNDCLASSA wc;
    MSG msg;

    (void)command_line; (void)show;
    port_enter_issue_folder();
    msg.wParam = 0;             /* uninitialised in the original if create_windows() fails */
    if (previous != NULL) {
        MessageBoxA(NULL, "Another instance is already running", "Error", MB_ICONHAND);
        return 0;
    }
    have_richedit20 = TRUE;
    richedit_dll = LoadLibraryA("RICHED20.DLL");
    if (richedit_dll == NULL) {
        have_richedit20 = FALSE;
        richedit_dll = LoadLibraryA("RICHED32.DLL");
        if (richedit_dll == NULL) {
            MessageBoxA(NULL, "Failed to initialize richedit dll", "Error", MB_ICONHAND);
            return 0;
        }
    }
    InitCommonControls();

    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = main_window_proc;
    wc.cbClsExtra = 0;
    wc.cbWndExtra = 0;
    wc.hInstance = instance;
    wc.hIcon = LoadIconA(instance, MAKEINTRESOURCEA(IDI_READER));
    wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(0, 0, 0));
    wc.lpszMenuName = NULL;
    wc.lpszClassName = WINDOW_CLASS;
    if (!RegisterClassA(&wc))
        return 0;

    if (!load_bitmap(build_path("Theme.bmp", CONFIG_DIR), &theme_bitmap, &theme_palette))
        return 0;
    reading = 0;
    if (!create_windows(instance)) {
        MessageBoxA(NULL, "Initialization failed", "Error", MB_ICONHAND);
    } else {
        for (;;) {
            if (PeekMessageA(&msg, NULL, 0, 0, PM_NOREMOVE)) {
                if (GetMessageA(&msg, NULL, 0, 0) <= 0)
                    break;
                TranslateMessage(&msg);
                DispatchMessageA(&msg);
            }
            Sleep(0);
        }
    }
    if (richedit_dll != NULL)
        FreeLibrary(richedit_dll);
    return (int)msg.wParam;
}
