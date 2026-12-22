/*
 * The readers of issues 5 - 8 stretch their picture with the window, but had letters of a fixed size.
 * Here the letters, the icons of the tree and the "Index" bar grow too.  Not in the originals: up to the
 * size of a 640 x 480 window everything is as it was.
 */
#ifndef UI_SCALE_H
#define UI_SCALE_H

static int ui_percent = 100;

static int scaled(int size)
{
    return MulDiv(size, ui_percent, 100);
}

static HFONT scaled_font(const char *face, int height)
{
    LOGFONTA font;

    ZeroMemory(&font, sizeof font);
    font.lfHeight = scaled(height);
    font.lfWeight = 200;
    lstrcpyA(font.lfFaceName, face);
    return CreateFontIndirectA(&font);
}

#ifdef _WIN32
/* tree_proc: the original procedure of the tree, because the one of the readers cuts wParam to 16 bits */
static void scale_tree_font(HWND tree, WNDPROC tree_proc)
{
    static HFONT tree_font;
    static LOGFONTA first;
    HFONT old_font = tree_font;
    LOGFONTA font;

    if (first.lfHeight == 0)                    /* its description: the tree deletes this font when it gets another */
        GetObjectA((HFONT)SendMessageA(tree, WM_GETFONT, 0, 0), sizeof first, &first);
    font = first;
    font.lfHeight = scaled(first.lfHeight);
    font.lfWidth = 0;
    tree_font = CreateFontIndirectA(&font);
    CallWindowProcA(tree_proc, tree, WM_SETFONT, (WPARAM)tree_font, FALSE);
    if (old_font != NULL)
        DeleteObject(old_font);
    CallWindowProcA(tree_proc, tree, TVM_SETITEMHEIGHT, (WPARAM)-1, 0);
}
#endif

/* For WM_SIZE.  icons: resource numbers of the images of the tree.  TRUE: the size has changed. */
static BOOL scale_ui(int width, int height, HINSTANCE instance, HWND tree, WNDPROC tree_proc,
                     HIMAGELIST *images, const int icons[3], int indent, HWND text)
{
    RECT base = { 0, 0, 640, 480 }, frame = { 0, 0, 0, 0 };
    HIMAGELIST old_images = *images;
    int percent, other, i;

    AdjustWindowRect(&frame, WS_OVERLAPPEDWINDOW, FALSE);
    percent = MulDiv(width, 100, base.right - (frame.right - frame.left));
    other = MulDiv(height, 100, base.bottom - (frame.bottom - frame.top));
    if (percent > other)
        percent = other;
    if (percent < 100)
        percent = 100;
    if (percent == ui_percent)
        return FALSE;
    ui_percent = percent;

    *images = ImageList_Create(scaled(16), scaled(16), ILC_MASK, 3, 1);
    ImageList_SetBkColor(*images, CLR_NONE);
    for (i = 0; i < 3; i++)
        ImageList_ReplaceIcon(*images, -1, LoadIconA(instance, MAKEINTRESOURCEA(icons[i])));
    if (SendMessageA(tree, TVM_GETIMAGELIST, TVSIL_STATE, 0) != 0)
        SendMessageA(tree, TVM_SETIMAGELIST, TVSIL_STATE, (LPARAM)*images);
    SendMessageA(tree, TVM_SETIMAGELIST, TVSIL_NORMAL, (LPARAM)*images);
    ImageList_Destroy(old_images);
    SendMessageA(tree, TVM_SETINDENT, scaled(indent), 0);

#ifdef _WIN32
    scale_tree_font(tree, tree_proc);
#else
    (void)tree_proc;                            /* posix/controls.c: the letters follow the images */
#endif

    SendMessageA(text, EM_SETZOOM, percent == 100 ? 0 : percent, percent == 100 ? 0 : 100);
    return TRUE;
}
#endif
