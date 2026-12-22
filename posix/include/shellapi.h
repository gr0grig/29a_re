/* shellapi.h - there is no tray icon here */
#include <windows.h>
#define NIM_ADD 0
#define NIM_DELETE 2
#define NIF_MESSAGE 1
#define NIF_ICON 2
#define NOTIFYICONDATAA_V1_SIZE 88
typedef struct NOTIFYICONDATAA { DWORD cbSize; HWND hWnd; UINT uID, uFlags, uCallbackMessage; HICON hIcon; } NOTIFYICONDATAA;
#define Shell_NotifyIconA(message, data) ((void)(data))
HINSTANCE ShellExecuteA(HWND window, LPCSTR verb, LPCSTR file, LPCSTR arguments, LPCSTR folder, int show);
