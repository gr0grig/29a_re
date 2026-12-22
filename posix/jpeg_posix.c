/* jpeg_posix.c - 29a-2/intro/jpegmem.c without the Windows Imaging Component: stb_image */
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "vendor/stb_image.h"
#include "../29a-2/intro/exo.h"

u8 *Jpeg_Decode(const void *src, int size, int *width, int *height, int *gray)
{
    int channels = 0, i, n;
    u8 *p, t;

    if (!stbi_info_from_memory(src, size, width, height, &channels))
        return NULL;
    *gray = channels == 1;
    p = stbi_load_from_memory(src, size, width, height, &channels, *gray ? 1 : 3);
    if (p != NULL && !*gray)
        for (i = 0, n = *width * *height; i < n; i++) {         /* blue first */
            t = p[i * 3];
            p[i * 3] = p[i * 3 + 2];
            p[i * 3 + 2] = t;
        }
    return p;
}
