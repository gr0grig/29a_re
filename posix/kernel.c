/* kernel.c - files, INI files, modules, resources and time for posix/include/windows.h */
#include <sys/stat.h>
#include <shellapi.h>
#include "miniwin.h"

/* ------------------------------------------------------------------------ */
/* files.  Handles are small numbers, because OpenFile() returns an int      */
/* ------------------------------------------------------------------------ */

typedef struct View { char *base, *copy; size_t size; char name[1024]; int write; } View;

#define MAX_FILES 32
static struct { FILE *f; char name[1024]; int write; } files[MAX_FILES];
static View views[8];

static int file_index(HANDLE h)
{
    intptr_t i = (intptr_t)h;

    return i > 0 && i < MAX_FILES && files[i].f != NULL ? (int)i : 0;
}

HANDLE CreateFileA(LPCSTR name, DWORD access, DWORD share, void *security, DWORD how, DWORD flags, HANDLE t)
{
    struct stat st;
    int i;

    (void)share; (void)security; (void)how; (void)flags; (void)t;
    for (i = 1; i < MAX_FILES; i++) {
        if (files[i].f != NULL)
            continue;
        port_path(name, files[i].name, sizeof files[i].name);
        files[i].write = (access & GENERIC_WRITE) != 0;
        if (stat(files[i].name, &st) != 0 || !S_ISREG(st.st_mode))
            return INVALID_HANDLE_VALUE;
        files[i].f = fopen(files[i].name, files[i].write ? "r+b" : "rb");
        return files[i].f != NULL ? (HANDLE)(intptr_t)i : INVALID_HANDLE_VALUE;
    }
    return INVALID_HANDLE_VALUE;
}

