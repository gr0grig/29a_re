/* memtrack.c - allocation tracker (global object at 00418e14). */
#include <stdlib.h>
#include <string.h>
#include "intro.h"

#define MAX_BLOCKS 1024

typedef struct MemBlock {       /* sizeof == 0x40 */
    void  *ptr;
    size_t size;
    int    line;
    char   file[52];
} MemBlock;

static MemBlock *g_blocks;

/* 00403acf, 00403af1: constructor and destructor of the global object.  The C++ start-up code
 * (004028d0-004028f9) calls them; here the table is made on first use. */
static void free_table(void)
{
    free(g_blocks);
}

static void make_table(void)
{
    g_blocks = (MemBlock *)malloc(MAX_BLOCKS * sizeof *g_blocks);
    memset(g_blocks, 0, MAX_BLOCKS * sizeof *g_blocks);
    atexit(free_table);
}

/* 00403b2c */
void *Mem_Alloc(size_t size, const char *file, int line)
{
    void *p = malloc(size);
    int i;

    if (g_blocks == NULL)
        make_table();
    if (p == NULL)
        return NULL;
    for (i = 0; i < MAX_BLOCKS; i++) {
        if (g_blocks[i].ptr == NULL) {
            g_blocks[i].ptr  = p;
            g_blocks[i].size = size;
            g_blocks[i].line = line;
            strcpy(g_blocks[i].file, file);
            break;
        }
    }
    return p;
}

/* 00403afa */
void Mem_Free(void *p)
{
    int i;

    free(p);
    for (i = 0; i < MAX_BLOCKS; i++) {
        if (g_blocks[i].ptr == p) {
            g_blocks[i].ptr = NULL;
            return;
        }
    }
}

/* 00415981: empty in the release build; called at the very end of WinMain */
void Mem_Report(void)
{
}
