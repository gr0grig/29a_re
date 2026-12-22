/*
 * jpegmem.c - the authors' wrapper over the IJG library, 20bb0-20d69: decodes
 * a JPEG held in memory.
 */
#include <setjmp.h>
#include "exo.h"
#include "thirdpty.h"

#pragma warning(disable: 4611)      /* setjmp and C++ objects: there are none */

struct JpegErrors {
    struct jpeg_error_mgr base;
    jmp_buf               env;      /* 0x84 bytes after the start */
};

/* --- data source ---------------------------------------------------------
 * jdatasrc.c of the library, changed by the authors to read from memory
 * instead of a FILE.  It still copies through the 4 KB input buffer. */
#define INPUT_BUF_SIZE 4096

typedef struct MemorySource {
    struct jpeg_source_mgr pub;
    void     *infile;                       /* +1c, left over, not used */
    u8       *buffer;                       /* +20 */
    int       start_of_file;                /* +24 */
    const u8 *data;                         /* +28 */
    int       left;                         /* +2c */
} MemorySource;

/* 33a01 */
static void init_source(struct jpeg_decompress_struct *cinfo)
{
    ((MemorySource *)cinfo->src)->start_of_file = 1;
}

/* 33a16 - a truncated picture is ended with a fake EOI marker */
static int fill_input_buffer(struct jpeg_decompress_struct *cinfo)
{
    MemorySource *src = (MemorySource *)cinfo->src;
    unsigned n;

    if (src->left > INPUT_BUF_SIZE) {
        n = INPUT_BUF_SIZE;
        src->left -= INPUT_BUF_SIZE;
    } else {
        n = src->left;
        src->left = 0;
    }
    memcpy(src->buffer, src->data, n);
    src->data += n;
    if (n == 0) {
        if (src->start_of_file) {
            cinfo->err->msg_code = JERR_INPUT_EMPTY;
            cinfo->err->error_exit(cinfo);
        }
        cinfo->err->msg_code = JWRN_JPEG_EOF;
        cinfo->err->emit_message(cinfo, -1);
        src->buffer[0] = 0xff;
        src->buffer[1] = 0xd9;
        n = 2;
    }
    src->pub.next_input_byte = src->buffer;
    src->pub.bytes_in_buffer = n;
    src->start_of_file = 0;
    return 1;
}

/* 33ab6 */
static void skip_input_data(struct jpeg_decompress_struct *cinfo, long count)
{
    struct jpeg_source_mgr *src = cinfo->src;

    if (count > 0) {
        while (count > (long)src->bytes_in_buffer) {
            count -= (long)src->bytes_in_buffer;
            fill_input_buffer(cinfo);
        }
        src->next_input_byte += count;
        src->bytes_in_buffer -= count;
    }
}

/* 33ae9 */
static void term_source(struct jpeg_decompress_struct *cinfo)
{
    (void)cinfo;
}

/* 33af4 */
static void jpeg_mem_src(struct jpeg_decompress_struct *cinfo, const void *data, int size)
{
    MemorySource *src;

    if (cinfo->src == NULL) {
        cinfo->src = (struct jpeg_source_mgr *)
            cinfo->mem->alloc_small(cinfo, JPOOL_PERMANENT, sizeof(MemorySource));
        src = (MemorySource *)cinfo->src;
        src->buffer = (u8 *)
            cinfo->mem->alloc_small(cinfo, JPOOL_PERMANENT, INPUT_BUF_SIZE);
    }
    src = (MemorySource *)cinfo->src;
    src->pub.init_source = init_source;
    src->pub.fill_input_buffer = fill_input_buffer;
    src->pub.skip_input_data = skip_input_data;
    src->pub.resync_to_restart = jpeg_resync_to_restart;
    src->pub.term_source = term_source;
    src->data = (const u8 *)data;
    src->left = size;
    src->pub.bytes_in_buffer = 0;
    src->pub.next_input_byte = NULL;
}

/* 20bb0 - prints the message like the library handler, but does not exit */
static void Jpeg_ErrorExit(void *cinfo)
{
    struct jpeg_decompress_struct *d = (struct jpeg_decompress_struct *)cinfo;

    d->err->output_message(cinfo);
    longjmp(((struct JpegErrors *)d->err)->env, 1);
}

/* 20bcc - 24 bit pixels come out as blue, green, red; NULL on errors and also
 * when the library gave any warning.  In that case the pixels are leaked.
 * The original also calls fclose() on a FILE pointer of its frame, a left-over
 * of the version that read from disk; UNCERTAIN: what that slot holds. */
u8 *Jpeg_Decode(const void *src, int size, int *width, int *height, int *gray)
{
    struct jpeg_decompress_struct cinfo;
    struct JpegErrors errors;
    u8 **row, *pixels, *out;
    const u8 *in;
    int stride, x;

    cinfo.err = jpeg_std_error(&errors.base);
    errors.base.error_exit = Jpeg_ErrorExit;
    if (setjmp(errors.env)) {
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }
    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, src, size);
    jpeg_read_header(&cinfo, 1);
    jpeg_start_decompress(&cinfo);

    *gray = cinfo.output_components == 1;
    stride = cinfo.output_width * cinfo.output_components;
    row = cinfo.mem->alloc_sarray(&cinfo, JPOOL_IMAGE, stride, 1);
    pixels = (u8 *)malloc(cinfo.output_height * stride);
    *width = cinfo.output_width;
    *height = cinfo.output_height;
    if (!pixels)
        return NULL;

    out = pixels;
    while (cinfo.output_scanline < cinfo.output_height) {
        jpeg_read_scanlines(&cinfo, row, 1);
        in = row[0];
        if (*gray) {
            memcpy(out, in, stride);
            out += stride;
        } else {
            for (x = 0; x < stride / 3; x++, in += 3, out += 3) {
                out[2] = in[0];
                out[1] = in[1];
                out[0] = in[2];
            }
        }
    }
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    if (errors.base.num_warnings != 0)
        return NULL;
    return pixels;
}
