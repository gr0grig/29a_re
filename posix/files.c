/* files.c - see posix_prefix.h and win32/port_files.h.  Compiled for each issue with PORT_ISSUE = "29a-1" ... */
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
#include "../win32/port_files.h"
#include "plat.h"
#include "posix_main.h"
#undef fopen
#undef remove

int port_argc;
char **port_argv;

const char *port_issue(void) { return PORT_ISSUE; }

static int exists(const char *path)
{
    struct stat st;

    return stat(path, &st) == 0;
}

char *port_path(const char *name, char *out, size_t size)
{
    char part[256];
    const char *p = name;
    size_t n = 0, start, k;
    DIR *dir;
    struct dirent *entry;

    if (isalpha((unsigned char)p[0]) && p[1] == ':')
        p += 2;
    out[0] = '\0';
    while (*p) {
        if (*p == '/' || *p == '\\') {
            while (*p == '/' || *p == '\\')
                p++;
            if (n + 1 < size)
                out[n++] = '/';
            out[n] = '\0';
            continue;
        }
        for (k = 0; *p && *p != '/' && *p != '\\'; p++)
            if (k < sizeof part - 1)
                part[k++] = *p;
        part[k] = '\0';
        start = n;
        if (n + k + 1 > size)
            return out;
        strcpy(out + n, part);
        n += k;
        if (exists(out))
            continue;
        out[start] = '\0';
        dir = opendir(start ? out : ".");
        while (dir != NULL && (entry = readdir(dir)) != NULL)
            if (strcasecmp(entry->d_name, part) == 0) {
                strcpy(part, entry->d_name);
                break;
            }
        if (dir != NULL)
            closedir(dir);
        strcpy(out + start, part);
    }
    return out;
}

/* Reads a text file the way the C libraries of DOS do. */
static FILE *open_text(const char *path)
{
    FILE *in = fopen(path, "rb"), *out;
    int c;

    if (in == NULL)
        return NULL;
    out = tmpfile();
    if (out == NULL)
        return in;
    while ((c = getc(in)) != EOF && c != 0x1A)
        if (c != '\r')
            putc(c, out);
    fclose(in);
    rewind(out);
    return out;
}

FILE *port_fopen(const char *name, const char *mode)
{
    char path[1024];

    port_path(name, path, sizeof path);
    if (strcmp(mode, "r") == 0 || strcmp(mode, "rt") == 0)
        return open_text(path);
    return fopen(path, mode);
}

int port_access(const char *name, int mode)
{
    char path[1024];

    return access(port_path(name, path, sizeof path), mode);
}

int port_remove(const char *name)
{
    char path[1024];

    return remove(port_path(name, path, sizeof path));
}

static unsigned seed = 1;

int  port_rand(void)            { seed = seed * 214013u + 2531011u; return (int)(seed >> 16 & 0x7FFF); }
void port_srand(unsigned s)     { seed = s; }

char *port_strlwr(char *s)
{
    char *p;

    for (p = s; *p; p++)
        if (*p >= 'A' && *p <= 'Z')
            *p += 'a' - 'A';
    return s;
}

/* ---- win32/port_files.h ---- */

const char *port_program_folder(void) { return plat_program_folder(); }

void port_enter_issue_folder(void)
{
    char marker[1024], path[1024];

#ifdef __EMSCRIPTEN__
    if (chdir("/" PORT_ISSUE) != 0)
        fprintf(stderr, "no data\n");
    (void)marker; (void)path;
#else
    if (port_access(PORT_MARKER, 0) == 0)       /* the current folder is an issue */
        return;
    snprintf(marker, sizeof marker, "%s" PORT_MARKER, plat_program_folder());
    if (port_access(marker, 0) == 0)
        snprintf(path, sizeof path, "%s", plat_program_folder());
    else                                        /* src/build/linux/29a-1/ -> 29a-1/ beside src/ */
        snprintf(path, sizeof path, "%s../../../../" PORT_ISSUE, plat_program_folder());
    if (chdir(path) != 0)
        fprintf(stderr, "The files of the magazine are not in %s\n", path);
#endif
}

int port_run_program(const char *exe_name, const char *arguments)
{
    char name[256];

    snprintf(name, sizeof name, "%s", exe_name);
    if (strrchr(name, '.') != NULL)
        *strrchr(name, '.') = '\0';
    return plat_run(name, arguments);
}
