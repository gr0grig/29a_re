/* controls.c - tree view, rich edit (read-only), label, button and password field for posix/user.c */
#include <ctype.h>
#include <commctrl.h>
#include <richedit.h>
#include "miniwin.h"

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define WM_MOUSELEAVE_ 0x02A3

static int point_x(LPARAM l) { return (short)LOWORD(l); }
static int point_y(LPARAM l) { return (short)HIWORD(l); }

/* ------------------------------------------------------------------------ */
/* image list                                                                */
/* ------------------------------------------------------------------------ */

struct ImageList { int size, count; HICON icon[16]; };

HIMAGELIST ImageList_Create(int w, int h, UINT flags, int count, int grow)
{
    HIMAGELIST list = calloc(1, sizeof *list);

    (void)h; (void)flags; (void)count; (void)grow;
    list->size = w;
    return list;
}

void ImageList_Destroy(HIMAGELIST list) { free(list); }

int ImageList_ReplaceIcon(HIMAGELIST list, int index, HICON icon)
{
    if (index < 0)
        index = list->count;
    if (index >= 16)
        return -1;
    list->icon[index] = icon;
    list->count = MAX(list->count, index + 1);
    return index;
}

/* ------------------------------------------------------------------------ */
/* tree view                                                                 */
/* ------------------------------------------------------------------------ */

struct TreeItem {
    struct TreeItem *parent, *child, *next;
    char *text;
    UINT state;
    int image;
    LPARAM param;
};

typedef struct Tree {
    struct TreeItem root, *caret, *hot;
    HIMAGELIST images;
    int indent, size;                           /* size: of the images and of a row */
    FontObject *font[2];                        /* NULL: font_ui() */
    COLORREF back, ink, line;
} Tree;

static HTREEITEM tree_next(const Tree *t, HTREEITEM i)          /* the next one on the screen */
{
    if (i->child != NULL && (i == &t->root || (i->state & TVIS_EXPANDED)))
        return i->child;
    while (i != &t->root && i->next == NULL)
        i = i->parent;
    return i == &t->root ? NULL : i->next;
}

static int tree_row(const Tree *t, HTREEITEM item)              /* -1: inside a closed branch */
{
    HTREEITEM i;
    int n = 0;

    for (i = t->root.child; i != NULL; i = tree_next(t, i), n++)
        if (i == item)
            return n;
    return -1;
}

static int tree_rows(const Tree *t)
{
    HTREEITEM i;
    int n = 0;

    for (i = t->root.child; i != NULL; i = tree_next(t, i))
        n++;
    return n;
}

static int tree_image_x(const Tree *t, HTREEITEM i)
{
    int x = 0;

    for (; i->parent != &t->root; i = i->parent)
        x += t->indent;
    return x + t->indent;                       /* TVS_LINESATROOT */
}

static FontObject *tree_font(const Tree *t, HTREEITEM i)
{
    int bold = (i->state & TVIS_BOLD) != 0;

    return t->font[bold] != NULL ? t->font[bold] : font_ui(bold);
}

/* The rows and the letters grow with the images (16: as in the originals); see win32/ui_scale.h. */
static void tree_scale(Tree *t, int size)
{
    int i;

    if (size == t->size)
        return;
    t->size = size;
    for (i = 0; i < 2; i++) {
        if (t->font[i] != NULL)
            font_close(t->font[i]);
        t->font[i] = size == 16 ? NULL : font_open("Tahoma", -(11 * size + 8) / 16, i ? 700 : 400);
    }
}

static void tree_changed(HWND w)
{
    Tree *t = w->data;
    int rows = tree_rows(t), page = MAX(w->h / t->size, 1);

    scroll_set(w, !(w->style & TVS_NOSCROLL) && rows > page, w->bar.pos, page, rows);
    InvalidateRect(w, NULL, TRUE);
}

static void tree_show(HWND w, HTREEITEM i)      /* scrolls it into view */
{
    int row = tree_row(w->data, i), pos = w->bar.pos;

    if (!w->bar.shown || row < 0)
        return;
    if (row < pos)
        pos = row;
    if (row >= pos + w->bar.page)
        pos = row - w->bar.page + 1;
    scroll_set(w, 1, pos, w->bar.page, w->bar.max);
}

static void tree_notify(HWND w, UINT code, UINT action, HTREEITEM old, HTREEITEM item)
{
    NMTREEVIEWA n;

    memset(&n, 0, sizeof n);
    n.action = action;
    n.itemOld.hItem = old;
    n.itemOld.lParam = old != NULL ? old->param : 0;
    n.itemNew.hItem = item;
    n.itemNew.lParam = item != NULL ? item->param : 0;
    n.itemNew.state = item != NULL ? item->state : 0;
    notify(w, code, &n.hdr);
}