HFILE OpenFile(LPCSTR name, OFSTRUCT *of, UINT style)
{
    (void)of; (void)style;
    return (HFILE)(intptr_t)CreateFileA(name, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
}

BOOL ReadFile(HANDLE file, void *buffer, DWORD size, DWORD *done, void *overlapped)
{
    int i = file_index(file);

    (void)overlapped;
    *done = i ? (DWORD)fread(buffer, 1, size, files[i].f) : 0;
    return i != 0;
}

DWORD GetFileSize(HANDLE file, DWORD *high)
{
    struct stat st;
    int i = file_index(file);

    (void)high;
    return i && fstat(fileno(files[i].f), &st) == 0 ? (DWORD)st.st_size : INVALID_FILE_SIZE;
}

BOOL CloseHandle(HANDLE handle)
{
    int i = file_index(handle);

    if (i) {
        fclose(files[i].f);
        files[i].f = NULL;
    }
    return i != 0;
}

/* a mapping is its file + 0x100 */
HANDLE CreateFileMappingA(HANDLE file, void *security, DWORD protect, DWORD high, DWORD low, LPCSTR name)
{
    int i = file_index(file);

    (void)security; (void)protect; (void)high; (void)low; (void)name;
    return i ? (HANDLE)(intptr_t)(i + 0x100) : NULL;
}

void *MapViewOfFile(HANDLE mapping, DWORD access, DWORD high, DWORD low, size_t size)
{
    int i = file_index((HANDLE)((intptr_t)mapping - 0x100)), v;

    (void)high; (void)low; (void)size;
    for (v = 0; i && v < 8; v++) {
        if (views[v].base != NULL)
            continue;
        views[v].size = GetFileSize((HANDLE)(intptr_t)i, NULL);
        views[v].base = calloc(1, views[v].size + 4096);        /* the rest of the last page is zero */
        views[v].copy = malloc(views[v].size + 1);
        if (views[v].base == NULL || views[v].copy == NULL)
            return NULL;
        rewind(files[i].f);
        views[v].size = fread(views[v].base, 1, views[v].size, files[i].f);
        memcpy(views[v].copy, views[v].base, views[v].size);
        strcpy(views[v].name, files[i].name);
        views[v].write = (access & FILE_MAP_WRITE) != 0;
        return views[v].base;
    }
    return NULL;
}

BOOL UnmapViewOfFile(const void *base)
{
    FILE *f;
    int v;

    for (v = 0; v < 8; v++) {
        if (views[v].base == NULL || views[v].base != base)
            continue;
        if (views[v].write && memcmp(views[v].base, views[v].copy, views[v].size) != 0 &&
            (f = fopen(views[v].name, "r+b")) != NULL) {
            fwrite(views[v].base, 1, views[v].size, f);
            fclose(f);
        }
        free(views[v].base);
        free(views[v].copy);
        views[v].base = NULL;
        return TRUE;
    }
    return FALSE;
}

/* Whole pages, like Windows, and a little more: the readers decrypt one block too many.  The issue 4 reader frees some
 * memory twice, which Windows refuses; so the blocks in use are known. */
static void *blocks[64];

void *VirtualAlloc(void *address, size_t size, DWORD type, DWORD protect)
{
    int i;

    (void)address; (void)type; (void)protect;
    for (i = 0; i < 64; i++)
        if (blocks[i] == NULL)
            return blocks[i] = calloc(1, ((size + 4095) & ~(size_t)4095) + 64);
    return NULL;
}

BOOL VirtualFree(void *address, size_t size, DWORD type)
{
    int i;

    (void)size; (void)type;
    for (i = 0; address != NULL && i < 64; i++)
        if (blocks[i] == address) {
            free(address);
            blocks[i] = NULL;
            return TRUE;
        }
    return FALSE;
}

DWORD GetCurrentDirectoryA(DWORD size, char *buffer)
{
    char path[2048];

    if (getcwd(path, sizeof path) == NULL || strlen(path) >= size)
        strcpy(path, ".");
    strcpy(buffer, path);
    return (DWORD)strlen(buffer);
}

/* ------------------------------------------------------------------------ */
/* INI files                                                                 */
/* ------------------------------------------------------------------------ */

static char *ini_text, ini_name[1024];

static char *trim(char *s)
{
    char *e;

    while (*s == ' ' || *s == '\t')
        s++;
    for (e = s + strlen(s); e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r'); )
        *--e = '\0';
    return s;
}

DWORD GetPrivateProfileStringA(LPCSTR section, LPCSTR key, LPCSTR value, char *out, DWORD size, LPCSTR file)
{
    char path[1024], line[1024], *s, *e;
    const char *p;
    FILE *f;
    size_t n;
    int inside = 0;

    port_path(file, path, sizeof path);
    if (strcmp(path, ini_name) != 0) {          /* read once */
        free(ini_text);
        ini_text = calloc(1, 1 << 20);
        if (ini_text != NULL && (f = fopen(path, "rb")) != NULL) {
            n = fread(ini_text, 1, (1 << 20) - 1, f);
            ini_text[n] = '\0';
            fclose(f);
        }
        strcpy(ini_name, path);
    }
    for (p = ini_text; p != NULL && *p; ) {
        n = strcspn(p, "\n");
        snprintf(line, sizeof line, "%.*s", (int)n, p);
        p += n + (p[n] == '\n');
        s = trim(line);
        if (*s == '[') {
            e = strchr(s, ']');
            if (e != NULL)
                *e = '\0';
            inside = strcasecmp(trim(s + 1), section) == 0;
        } else if (inside && *s != ';' && (e = strchr(s, '=')) != NULL) {
            *e++ = '\0';
            if (strcasecmp(trim(s), key) != 0)
                continue;
            e = trim(e);
            n = strlen(e);
            if (n >= 2 && (*e == '"' || *e == '\'') && e[n - 1] == *e) {
                e[n - 1] = '\0';
                e++;
            }
            snprintf(out, size, "%s", e);
            return (DWORD)strlen(out);
        }
    }
    snprintf(out, size, "%s", value);
    return (DWORD)strlen(out);
}

UINT GetPrivateProfileIntA(LPCSTR section, LPCSTR key, int value, LPCSTR file)
{
    char text[64];

    GetPrivateProfileStringA(section, key, "", text, sizeof text, file);
    return text[0] ? (UINT)atoi(text) : (UINT)value;
}

/* Only the window placement is ever written, see GetWindowPlacement() */
BOOL WritePrivateProfileStringA(LPCSTR section, LPCSTR key, LPCSTR value, LPCSTR file)
{
    (void)section; (void)key; (void)value; (void)file;
    return FALSE;
}

/* ------------------------------------------------------------------------ */
/* modules and resources                                                     */
/* ------------------------------------------------------------------------ */

extern const Export port_secret_dll[] __attribute__((weak));
extern const Resource port_resources[] __attribute__((weak));

#define SECRET_DLL ((HMODULE)3)

HMODULE LoadLibraryA(LPCSTR name)
{
    size_t n = strlen(name);

    if (strcasecmp(name, "RICHED20.DLL") == 0)
        return (HMODULE)2;
    if (port_secret_dll != NULL && n >= 10 && strcasecmp(name + n - 10, "secret.dll") == 0)
        return SECRET_DLL;
    return NULL;
}

BOOL    FreeLibrary(HMODULE module)     { return module != NULL; }
HMODULE GetModuleHandleA(LPCSTR name)   { (void)name; return (HMODULE)1; }

FARPROC GetProcAddress(HMODULE module, LPCSTR name)
{
    const Export *e;

    if (module == SECRET_DLL)
        for (e = port_secret_dll; e->name != NULL; e++)
            if (strcmp(e->name, name) == 0)
                return e->proc;
    if (strcmp(name, "SetLayeredWindowAttributes") == 0)
        return (FARPROC)SetLayeredWindowAttributes;
    return NULL;
}

HRSRC FindResourceA(HMODULE module, LPCSTR name, LPCSTR type)
{
    const Resource *r;
    int number = (uintptr_t)name < 0x10000;

    (void)module;
    if (port_resources == NULL)
        return NULL;
    for (r = port_resources; r->type != 0; r++)
        if (r->type == (int)(uintptr_t)type &&
            (number ? r->name == NULL && r->id == (int)(uintptr_t)name : r->name != NULL && strcasecmp(r->name, name) == 0))
            return r;
    return NULL;
}

HGLOBAL LoadResource(HMODULE module, HRSRC resource)
{
    (void)module;
    return resource != NULL ? (HGLOBAL)((const Resource *)resource)->data : NULL;
}

void *LockResource(HGLOBAL data) { return data; }

DWORD SizeofResource(HMODULE module, HRSRC resource)
{
    (void)module;
    return resource != NULL ? ((const Resource *)resource)->size : 0;
}

LPSTR GetCommandLineA(void)
{
    static char line[2048];
    int i;

    line[0] = '\0';
    for (i = 0; i < port_argc && strlen(line) + strlen(port_argv[i]) + 2 < sizeof line; i++) {
        strcat(line, i ? " " : "");
        strcat(line, i ? port_argv[i] : "reader");      /* a '-' in the path would be taken for an option */
    }
    return line;
}

HINSTANCE ShellExecuteA(HWND window, LPCSTR verb, LPCSTR file, LPCSTR arguments, LPCSTR folder, int show)
{
    char path[1024], full[2048];

    (void)window; (void)arguments; (void)folder; (void)show;
    if (*file == '\0')
        return NULL;
    if (strcasecmp(verb, "explore") == 0) {
#ifdef __EMSCRIPTEN__
        MessageBoxA(window, "The browser cannot open the folders of the magazine.", "29A", MB_ICONINFORMATION);
#else
        if (realpath(port_path(file, path, sizeof path), full + 7) != NULL) {
            memcpy(full, "file://", 7);
            plat_open_url(full);
        }
#endif
        return NULL;
    }
    (void)path;
    snprintf(full, sizeof full, "%s%s", strncasecmp(file, "www.", 4) == 0 ? "http://" : "", file);
    if (strncasecmp(full, "http://", 7) == 0 || strncasecmp(full, "https://", 8) == 0 ||
        strncasecmp(full, "ftp://", 6) == 0 || strncasecmp(full, "mailto:", 7) == 0)
        plat_open_url(full);
    return NULL;
}

/* ------------------------------------------------------------------------ */
/* time                                                                      */
/* ------------------------------------------------------------------------ */

DWORD GetTickCount(void)                { return (DWORD)(plat_now() * 1000) + 1; }
DWORD GetCurrentThreadId(void)          { return 1; }
BOOL  MessageBeep(UINT type)            { (void)type; plat_beep(); return TRUE; }

BOOL QueryPerformanceCounter(LARGE_INTEGER *value)
{
    value->QuadPart = (long long)(plat_now() * 1e7);
    return TRUE;
}

BOOL QueryPerformanceFrequency(LARGE_INTEGER *value)
{
    value->QuadPart = 10000000;
    return TRUE;
}
