/*
 * system.c - start-up, shutdown and main loop of the engine, 11be0-12186,
 * and the CArray / CError helpers shared by all classes.
 */
#include "exo.h"
#include "thirdpty.h"

CVideo    *g_video;                                 /* 59278 */
CDatabase *g_database;                              /* 5927c */
CEngine   *g_engine;                                /* 59280 */
CMapList  *g_maplist;                               /* 59288 */
C3dsrdr   *g_3ds_reader;                            /* 5928c */

static MIDASmodule           s_module;              /* 59290 */
static MIDASmodulePlayHandle s_playing;             /* 59294 */
static volatile int          s_clock;               /* 59298 */
static int                   s_keyboard_installed;  /* 5929c */
static int                   s_timer_running;       /* 592a0 */

/* 537d4 */
static const char *const s_init_errors[5] = {
    "Can't init CVideo!", "Can't init CDatabase!", "Can't init CEngine!",
    "Can't init CMapList!", "Can't init C3dsrdr!"
};
static const char *const s_tag      = "[Exomotion]";
static const char *const s_err_fmt  = "\n%s%s";
static const char *const s_banner   = "\nEXOMOTION 1.9 (c) 1997-1998 by Khroma / EXOBIT\n\n";
static const char *const s_greeting = "\n Initializing Magtro...\n";
static char              s_music[]  = "introdt2.dat";

#define SCAN_ESC_CHAR 0x0e      /* what the scan code table gives for Esc */
#define RAND_SEED     0x587

/* --- the clock ----------------------------------------------------------- */

/* 1214c - called by MIDAS 70 times a second */
void Timer_Tick(void)
{
    s_clock += TIMER_STEP;
}

/* 12168 (12158 and 12174 are identical copies, never called) */
void Timer_Reset(void)
{
    s_clock = 0;
}

/* 12180 */
int Timer_Now(void)
{
    return s_clock;
}

/* --- errors -------------------------------------------------------------- */

/* 12124 - inlined everywhere below; reports and goes on */
static void Midas_Error(void)
{
    printf("MIDAS error: %s\n", MIDASgetErrorMessage(MIDASgetLastError()));
    MIDASclose();
}

static int Init_Failed(int what)
{
    printf(s_err_fmt, s_tag, s_init_errors[what]);
    return 0;
}

static void Print_Class_Error(const CError *e)
{
    if (e->error != -1)
        printf("\n%s%s", e->name, e->messages[e->error]);
}

/* --- system -------------------------------------------------------------- */

/* 11be0 */
int System_Init(const char *database, int setup_music, int setup_video)
{
    void *p;

    printf(s_banner);
    printf(s_greeting);
    if (!setup_music)
        printf("\n Use '/m' to enter in music setup");
    if (!setup_video)
        printf("\n Use '/v' to enter in video setup\n");

    p = malloc(sizeof(CVideo));
    g_video = p ? CVideo_Construct((CVideo *)p) : NULL;
    if (!g_video)
        return Init_Failed(0);
    p = malloc(sizeof(CDatabase));
    g_database = p ? CDatabase_Construct((CDatabase *)p) : NULL;
    if (!g_database)
        return Init_Failed(1);
    p = malloc(sizeof(CEngine));
    g_engine = p ? CEngine_Construct((CEngine *)p) : NULL;
    if (!g_engine)
        return Init_Failed(2);
    p = malloc(sizeof(CMapList));
    g_maplist = p ? CMapList_Construct((CMapList *)p) : NULL;
    if (!g_maplist)
        return Init_Failed(3);
    p = malloc(sizeof(C3dsrdr));
    g_3ds_reader = p ? C3dsrdr_Construct((C3dsrdr *)p) : NULL;
    if (!g_3ds_reader)
        return Init_Failed(4);

    if (!CDatabase_Open(g_database, database)) {
        Print_Class_Error(&g_database->base);
        return 0;
    }
    if (setup_video) {
        if (!CVideo_Setup(g_video, 16)) {
            Print_Class_Error(&g_video->base);
            return 0;
        }
    } else {
        /* 640x480x16, banked window, double scanned to 640x240 */
        if (!CVideo_Init(g_video, 640, 480, 16, 0, 1)) {
            Print_Class_Error(&g_video->base);
            return 0;
        }
    }

    printf("\n \xfe Time to wake up MIDAS!");     /* cout << in the original */
    MIDASstartup();
    if (setup_music || !MIDASdetectSoundCard()) {
        if (!MIDASconfig()) {
            if (MIDASgetLastError() == 0)
                return 0;                           /* cancelled by the user */
            Midas_Error();
            return 0;
        }
    }
    if (!MIDASinit())
        Midas_Error();
    s_module = MIDASloadModule(s_music);
    if (!s_module)
        Midas_Error();
    if (!MIDASsetTimerCallbacks(70000, 0, Timer_Tick, NULL, NULL))
        Midas_Error();

    Keyboard_Install();
    s_clock = 0;
    s_keyboard_installed = 1;
    srand(RAND_SEED);
    s_timer_running = 1;
    return 1;
}