static void tree_expand(HWND w, HTREEITEM i, int open)
{
    Tree *t = w->data;
    HTREEITEM c;

    if (i == NULL || i->child == NULL || !(i->state & TVIS_EXPANDED) == !open)
        return;
    tree_notify(w, TVN_ITEMEXPANDINGA, open ? TVE_EXPAND : TVE_COLLAPSE, NULL, i);
    i->state = open ? i->state | TVIS_EXPANDED : i->state & ~TVIS_EXPANDED;
    tree_changed(w);
    for (c = t->caret; !open && c != NULL && c != &t->root; c = c->parent)
        if (c == i && t->caret != i) {          /* the caret does not stay in a closed branch */
            c = t->caret;
            t->caret = i;
            tree_notify(w, TVN_SELCHANGEDA, 0, c, i);
            break;
        }
}

static void tree_select(HWND w, HTREEITEM i)
{
    Tree *t = w->data;
    HTREEITEM old = t->caret, p;

    if (i == old)
        return;
    for (p = i != NULL ? i->parent : NULL; p != NULL && p != &t->root; p = p->parent)
        tree_expand(w, p, 1);
    t->caret = i;
    if (i != NULL)
        tree_show(w, i);
    InvalidateRect(w, NULL, TRUE);
    tree_notify(w, TVN_SELCHANGEDA, 0, old, i);
}

static HTREEITEM tree_hit(HWND w, int x, int y, UINT *flags)
{
    Tree *t = w->data;
    HTREEITEM i;
    int row = y / t->size + w->bar.pos, ix;

    *flags = 1;                                 /* TVHT_NOWHERE */
    if (y < 0 || x < 0)
        return NULL;
    for (i = t->root.child; i != NULL && row > 0; row--)
        i = tree_next(t, i);
    if (i == NULL)
        return NULL;
    ix = tree_image_x(t, i);
    *flags = x < ix ? 8 : x < ix + t->size + 2 ? TVHT_ONITEMICON :
             x < ix + t->size + 6 + font_width(tree_font(t, i), i->text, (int)strlen(i->text)) ? TVHT_ONITEMLABEL : 0x20;
    return i;
}

/* A click selects the item, opens it and closes the branch that was open before (TVS_SINGLEEXPAND). */
static void tree_click(HWND w, int x, int y, UINT code)
{
    Tree *t = w->data;
    HTREEITEM i, old = t->caret, p, q;
    NMHDR header;
    UINT flags;

    SetFocus(w);
    i = tree_hit(w, x, y, &flags);
    if (code == NM_CLICK && i != NULL && (flags & TVHT_ONITEM)) {
        if (i == old) {
            tree_expand(w, i, !(i->state & TVIS_EXPANDED));
        } else {
            tree_select(w, i);
            for (p = old; p != NULL && p != &t->root; p = p->parent) {
                for (q = i; q != NULL && q != p; q = q->parent)
                    ;
                if (q == p)
                    break;                      /* a common branch stays open */
                tree_expand(w, p, 0);
            }
            tree_expand(w, i, 1);
        }
    }
    if (w->cls != NULL)
        notify(w, code, &header);
}

static void tree_key(HWND w, int key)
{
    Tree *t = w->data;
    HTREEITEM i = t->caret, k, last = NULL;
    NMTVKEYDOWN n;
    NMHDR header;
    int steps;

    memset(&n, 0, sizeof n);
    n.wVKey = (WORD)key;
    notify(w, TVN_KEYDOWN, &n.hdr);
    if (w->style & WS_DISABLED)
        return;
    if (i == NULL) {
        if (key >= VK_PRIOR && key <= VK_DOWN)
            tree_select(w, t->root.child);
        return;
    }
    steps = key == VK_PRIOR || key == VK_NEXT ? MAX(w->h / t->size - 1, 1) : 1;
    switch (key) {
    case VK_RETURN: notify(w, NM_RETURN, &header); break;
    case VK_HOME:   tree_select(w, t->root.child); break;
    case VK_END:
        for (k = t->root.child; k != NULL; k = tree_next(t, k))
            last = k;
        tree_select(w, last);
        break;
    case VK_DOWN:
    case VK_NEXT:
        for (; steps > 0 && (k = tree_next(t, i)) != NULL; steps--)
            i = k;
        tree_select(w, i);
        break;
    case VK_UP:
    case VK_PRIOR:
        for (; steps > 0 && i != t->root.child; steps--) {
            for (k = t->root.child; k != i; k = tree_next(t, k))
                last = k;
            i = last;
        }
        tree_select(w, i);
        break;
    case VK_LEFT:
        if (i->child != NULL && (i->state & TVIS_EXPANDED))
            tree_expand(w, i, 0);
        else if (i->parent != &t->root)
            tree_select(w, i->parent);
        break;
    case VK_RIGHT:
        if (i->child != NULL && (i->state & TVIS_EXPANDED))
            tree_select(w, i->child);
        else
            tree_expand(w, i, 1);
        break;
    case VK_ADD:      tree_expand(w, i, 1); break;
    case VK_SUBTRACT: tree_expand(w, i, 0); break;
    }
}

