/*
 * intro_midas.h - the part of the MIDAS Sound System v0.5.0 API (1996) used by
 * the 29A#1 intro.  The library is linked statically into 29ADATA1.DAT; it is
 * third-party code and is not reconstructed.  All calls are cdecl.
 * UNCERTAIN: names follow the MIDAS sources, matched by "$Id:" strings and by
 * what the functions do, not by symbols.
 */
#ifndef INTRO_MIDAS_H
#define INTRO_MIDAS_H

typedef struct gmpModule gmpModule;     /* a loaded module */

#define MIDAS_SD_NONE     0             /* values of midasSDNumber that      */
#define MIDAS_SD_NO_SETUP 4             /* skip the configuration screen     */

extern int midasSDNumber;               /* 00044528: detected card, -1: none */

void midasSetDefaults(void);            /* 00023554 */
void midasDetectSoundCard(void);        /* 00023244 */
int  midasConfig(void);                 /* 000243bc: 0 if the user cancelled */
void midasInit(void);                   /* 000232b0 */
void midasClose(void);                  /* 0002341c */
void midasPlayModule(gmpModule *module, int effect_channels);   /* 0002369c */
void midasStopModule(gmpModule *module);                        /* 000237b4 */
int  gmpLoadXM(const char *file_name, int add_to_sd, void *sample_process,
               gmpModule **module);     /* 00024aa8 */
int  gmpFreeModule(gmpModule *module);  /* 00026080 */
#endif
