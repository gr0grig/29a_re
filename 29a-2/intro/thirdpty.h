/*
 * thirdpty.h - the parts of the statically linked third-party libraries that
 * the authors' code calls.  None of this code is reconstructed; the address
 * ranges are in README.md.
 */
#ifndef THIRDPTY_H
#define THIRDPTY_H

/* --- MIDAS Digital Audio System (Housemarque), cdecl ---------------------- */
typedef void *MIDASmodule;
typedef unsigned MIDASmodulePlayHandle;
typedef void (*MIDAStimerCallback)(void);

int         MIDASgetLastError(void);                            /* 1d9e0 */
const char *MIDASgetErrorMessage(int error);                    /* 1d9e8 */
int         MIDASstartup(void);                                 /* 1da1c */
int         MIDASdetectSoundCard(void);                         /* 1dafc */
int         MIDASinit(void);                                    /* 1db18 */
int         MIDASclose(void);                                   /* 1dcf8 */
int         MIDASsetTimerCallbacks(unsigned rate_mhz, int display_sync,
                MIDAStimerCallback pre_vr, MIDAStimerCallback imm_vr,
                MIDAStimerCallback in_vr);                      /* 1dea0 */
MIDASmodule MIDASloadModule(char *filename);                    /* 1e1b0 */
MIDASmodulePlayHandle MIDASplayModule(MIDASmodule m, int loop); /* 1e4bc */
int         MIDASstopModule(MIDASmodulePlayHandle h);           /* 1e4dc */
int         MIDASfreeModule(MIDASmodule m);                     /* 1e62c */
int         MIDASconfig(void);                                  /* 1fd8c */

/* --- Independent JPEG Group's libjpeg 6 (only what jpegmem.c uses) -------- */
/* The structures are the ones of jpeglib.h; just the fields read here are
 * named, at the offsets seen in the program. */
struct jpeg_error_mgr {
    void (*error_exit)(void *cinfo);
    void (*emit_message)(void *cinfo, int level);
    void (*output_message)(void *cinfo);
    void (*format_message)(void *cinfo, char *buffer);
    void (*reset_error_mgr)(void *cinfo);
    int   msg_code;                         /* +14 */
    u8    reserved1[0x6c - 0x18];
    long  num_warnings;                     /* +6c */
    u8    reserved2[0x84 - 0x70];
};
struct jpeg_memory_mgr {
    void *(*alloc_small)(void *cinfo, int pool, unsigned size);
    void *(*alloc_large)(void *cinfo, int pool, unsigned size);
    u8 **(*alloc_sarray)(void *cinfo, int pool, unsigned width, unsigned rows);
};
struct jpeg_source_mgr {
    const u8 *next_input_byte;
    unsigned  bytes_in_buffer;
    void (*init_source)(struct jpeg_decompress_struct *cinfo);
    int  (*fill_input_buffer)(struct jpeg_decompress_struct *cinfo);
    void (*skip_input_data)(struct jpeg_decompress_struct *cinfo, long count);
    int  (*resync_to_restart)(struct jpeg_decompress_struct *cinfo, int desired);
    void (*term_source)(struct jpeg_decompress_struct *cinfo);
};
struct jpeg_decompress_struct {
    struct jpeg_error_mgr  *err;
    struct jpeg_memory_mgr *mem;            /* +04 */
    u8       reserved0[0x14 - 8];
    struct jpeg_source_mgr *src;            /* +14 */
    u8       reserved1[0x60 - 0x18];
    unsigned output_width;                  /* +60 */
    unsigned output_height;                 /* +64 */
    int      out_color_components;          /* +68 */
    int      output_components;             /* +6c */
    int      rec_outbuf_height;             /* +70 */
    int      actual_number_of_colors;       /* +74 */
    u8     **colormap;                      /* +78 */
    unsigned output_scanline;               /* +7c */
    u8       reserved2[0x1b8 - 0x80];
};
#define JPOOL_PERMANENT  0
#define JPOOL_IMAGE      1
#define JERR_INPUT_EMPTY 0x27               /* message numbers of version 6 */
#define JWRN_JPEG_EOF    0x72
struct jpeg_error_mgr *jpeg_std_error(struct jpeg_error_mgr *err);              /* 33491 */
void jpeg_create_decompress(struct jpeg_decompress_struct *cinfo);              /* 334f9 */
void jpeg_destroy_decompress(struct jpeg_decompress_struct *cinfo);             /* 33581 */
int  jpeg_read_header(struct jpeg_decompress_struct *cinfo, int require_image); /* 337a5 */
int  jpeg_finish_decompress(struct jpeg_decompress_struct *cinfo);              /* 33952 */
int  jpeg_resync_to_restart(struct jpeg_decompress_struct *cinfo, int desired); /* 3f5a8 */
int  jpeg_start_decompress(struct jpeg_decompress_struct *cinfo);               /* 33b77 */
unsigned jpeg_read_scanlines(struct jpeg_decompress_struct *cinfo, u8 **rows,
                             unsigned max_lines);                               /* 33d19 */

/* --- DPMI helpers.  UNCERTAIN: part of MIDAS or of the PMODE/W library ---- */
typedef struct DpmiRealRegs {               /* INT 31h AX=0300h structure */
    u32 edi, esi, ebp, reserved, ebx, edx, ecx, eax;
    u16 flags, es, ds, fs, gs, ip, cs, sp, ss;
    u16 pad;
} DpmiRealRegs;                             /* 0x34 bytes */

typedef struct DpmiDosBlock {
    u16 selector;
    u16 segment;
} DpmiDosBlock;

int   Dpmi_AllocDos(DpmiDosBlock *block, int bytes);                    /* 24c6c */
int   Dpmi_FreeDos(DpmiDosBlock *block);                                /* 24cbc */
void  Dpmi_RealInt(int number, DpmiRealRegs *regs);                     /* 24cf4 */
void *Dpmi_RealToLinear(u32 seg_off);                                   /* 24d3c */
void *Dpmi_MapPhysical(u32 address, u32 size);                          /* 24d5c */
void  Dpmi_Unmap(void *linear);                                         /* 24dc4 */
/* INT 21h/31h or an inline far copy: reads a block through its selector */
void  Dpmi_CopyFromSelector(void *dst, u16 selector, int bytes);

#endif