static void tree_paint(HWND w, HDC dc)
{
    Tree *t = w->data;
    HTREEITEM i, p;
    int row = 0, x, y, mid, px, width;

    dc_fill(dc, 0, 0, w->w, w->h, t->back);
    SetBkMode(dc, TRANSPARENT);
    for (i = t->root.child; i != NULL; i = tree_next(t, i), row++) {
        y = (row - w->bar.pos) * t->size;
        if (y <= -t->size || y >= w->h)
            continue;
        x = tree_image_x(t, i);
        mid = y + t->size / 2;
        if (w->style & TVS_HASLINES) {
            px = x - t->indent + t->size / 2;
            dc_dots(dc, px, mid, x - 2, mid, t->line);
            if (i != t->root.child)
                dc_dots(dc, px, y, px, mid, t->line);
            if (i->next != NULL)
                dc_dots(dc, px, mid, px, y + t->size - 1, t->line);
            for (p = i->parent; p != &t->root; p = p->parent)
                if (p->next != NULL) {
                    px = tree_image_x(t, p) - t->indent + t->size / 2;
                    dc_dots(dc, px, y, px, y + t->size - 1, t->line);
                }
        }
        if (t->images != NULL && i->image < t->images->count)
            dc_icon(dc, x, y, t->size, t->images->icon[i->image]);
        x += t->size + 2;
        width = font_width(tree_font(t, i), i->text, (int)strlen(i->text));
        SelectObject(dc, tree_font(t, i));
        SetTextColor(dc, t->ink);
        if (i == t->caret && focus_window() == w) {
            dc_fill(dc, x, y, x + width + 4, y + t->size, COLOR_SELECTION);
            SetTextColor(dc, RGB(255, 255, 255));
        }
        TextOutA(dc, x + 2, y + 1, i->text, (int)strlen(i->text));
        if (i == t->hot && (w->style & TVS_TRACKSELECT))
            dc_fill(dc, x + 2, y + 1 + tree_font(t, i)->underline, x + 2 + width, y + 2 + tree_font(t, i)->underline, t->ink);
    }
}

static void tree_free(HTREEITEM i)
{
    HTREEITEM next;

    for (; i != NULL; i = next) {
        next = i->next;
        tree_free(i->child);
        free(i->text);
        free(i);
    }
}

