/*
 * posix_prefix.h - included in front of every source file (-include) on Linux and in the browser.
 *
 * The names of Microsoft's C library that the sources use, and file functions that understand the file names of the
 * magazine: '\' between folders, and capitals that do not matter.
 */
#ifndef POSIX_PREFIX_H
#define POSIX_PREFIX_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#define __int64      long long
#define _stricmp     strcasecmp
#define _strnicmp    strncasecmp
#define _strdup      strdup
#define _snprintf    snprintf
#define _access      port_access
#define fopen        port_fopen
#define remove       port_remove
#define alarm        port_alarm                         /* a name that 29a-2/payloads/ssr.c uses itself */
#define rand         port_rand
#define srand        port_srand
#define _strlwr      port_strlwr
#define __argc       port_argc
#define __argv       port_argv

extern int port_argc;
extern char **port_argv;

/* The real name of a file or folder; the name itself with '/' if there is none. */
char *port_path(const char *name, char *out, size_t size);
FILE *port_fopen(const char *name, const char *mode);   /* "r": text as DOS reads it, up to Ctrl-Z, without CR */
int   port_access(const char *name, int mode);
int   port_remove(const char *name);
int   port_rand(void);                                  /* the sequence of Visual C++, 0-32767 */
void  port_srand(unsigned seed);
char *port_strlwr(char *s);

#ifdef PORT_DOS
void dos_exit(int code) __attribute__((noreturn));      /* posix/dos_sdl.c */
#define exit dos_exit
/* The start-up code has its own main().  WebAssembly checks the types of a call, so main(void) gets another name. */
#define PORT_THIRD(a, b, c, ...) c
#define main(...) PORT_THIRD(__VA_ARGS__, dos_main, dos_main_void, 0)(__VA_ARGS__)
#endif
#endif
