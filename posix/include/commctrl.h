/* commctrl.h - tree view and image list */
#ifndef POSIX_COMMCTRL_H
#define POSIX_COMMCTRL_H
#include <windows.h>
#define InitCommonControls() ((void)0)
typedef struct ImageList *HIMAGELIST;
typedef struct TreeItem  *HTREEITEM;
#define ILC_MASK 1
#define CLR_NONE 0xFFFFFFFFu
HIMAGELIST ImageList_Create(int w, int h, UINT flags, int count, int grow);
void       ImageList_Destroy(HIMAGELIST list);
int        ImageList_ReplaceIcon(HIMAGELIST list, int index, HICON icon);
#define    ImageList_SetBkColor(list, color) ((void)(list))

#define NM_CLICK  ((UINT)-2)
#define NM_RETURN ((UINT)-4)
#define NM_RCLICK ((UINT)-5)

#define WC_TREEVIEWA "SysTreeView32"
#define TVS_HASLINES     0x0002
#define TVS_LINESATROOT  0x0004
#define TVS_TRACKSELECT  0x0200
#define TVS_SINGLEEXPAND 0x0400
#define TVS_NOSCROLL     0x2000
#define TVM_INSERTITEMA    0x1100
#define TVM_EXPAND         0x1102
#define TVM_SETINDENT      0x1107
#define TVM_GETIMAGELIST   0x1108
#define TVM_SETIMAGELIST   0x1109
#define TVM_GETNEXTITEM    0x110A
#define TVM_SELECTITEM     0x110B
#define TVM_GETITEMA       0x110C
#define TVM_HITTEST        0x1111
#define TVM_SETBKCOLOR     0x111D
#define TVM_SETTEXTCOLOR   0x111E
#define TVM_SETINSERTMARKCOLOR 0x1125
#define TVM_SETLINECOLOR   0x1128
#define TVN_SELCHANGEDA    ((UINT)-402)
#define TVN_ITEMEXPANDINGA ((UINT)-405)
#define TVN_KEYDOWN        ((UINT)-412)
#define TVI_ROOT ((HTREEITEM)(intptr_t)-0x10000)
#define TVI_LAST ((HTREEITEM)(intptr_t)-0x0FFFE)
#define TVIF_TEXT  1
#define TVIF_IMAGE 2
#define TVIF_PARAM 4
#define TVIF_STATE 8
#define TVIF_SELECTEDIMAGE 0x20
#define TVIS_BOLD     0x10
#define TVIS_EXPANDED 0x20
#define TVE_COLLAPSE 1
#define TVE_EXPAND   2
#define TVGN_PARENT 3
#define TVGN_CARET  9
#define TVSIL_NORMAL 0
#define TVSIL_STATE  2
#define TVHT_ONITEMICON  2
#define TVHT_ONITEMLABEL 4
#define TVHT_ONITEM      0x46
typedef struct TVITEMA {
    UINT mask; HTREEITEM hItem; UINT state, stateMask; char *pszText; int cchTextMax, iImage, iSelectedImage, cChildren;
    LPARAM lParam;
} TVITEMA;
typedef struct TVINSERTSTRUCTA { HTREEITEM hParent, hInsertAfter; TVITEMA item; } TVINSERTSTRUCTA;
typedef struct NMTREEVIEWA { NMHDR hdr; UINT action; TVITEMA itemOld, itemNew; POINT ptDrag; } NMTREEVIEWA;
typedef struct NMTVKEYDOWN { NMHDR hdr; WORD wVKey; UINT flags; } NMTVKEYDOWN;
typedef struct TVHITTESTINFO { POINT pt; UINT flags; HTREEITEM hItem; } TVHITTESTINFO;
#endif