static LRESULT tree_proc(HWND w, UINT msg, WPARAM wparam, LPARAM lparam)
{
    Tree *t = w->data;
    HTREEITEM i, *link;
    UINT flags;

    switch (msg) {
    case WM_CREATE:
        t = w->data = calloc(1, sizeof *t);
        t->indent = 19;
        t->size = 16;
        t->back = RGB(255, 255, 255);
        t->line = COLOR_SHADOW;
        return 0;
    case WM_DESTROY:
        tree_free(t->root.child);
        tree_scale(t, 16);
        free(t);
        w->data = NULL;
        return 0;
    case WM_SIZE:
        tree_changed(w);
        return 0;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(w, NULL, TRUE);
        return 0;
    case WM_PAINT:
        if (wparam != 0) {
            tree_paint(w, (HDC)wparam);
        } else if (w->invalid) {
            PAINTSTRUCT ps;
            BeginPaint(w, &ps);
            tree_paint(w, ps.hdc);
            EndPaint(w, &ps);
        }
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_VSCROLL:
        scroll_set(w, 1, (int)lparam, w->bar.page, w->bar.max);
        InvalidateRect(w, NULL, TRUE);
        return 0;
    case WM_MOUSEWHEEL:
        if (w->bar.shown)
            SendMessageA(w, WM_VSCROLL, 0, w->bar.pos - (short)HIWORD(wparam) / 40);
        return 0;
    case WM_MOUSEMOVE:
    case WM_MOUSELEAVE_:
        i = msg == WM_MOUSEMOVE ? tree_hit(w, point_x(lparam), point_y(lparam), &flags) : NULL;
        if (i != NULL && !(flags & TVHT_ONITEM))
            i = NULL;
        if (i != t->hot && (w->style & TVS_TRACKSELECT))
            InvalidateRect(w, NULL, TRUE);
        t->hot = i;
        return 0;
    case WM_LBUTTONDOWN:
        tree_click(w, point_x(lparam), point_y(lparam), NM_CLICK);
        return 0;
    case WM_RBUTTONUP:
        tree_click(w, point_x(lparam), point_y(lparam), NM_RCLICK);
        return 0;
    case WM_KEYDOWN:
        tree_key(w, (int)wparam);
        return 0;
    case TVM_INSERTITEMA: {
        const TVINSERTSTRUCTA *n = (const TVINSERTSTRUCTA *)lparam;
        HTREEITEM parent = n->hParent == TVI_ROOT || n->hParent == NULL ? &t->root : n->hParent;
        i = calloc(1, sizeof *i);
        i->parent = parent;
        i->text = strdup(n->item.pszText);
        i->state = n->item.state & n->item.stateMask;
        i->image = n->item.iImage;
        i->param = n->item.lParam;
        for (link = &parent->child; *link != NULL; link = &(*link)->next)
            ;
        *link = i;
        tree_changed(w);
        return (LRESULT)i;
    }
    case TVM_EXPAND:
        tree_expand(w, (HTREEITEM)lparam, wparam == TVE_EXPAND);
        return 1;
    case TVM_SETINDENT:    t->indent = (int)wparam; return 0;
    case TVM_SETIMAGELIST:
        if (wparam == TVSIL_NORMAL)             /* no item has a state image */
            t->images = (HIMAGELIST)lparam;
        if (wparam == TVSIL_NORMAL && t->images != NULL) {
            tree_scale(t, t->images->size);
            tree_changed(w);
        }
        return 0;
    case TVM_SETBKCOLOR:   t->back = (COLORREF)lparam; return 0;
    case TVM_SETTEXTCOLOR: t->ink = (COLORREF)lparam; return 0;
    case TVM_SETLINECOLOR: t->line = (COLORREF)lparam; return 0;
    case TVM_GETNEXTITEM:
        i = (HTREEITEM)lparam;
        if (wparam == TVGN_CARET)
            return (LRESULT)t->caret;
        return wparam == TVGN_PARENT && i != NULL && i->parent != &t->root ? (LRESULT)i->parent : 0;
    case TVM_SELECTITEM:
        tree_select(w, (HTREEITEM)lparam);
        return 1;
    case TVM_GETITEMA: {
        TVITEMA *item = (TVITEMA *)lparam;
        i = item->hItem;
        if (i == NULL) {
            if ((item->mask & TVIF_TEXT) && item->cchTextMax > 0)
                item->pszText[0] = '\0';
            return 0;
        }
        if (item->mask & TVIF_TEXT)
            snprintf(item->pszText, item->cchTextMax, "%s", i->text);
        if (item->mask & TVIF_PARAM)
            item->lParam = i->param;
        if (item->mask & TVIF_STATE)
            item->state = i->state;
        return 1;
    }
    case TVM_HITTEST: {
        TVHITTESTINFO *hit = (TVHITTESTINFO *)lparam;
        return (LRESULT)(hit->hItem = tree_hit(w, hit->pt.x, hit->pt.y, &hit->flags));
    }
    }
    return DefWindowProcA(w, msg, wparam, lparam);
}

/* ------------------------------------------------------------------------ */
/* rich edit                                                                 */
/* ------------------------------------------------------------------------ */

typedef struct Edit {
    char *text;
    int length;
    int *line, lines;                           /* start of each line on the screen; line[lines] = length */
    CHARRANGE *link;
    int links;
    FontObject *font;
    COLORREF back, ink;
    int tab, detect, width;
    char face[32];
    int points, zoom, tab_units;                /* points: in 1/20; zoom: in percent, 0 = 100 */
    DWORD events;
    int anchor, caret, selecting;               /* selected text */
} Edit;

#define MARGIN 1

static int advance(const Edit *e, int x, unsigned char c)
{
    return c == '\t' ? (x / e->tab + 1) * e->tab : x + e->font->glyph[c].advance;
}

static void edit_font(Edit *e)
{
    FontObject *old = e->font;
    int zoom = e->zoom ? e->zoom : 100;

    e->font = font_open(e->face, -(e->points * 96 * zoom / 144000), 400);
    if (old != NULL)
        font_close(old);
    if (e->tab_units != 0)                      /* a quarter of a character per unit */
        e->tab = MAX(e->tab_units * e->font->average / 4, 1);
    else
        e->tab = 48 * zoom / 100;
}