/* 11f60 */
int System_Shutdown(void)
{
    CVideo_FrameCount(g_video);                     /* result not used */
    if (g_video) {
        CVideo_Destruct(g_video);
        free(g_video);
    }
    if (g_database) {
        CDatabase_Destruct(g_database);
        free(g_database);
    }
    free(g_engine);
    if (g_maplist) {
        CMapList_Destruct(g_maplist);
        free(g_maplist);
    }
    free(g_3ds_reader);

    if (!MIDASstopModule(s_playing))
        Midas_Error();
    if (!MIDASfreeModule(s_module))
        Midas_Error();
    if (!MIDASclose())
        Midas_Error();
    if (s_keyboard_installed) {
        Keyboard_Remove();
        s_keyboard_installed = 0;
    }
    if (s_timer_running) {
        s_timer_running = 0;
        s_clock = 0;
    }
    return 1;
}

/* 1208c - 1: the script ended, 0: Esc */
int System_Run(void)
{
    g_key_ready = 0;
    CVideo_SetMode(g_video);
    CEngine_Start(g_engine);
    s_playing = MIDASplayModule(s_module, 1);
    if (!s_playing)
        Midas_Error();
    for (;;) {
        if (!CEngine_Frame(g_engine))
            return 1;
        if (g_key_ready && (Keyboard_GetKey() & 0xff) == SCAN_ESC_CHAR)
            return 0;
    }
}

/* --- CArray<T> -----------------------------------------------------------
 * The compiler made one copy per element type: 11120-11250 materials,
 * 112a0-113c0 lights, 11410-11560 objects, 115b0-11710 cameras and
 * 11770-118xx maps.  They only differ in the element. */

static char *Array_New(const CArrayType *type, int n)
{
    char *p = (char *)malloc(n * type->size);
    int i;

    if (p && type->construct)
        for (i = 0; i < n; i++)
            type->construct(p + i * type->size);
    return p;
}

static void Array_Delete(const CArrayType *type, char *data, int n)
{
    int i;

    if (!data)
        return;
    if (type->destroy)
        for (i = n - 1; i >= 0; i--)
            type->destroy(data + i * type->size);
    free(data);
}

/* 11250, 113c0, 11560, 11710 */
void CArray_Construct(CArray *self, const CArrayType *type, int capacity)
{
    self->count = 0;
    self->capacity = capacity;
    self->grow = capacity / 2;
    self->initial_grow = self->grow;
    self->grow_count = 0;
    self->data = Array_New(type, self->capacity);
}

/* 11230, 113a0, 11540, 116f0 */
void CArray_Destruct(CArray *self, const CArrayType *type)
{
    Array_Delete(type, self->data, self->capacity);
}

/* 11120, 112a0, 11410, 115b0, 11770 */
void CArray_Clear(CArray *self, const CArrayType *type)
{
    Array_Delete(type, self->data, self->capacity);
    self->capacity = self->initial_grow * 2;
    self->grow = self->initial_grow;
    self->count = 0;
    self->grow_count = 0;
    self->data = Array_New(type, self->capacity);
}

/* 11170, 112f0, 11470, 11610, 117d0 - returns the index of the new element;
 * item may be NULL to fill it in place.
 * Growing copies the elements bitwise and then runs the destructors on the
 * old block: for types with a destructor (maps, objects) the copies would be
 * left with freed pointers.  The intro never grows those two arrays. */
int CArray_Add(CArray *self, const CArrayType *type, const void *item)
{
    if (self->capacity == self->count) {
        char *bigger = Array_New(type, self->capacity + self->grow);

        memcpy(bigger, self->data, self->capacity * type->size);
        Array_Delete(type, self->data, self->capacity);
        self->data = bigger;
        self->capacity += self->grow;
        if (++self->grow_count == 2) {
            self->grow_count = 0;
            self->grow *= 2;
        }
    }
    if (item)
        memcpy(self->data + self->count * type->size, item, type->size);
    return self->count++;
}

/* --- CError -------------------------------------------------------------- */

/* inlined in every constructor: sprintf 20a7c */
void CError_Construct(CError *self, const char *cls, const char *const *msg)
{
    sprintf(self->name, "[%s] ", cls);
    self->error = -1;
    self->messages = msg;
}

const char *CError_Text(const CError *self)
{
    return self->error == -1 ? "" : self->messages[self->error];
}

/* --- small helpers ------------------------------------------------------- */

/* 20aac strlwr + 11b30 strcmp; the original lower-cases both in place */
int Name_Equal(const char *a, const char *b)
{
    int ca, cb;

    do {
        ca = *a++;
        cb = *b++;
        if (ca >= 'A' && ca <= 'Z')
            ca += 'a' - 'A';
        if (cb >= 'A' && cb <= 'Z')
            cb += 'a' - 'A';
        if (ca != cb)
            return 0;
    } while (ca);
    return 1;
}

/* 20d80 */
int Fixed_Mul(int a, int b)
{
    return (int)(((__int64)a * b) >> 16);
}

/* 20d87 */
int Fixed_Div(int a, int b)
{
    return (int)(((__int64)a << 16) / b);
}
