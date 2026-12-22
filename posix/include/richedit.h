/* richedit.h - the read-only text window of the readers */
#ifndef POSIX_RICHEDIT_H
#define POSIX_RICHEDIT_H
#include <windows.h>
#define EM_SETTABSTOPS     0x00CB
#define EM_SETBKGNDCOLOR   (WM_USER + 67)
#define EM_SETCHARFORMAT   (WM_USER + 68)
#define EM_SETEVENTMASK    (WM_USER + 69)
#define EM_STREAMIN        (WM_USER + 73)
#define EM_GETTEXTRANGE    (WM_USER + 75)
#define EM_SETOPTIONS      (WM_USER + 77)
#define EM_CANREDO         (WM_USER + 85)
#define EM_SETTEXTMODE     (WM_USER + 89)
#define EM_AUTOURLDETECT   (WM_USER + 91)
#define EM_SETSCROLLPOS    (WM_USER + 222)
#define EM_SETZOOM         (WM_USER + 225)
#define ECOOP_OR 2
#define ECO_AUTOWORDSELECTION 1
#define ECO_AUTOVSCROLL 0x40
#define ENM_KEYEVENTS   0x00010000
#define ENM_MOUSEEVENTS 0x00020000
#define ENM_LINK        0x04000000
#define EN_MSGFILTER 0x0700
#define EN_LINK      0x070B
#define TM_RICHTEXT 2
#define SF_TEXT 1
#define SCF_ALL 4
#define CFM_BOLD 1
#define CFM_ITALIC 2
#define CFM_UNDERLINE 4
#define CFM_STRIKEOUT 8
#define CFM_CHARSET 0x08000000
#define CFM_FACE    0x20000000
#define CFM_COLOR   0x40000000
#define CFM_SIZE    0x80000000u
typedef struct CHARRANGE { LONG cpMin, cpMax; } CHARRANGE;
typedef struct TEXTRANGEA { CHARRANGE chrg; LPSTR lpstrText; } TEXTRANGEA;
typedef DWORD (*EDITSTREAMCALLBACK)(DWORD_PTR cookie, LPBYTE buffer, LONG size, LONG *done);
typedef struct EDITSTREAM { DWORD_PTR dwCookie; DWORD dwError; EDITSTREAMCALLBACK pfnCallback; } EDITSTREAM;
typedef struct CHARFORMATA {
    UINT cbSize; DWORD dwMask, dwEffects; LONG yHeight, yOffset; COLORREF crTextColor; BYTE bCharSet, bPitchAndFamily;
    char szFaceName[32];
} CHARFORMATA;
typedef struct CHARFORMAT2A {
    UINT cbSize; DWORD dwMask, dwEffects; LONG yHeight, yOffset; COLORREF crTextColor; BYTE bCharSet, bPitchAndFamily;
    char szFaceName[32]; WORD wWeight;
} CHARFORMAT2A;
typedef struct MSGFILTER { NMHDR nmhdr; UINT msg; WPARAM wParam; LPARAM lParam; } MSGFILTER;
typedef struct ENLINK { NMHDR nmhdr; UINT msg; WPARAM wParam; LPARAM lParam; CHARRANGE chrg; } ENLINK;
#endif