/* Breaks the text into lines of the window's width */
static void edit_layout(HWND w, int keep)
{
    Edit *e = w->data;
    int first = keep && e->lines > 0 ? e->line[MIN(w->bar.pos, e->lines - 1)] : 0;
    int limit, i, x, start = 0, space = -1, room = 0, page, pos;

    if (e->font == NULL)
        return;
    limit = w->w - SCROLL_W - 2 * MARGIN;
    e->width = w->w;
    e->lines = 0;
    for (i = x = 0; i <= e->length; i++) {
        if (e->lines + 2 >= room) {
            room = room * 2 + 256;
            e->line = realloc(e->line, room * sizeof *e->line);
        }
        if (i == e->length) {
            e->line[e->lines++] = start;
            break;
        }
        if (e->text[i] == '\n') {
            e->line[e->lines++] = start;
            start = i + 1;
            x = 0;
            space = -1;
            continue;
        }
        x = advance(e, x, e->text[i]);
        if (e->text[i] == ' ' || e->text[i] == '\t') {
            space = i;                          /* spaces may hang over the edge */
        } else if (x > limit && i > start) {
            e->line[e->lines++] = start;
            start = space >= start ? space + 1 : i;
            i = start - 1;
            x = 0;
            space = -1;
        }
    }
    e->line[e->lines] = e->length;
    page = MAX(w->h / e->font->height, 1);
    for (pos = 0; pos + 1 < e->lines && e->line[pos + 1] <= first; pos++)
        ;
    scroll_set(w, e->lines > page, keep ? pos : 0, page, e->lines);
    InvalidateRect(w, NULL, TRUE);
}

static void edit_set_text(HWND w, const char *text, int length)
{
    static const char *const start[] = { "http://", "https://", "ftp://", "www.", "mailto:", "news:", "file:", "gopher://" };
    Edit *e = w->data;
    int i, k, n, end, room = 0;

    free(e->text);
    e->text = malloc(length + 1);
    for (i = n = 0; i < length && text[i] != '\0'; i++) {
        if (text[i] == '\r' && i + 1 < length && text[i + 1] == '\n')
            continue;
        e->text[n++] = text[i] == '\r' ? '\n' : text[i];
    }
    e->text[n] = '\0';
    e->length = n;
    e->anchor = e->caret = 0;
    e->links = 0;
    for (i = 0; i < n && e->detect; i++) {
        if (i > 0 && (isalnum((unsigned char)e->text[i - 1])))
            continue;
        for (k = 0; k < 8 && strncasecmp(e->text + i, start[k], strlen(start[k])) != 0; k++)
            ;
        if (k == 8)
            continue;
        for (end = i; end < n && (unsigned char)e->text[end] > ' ' && strchr("<>\"|", e->text[end]) == NULL; end++)
            ;
        while (end > i && strchr(".,;:!?)]}'", e->text[end - 1]) != NULL)
            end--;
        if (end <= i + (int)strlen(start[k]))
            continue;
        if (e->links == room) {
            room = room * 2 + 16;
            e->link = realloc(e->link, room * sizeof *e->link);
        }
        e->link[e->links].cpMin = i;
        e->link[e->links++].cpMax = end;
        i = end;
    }
    edit_layout(w, 0);
}

static int edit_hit(HWND w, int x, int y)       /* character position */
{
    Edit *e = w->data;
    int row = w->bar.pos + (y < 0 ? -1 : y / e->font->height), i, at = 0, next;

    if (row < 0 || e->lines == 0)
        return 0;
    if (row >= e->lines)
        return e->length;
    for (i = e->line[row]; i < e->line[row + 1] && e->text[i] != '\n'; i++) {
        next = advance(e, at, e->text[i]);
        if (x - MARGIN < (at + next) / 2)
            break;
        at = next;
    }
    return i;
}

static const CHARRANGE *edit_link_at(HWND w, int x, int y)
{
    Edit *e = w->data;
    int row = w->bar.pos + y / e->font->height, i, at = 0, next, k;

    if (row < 0 || row >= e->lines)
        return NULL;
    for (i = e->line[row]; i < e->line[row + 1]; i++) {
        next = advance(e, at, e->text[i]);
        if (x - MARGIN >= at && x - MARGIN < next)
            for (k = 0; k < e->links; k++)
                if (i >= e->link[k].cpMin && i < e->link[k].cpMax)
                    return &e->link[k];
        at = next;
    }
    return NULL;
}

static void edit_paint(HWND w, HDC dc)
{
    Edit *e = w->data;
    int row, i, x, next, y, k = 0, from = MIN(e->anchor, e->caret), to = MAX(e->anchor, e->caret), marked, linked;

    dc_fill(dc, 0, 0, w->w, w->h, e->back);
    if (e->font == NULL)
        return;
    SelectObject(dc, e->font);
    SetBkMode(dc, TRANSPARENT);
    for (row = w->bar.pos; row < e->lines; row++) {
        y = (row - w->bar.pos) * e->font->height;
        if (y >= w->h)
            break;
        for (i = e->line[row], x = 0; i < e->line[row + 1] && e->text[i] != '\n'; i++, x = next) {
            next = advance(e, x, e->text[i]);
            while (k < e->links && e->link[k].cpMax <= i)
                k++;
            linked = k < e->links && i >= e->link[k].cpMin;
            marked = i >= from && i < to;
            if (marked)
                dc_fill(dc, MARGIN + x, y, MARGIN + next, y + e->font->height, COLOR_SELECTION);
            SetTextColor(dc, marked ? RGB(255, 255, 255) : linked ? RGB(0, 0, 255) : e->ink);
            if (e->text[i] != '\t')
                TextOutA(dc, MARGIN + x, y, &e->text[i], 1);
            if (linked)
                dc_fill(dc, MARGIN + x, y + e->font->underline, MARGIN + next, y + e->font->underline + 1, RGB(0, 0, 255));
        }
    }
}

static void edit_copy(const Edit *e)
{
    int from = MIN(e->anchor, e->caret), to = MAX(e->anchor, e->caret), n = 0;
    char *out;
    unsigned char c;

    if (from == to || (out = malloc((to - from) * 2 + 1)) == NULL)
        return;
    for (; from < to; from++) {                 /* as UTF-8 */
        c = e->text[from];
        if (c < 0x80) {
            out[n++] = c;
        } else {
            out[n++] = (char)(0xC0 | c >> 6);
            out[n++] = (char)(0x80 | (c & 0x3F));
        }
    }
    out[n] = '\0';
    plat_copy(out);
    free(out);
}

static LRESULT rich_proc(HWND w, UINT msg, WPARAM wparam, LPARAM lparam)
{
    Edit *e = w->data;
    const CHARRANGE *link;
    ENLINK n;

    /* The parent sees the input first.  An ENLINK is a MSGFILTER with a range behind it, and the readers of the
     * issues 5 and 6 take one for the other: the range is then empty. */
    if (e != NULL && ((msg >= WM_MOUSEMOVE && msg <= WM_RBUTTONDBLCLK && (e->events & ENM_MOUSEEVENTS)) ||
                      ((msg == WM_KEYDOWN || msg == WM_KEYUP) && (e->events & ENM_KEYEVENTS)))) {
        memset(&n, 0, sizeof n);
        n.msg = msg;
        n.wParam = wparam;
        n.lParam = lparam;
        if (notify(w, EN_MSGFILTER, &n.nmhdr) != 0 || w->cls == NULL)
            return 0;
        if (msg != WM_KEYDOWN && msg != WM_KEYUP && (e->events & ENM_LINK) && e->font != NULL &&
            (link = edit_link_at(w, point_x(lparam), point_y(lparam))) != NULL) {
            n.chrg = *link;
            if (notify(w, EN_LINK, &n.nmhdr) != 0 || w->cls == NULL)
                return 0;
        }
    }
    switch (msg) {
    case WM_CREATE:
        e = w->data = calloc(1, sizeof *e);
        e->tab = 48;                            /* half an inch */
        e->back = RGB(255, 255, 255);
        return 0;
    case WM_DESTROY:
        free(e->text);
        free(e->line);
        free(e->link);
        free(e);
        w->data = NULL;
        return 0;
    case WM_SIZE:
        if (e->width != w->w)
            edit_layout(w, 1);
        else if (e->font != NULL)
            scroll_set(w, e->lines > w->h / e->font->height, w->bar.pos, MAX(w->h / e->font->height, 1), e->lines);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(w, &ps);
        edit_paint(w, ps.hdc);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_SETTEXT:
        edit_set_text(w, (const char *)lparam, (int)strlen((const char *)lparam));
        return TRUE;
    case WM_VSCROLL:
        scroll_set(w, w->bar.shown, (int)lparam, w->bar.page, w->bar.max);
        InvalidateRect(w, NULL, TRUE);
        return 0;
    case WM_MOUSEWHEEL:
        SendMessageA(w, WM_VSCROLL, 0, w->bar.pos - (short)HIWORD(wparam) / 40);
        return 0;
    case WM_KEYDOWN: {
        int page = MAX(w->bar.page - 1, 1), pos = w->bar.pos;
        if ((key_mods() & PM_CTRL) && wparam == 'A') {
            e->anchor = 0;
            e->caret = e->length;
            InvalidateRect(w, NULL, TRUE);
        } else if ((key_mods() & PM_CTRL) && wparam == 'C') {
            edit_copy(e);
        }
        pos = wparam == VK_UP ? pos - 1 : wparam == VK_DOWN ? pos + 1 : wparam == VK_PRIOR ? pos - page :
              wparam == VK_NEXT ? pos + page : wparam == VK_HOME ? 0 : wparam == VK_END ? w->bar.max : pos;
        if (pos != w->bar.pos)
            SendMessageA(w, WM_VSCROLL, 0, pos);
        return 0;
    }
    case WM_LBUTTONDOWN:
        SetFocus(w);
        e->anchor = e->caret = edit_hit(w, point_x(lparam), point_y(lparam));
        e->selecting = 1;
        capture(w);
        InvalidateRect(w, NULL, TRUE);
        return 0;
    case WM_MOUSEMOVE:
        if (e->selecting) {
            if (point_y(lparam) < 0 || point_y(lparam) >= w->h)
                SendMessageA(w, WM_VSCROLL, 0, w->bar.pos + (point_y(lparam) < 0 ? -1 : 1));
            e->caret = edit_hit(w, point_x(lparam), point_y(lparam));
            InvalidateRect(w, NULL, TRUE);
        }
        return 0;
    case WM_LBUTTONUP:
        e->selecting = 0;
        if (captured() == w)
            capture(NULL);
        return 0;
    case EM_SETBKGNDCOLOR: e->back = (COLORREF)lparam; return 0;
    case EM_SETEVENTMASK:  e->events = (DWORD)lparam; return 0;
    case EM_AUTOURLDETECT: e->detect = (int)wparam; return 0;
    case EM_SETTABSTOPS:
        e->tab_units = (int)*(const UINT *)lparam;
        edit_font(e);
        edit_layout(w, 1);
        return TRUE;
    case EM_SETCHARFORMAT: {
        const CHARFORMATA *f = (const CHARFORMATA *)lparam;
        snprintf(e->face, sizeof e->face, "%s", f->szFaceName);
        e->points = (int)f->yHeight;
        edit_font(e);
        e->ink = f->crTextColor;
        edit_layout(w, 1);
        return 1;
    }
    case EM_SETZOOM:
        e->zoom = lparam != 0 ? (int)(wparam * 100 / lparam) : 0;
        if (e->font != NULL) {
            edit_font(e);
            edit_layout(w, 1);
        }
        return TRUE;
    case EM_STREAMIN: {
        EDITSTREAM *s = (EDITSTREAM *)lparam;
        char *text = NULL;
        int length = 0, room = 0;
        LONG done = 0;
        do {
            if (length + 4096 > room)
                text = realloc(text, room = room * 2 + 65536);
            s->dwError = s->pfnCallback(s->dwCookie, (BYTE *)text + length, 4096, &done);
            length += done;
        } while (s->dwError == 0 && done > 0);
        edit_set_text(w, text, length);
        free(text);
        return length;
    }
    case EM_GETTEXTRANGE: {
        const TEXTRANGEA *r = (const TEXTRANGEA *)lparam;
        int count = MIN((int)r->chrg.cpMax, e->length) - (int)r->chrg.cpMin;
        count = MAX(0, MIN(count, 255));        /* the buffers of the readers have 260 bytes */
        if (count > 0)
            memcpy(r->lpstrText, e->text + r->chrg.cpMin, count);
        r->lpstrText[count] = '\0';
        return count;
    }
    case EM_SETSCROLLPOS:
        SendMessageA(w, WM_VSCROLL, 0, ((const POINT *)lparam)->y / MAX(e->font ? e->font->height : 1, 1));
        return 1;
    }
    return DefWindowProcA(w, msg, wparam, lparam);
}

/* ------------------------------------------------------------------------ */
/* label, button, password field                                             */
/* ------------------------------------------------------------------------ */

static LRESULT static_proc(HWND w, UINT msg, WPARAM wparam, LPARAM lparam)
{
    PAINTSTRUCT ps;
    HRSRC res;
    HDC src;
    RECT r;

    switch (msg) {
    case WM_CREATE:
        if ((w->style & 0x1F) == SS_BITMAP && (res = FindResourceA(NULL, w->text, RT_BITMAP)) != NULL) {
            Bitmap *b = bitmap_load(LoadResource(NULL, res), SizeofResource(NULL, res), NULL);
            if (b != NULL) {
                w->data = b;
                w->w = b->s.w;
                w->h = b->s.h;
            }
        }
        return 0;
    case WM_DESTROY:
        DeleteObject(w->data);
        w->data = NULL;
        return 0;
    case WM_SETTEXT:
        InvalidateRect(w, NULL, TRUE);
        break;
    case WM_PAINT:
        BeginPaint(w, &ps);
        if (w->data != NULL) {
            src = CreateCompatibleDC(ps.hdc);
            SelectObject(src, w->data);
            BitBlt(ps.hdc, 0, 0, w->w, w->h, src, 0, 0, SRCCOPY);
            DeleteDC(src);
        } else if ((w->style & 0x1F) != SS_BITMAP) {
            SelectObject(ps.hdc, w->font);
            SetBkMode(ps.hdc, TRANSPARENT);
            GetClientRect(w, &r);
            DrawTextA(ps.hdc, w->text, -1, &r, DT_WORDBREAK);
        }
        EndPaint(w, &ps);
        return 0;
    }
    return DefWindowProcA(w, msg, wparam, lparam);
}

static LRESULT button_proc(HWND w, UINT msg, WPARAM wparam, LPARAM lparam)
{
    int over = point_x(lparam) >= 0 && point_x(lparam) < w->w && point_y(lparam) >= 0 && point_y(lparam) < w->h, d;
    int *down = &w->iconic;
    PAINTSTRUCT ps;
    RECT r;

    switch (msg) {
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(w, NULL, TRUE);
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        SetFocus(w);
        *down = 1;
        capture(w);
        InvalidateRect(w, NULL, TRUE);
        return 0;
    case WM_MOUSEMOVE:
        if (captured() == w && *down != over) {
            *down = over;
            InvalidateRect(w, NULL, TRUE);
        }
        return 0;
    case WM_LBUTTONUP:
        if (captured() != w)
            return 0;
        capture(NULL);
        *down = 0;
        InvalidateRect(w, NULL, TRUE);
        if (over)
            SendMessageA(w->parent, WM_COMMAND, w->id, (LPARAM)w);
        return 0;
    case WM_KEYDOWN:
        if (wparam == VK_SPACE)
            SendMessageA(w->parent, WM_COMMAND, w->id, (LPARAM)w);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        BeginPaint(w, &ps);
        d = *down;
        dc_fill(ps.hdc, 0, 0, w->w, w->h, COLOR_FACE);
        dc_frame(ps.hdc, 0, 0, w->w, w->h, d ? COLOR_DARK : COLOR_LIGHT, d ? COLOR_LIGHT : COLOR_DARK);
        dc_frame(ps.hdc, 1, 1, w->w - 1, w->h - 1, d ? COLOR_SHADOW : COLOR_FACE, d ? COLOR_FACE : COLOR_SHADOW);
        if (focus_window() == w) {
            dc_dots(ps.hdc, 4, 4, w->w - 5, 4, 0);
            dc_dots(ps.hdc, 4, w->h - 5, w->w - 5, w->h - 5, 0);
            dc_dots(ps.hdc, 4, 4, 4, w->h - 5, 0);
            dc_dots(ps.hdc, w->w - 5, 4, w->w - 5, w->h - 5, 0);
        }
        SelectObject(ps.hdc, w->font);
        SetBkMode(ps.hdc, TRANSPARENT);
        SetRect(&r, d, d, w->w + d, w->h + d);
        DrawTextA(ps.hdc, w->text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        EndPaint(w, &ps);
        return 0;
    }
    return DefWindowProcA(w, msg, wparam, lparam);
}

static LRESULT field_proc(HWND w, UINT msg, WPARAM wparam, LPARAM lparam)
{
    char stars[128];
    PAINTSTRUCT ps;
    int n = w->text != NULL ? (int)strlen(w->text) : 0, x, i;

    switch (msg) {
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(w, NULL, TRUE);
        return 0;
    case WM_LBUTTONDOWN:
        SetFocus(w);
        return 0;
    case WM_CHAR:
        if (wparam >= ' ' && n < 100) {
            w->text = realloc(w->text, n + 2);
            w->text[n] = (char)wparam;
            w->text[n + 1] = '\0';
            InvalidateRect(w, NULL, TRUE);
        }
        return 0;
    case WM_KEYDOWN:
        if (wparam == VK_BACK && n > 0) {
            w->text[n - 1] = '\0';
            InvalidateRect(w, NULL, TRUE);
        }
        return 0;
    case WM_PAINT:
        BeginPaint(w, &ps);
        dc_fill(ps.hdc, 0, 0, w->w, w->h, RGB(255, 255, 255));
        dc_frame(ps.hdc, 0, 0, w->w, w->h, COLOR_SHADOW, COLOR_LIGHT);
        dc_frame(ps.hdc, 1, 1, w->w - 1, w->h - 1, COLOR_DARK, COLOR_FACE);
        SelectObject(ps.hdc, w->font);
        SetBkMode(ps.hdc, TRANSPARENT);
        for (i = 0; i < n; i++)
            stars[i] = w->style & ES_PASSWORD ? '*' : w->text[i];
        x = MIN(4, w->w - 6 - font_width(ps.hdc->font, stars, n));
        TextOutA(ps.hdc, x, 3, stars, n);
        x += font_width(ps.hdc->font, stars, n);
        if (focus_window() == w)
            dc_fill(ps.hdc, x, 3, x + 1, w->h - 3, 0);
        EndPaint(w, &ps);
        return 0;
    }
    return DefWindowProcA(w, msg, wparam, lparam);
}

void register_controls(void)
{
    static int done;

    if (done)
        return;
    done = 1;
    register_control("SysTreeView32", tree_proc, 0, 0);
    register_control("RichEdit20A", rich_proc, 0, 0);
    register_control("STATIC", static_proc, COLOR_FACE, 1);
    register_control("BUTTON", button_proc, COLOR_FACE, 1);
    register_control("EDIT", field_proc, RGB(255, 255, 255), 1);
}
