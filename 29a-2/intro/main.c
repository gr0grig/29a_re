/*
 * main.c - the 29A #2 intro: loads the pictures and the 3D model, wires up
 * the effects and their sequences, and runs them.
 *
 * Three layers of windows are built in private buffers and mixed at the end:
 *
 *   CEngine3D (v2.3ds)  -> 256x256 window = map "Viriiz"
 *   "Viriiz" rotozoomed -> full window    = map "RotoVir"
 *     + the names of the members, faded in and out over that same map
 *   "RotoVir" + noise   -> full window    = map "NoiseVir"
 *   "NoiseVir" crossed with "RotoVir" / the logo -> screen
 *
 * Usage: INTRO [/m] [/v]     /m: MIDAS sound setup, /v: video mode setup
 */
#include "engine3d.h"

#define SECONDS(n) ((n) * 1193181)      /* clock units */

#define END_NAMES  SECONDS(30)
#define END_COLOUR SECONDS(35)
#define END_BACK   SECONDS(52)
#define END_ALL    SECONDS(57)

#define NAMES 11

/* The layout is given for a 640x480 screen and scaled to the real one. */
static const char s_logo_file[]  = "logo29a.jpg";       /* 5316c */
static const char s_tile_file[]  = "tile2.jpg";
static const char s_names_file[] = "names.jpg";
static const char s_model_file[] = "v2.3ds";

static const float s_zero = 0.0f, s_one = 1.0f, s_quarter = 0.25f;  /* 5317c */

/* Rectangle of every name inside names.jpg.  53188, 531b8, 531e4, 53210 */
static const float s_src_x[NAMES] = { 271, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
static const float s_src_y[NAMES] = { 345, 8, 70, 139, 266, 345, 405, 473, 534, 602, 661 };
static const float s_width[NAMES] = { 160, 463, 276, 189, 365, 197, 207, 187, 128, 197, 355 };
static const float s_height[NAMES + 1] = { 110, 58, 59, 59, 59, 50, 60, 60, 55, 59, 49, 57 };

/* 53240 - names of the maps.  Only the first eleven are used, as plain labels:
 * they do not match the pictures any more. */
static const char *const s_map_names[20] = {
    "SandmanO", "DarkmanO", "GriyoO", "JackyO", "RajaatO", "ReptileO", "SuperO",
    "TcpO", "VecnaO", "WinterO", "SandmanD", "DarkmanD", "GriyoD", "JackyD",
    "RajaatD", "ReptileD", "SuperD", "TcpD", "VecnaD", "WinterD"
};

/* 53290 - second at which each of them starts to appear */
static const float s_name_time[NAMES] = {
    12.0f, 15.0f, 15.95f, 16.9f, 17.85f, 18.8f, 19.75f, 20.7f, 21.65f, 22.6f, 23.55f
};

/* 532bc - brightness of a name; keys 0 and 2 are patched for each one */
static SeqKey s_name_track[] = {
    { 1000.0f, &s_zero }, { 0.5f, &s_zero }, { 0.25f, &s_one },
    { 0.5f, &s_one }, { 0.5f, &s_zero }, { -1.0f, NULL }
};

/* 53334 - spin of the rotozoom, radians per second */
static const float s_spin[8] = {
    0.01f, 0.02f, 0.03f, -0.05f, -0.01f, 0.09f, -0.2f, 0.1f
};
static const SeqKey s_spin_track[] = {
    { 5, &s_spin[0] }, { 5, &s_spin[1] }, { 5, &s_spin[2] }, { 5, &s_spin[3] },
    { 5, &s_spin[4] }, { 5, &s_spin[5] }, { 5, &s_spin[6] }, { 5, &s_spin[7] },
    { 5, &s_spin[6] }, { 5, &s_spin[7] }, { -1, NULL }
};

/* 5338c - and its zoom */
static const float s_zoom[10] = {
    0.001f, 0.01f, 0.1f, 0.2f, 0.7f, 0.75f, 0.8f, 3.0f, 2.0f, 1.0f
};
static const SeqKey s_zoom_track[] = {
    { 5, &s_zoom[0] }, { 5, &s_zoom[1] }, { 5, &s_zoom[2] }, { 5, &s_zoom[3] },
    { 5, &s_zoom[4] }, { 5, &s_zoom[5] }, { 5, &s_zoom[6] }, { 5, &s_zoom[7] },
    { 5, &s_zoom[8] }, { 5, &s_zoom[9] }, { 5, &s_zoom[8] }, { -1, NULL }
};

/* 533f4 - fade of the whole screen to black: from black at the start, a beat
 * every 0.95 seconds with the music, and to black at the end */
#define BEAT { 0.45f, &s_zero }, { 0.15f, &s_zero }, { 0.35f, &s_quarter }
static const SeqKey s_screen_track[] = {
    { 5, &s_one }, { 10, &s_zero },
    BEAT, BEAT, BEAT, BEAT, BEAT, BEAT, BEAT, BEAT,
    BEAT, BEAT, BEAT, BEAT, BEAT, BEAT, BEAT, BEAT,
    { 0.45f, &s_zero }, { 22.5f, &s_zero }, { 2, &s_zero }, { 5, &s_one },
    { -1, NULL }
};

/* 535ac - mix of the noisy picture (0) and the clean one or the logo (1) */
static const SeqKey s_cross_track[] = {
    { 30, &s_zero }, { 3, &s_zero }, { 3, &s_one }, { 3, &s_zero }, { 3, &s_zero },
    { 3, &s_zero }, { 3, &s_one }, { 12, &s_one }, { -1, NULL }
};

/* blue, green, red */
static const u8 s_noise_colour[7][3] = {
    { 0x80, 0x0d, 0xad }, { 0x79, 0x52, 0x43 }, { 0x3b, 0x5e, 0x96 },
    { 0x26, 0x31, 0xab }, { 0xa1, 0x4d, 0x48 }, { 0x62, 0x62, 0x76 },
    { 0x55, 0x0d, 0x9b }
};
static const SeqKey s_colour_track[] = {                                /* 536cc */
    { 3, s_noise_colour[0] }, { 3, s_noise_colour[1] }, { 3, s_noise_colour[2] },
    { 3, s_noise_colour[3] }, { 3, s_noise_colour[4] }, { 3, s_noise_colour[5] },
    { 3, s_noise_colour[6] }, { -1, NULL }
};

static const float s_level[10] = {                                      /* 536a4 */
    1.0f, 0.6f, 0.0f, 0.2f, 0.1f, 0.2f, 0.3f, 0.5f, 0.001f, 0.0f
};
static const SeqKey s_level_track[] = {                                 /* 5370c */
    { 5, &s_level[0] }, { 5, &s_level[1] }, { 5, &s_level[2] }, { 5, &s_level[3] },
    { 5, &s_level[4] }, { 5, &s_level[5] }, { 5, &s_level[6] }, { 5, &s_level[7] },
    { 5, &s_level[8] }, { 5, &s_level[9] }, { 5, &s_level[9] }, { -1, NULL }
};

/* 590f4-5910c */
static int   s_screen_w, s_screen_h, s_x_max, s_y_max;
static float s_w, s_h;                  /* s_x_max and s_y_max */

/* double, because the original keeps the products in the FPU registers */
static int X(float x) { return (int)((double)x * (1.0f / 640) * s_w); }
static int Y(float y) { return (int)((double)y * (1.0f / 480) * s_h); }

static CWindow *NewWindow(int x0, int y0, int x1, int y1, int mode, CMap *map)
{
    CWindow *p = (CWindow *)malloc(sizeof(CWindow));
    POINT a, b;

    a.x = x0;
    a.y = y0;
    b.x = x1;
    b.y = y1;
    return p ? CWindow_Construct(p, &a, &b, 16, mode, map) : NULL;
}

static CSequencer *NewSequencer(int end)
{
    CSequencer *p = (CSequencer *)malloc(sizeof(CSequencer));

    return p ? CSequencer_Construct(p, NULL, 0, end) : NULL;
}

static void Sequence(CSequencer *seq, int loop, const SeqKey *track, void *effect,
                     int param)
{
    SeqDef def;

    def.loop = loop;
    def.track = track;
    def.effect = effect;
    def.param = param;
    EFFECT_COMMAND(seq, CMD_SEQ_DEFINE, &def, 0);
}

static void Progress(const char *text)
{
    printf("%s", text);                 /* cout << text */
}

static int HasOption(int argc, char **argv, const char *a, const char *b)
{
    int i, found = 0;

    for (i = 1; i < argc; i++)
        if (!strcmp(argv[i], a) || !strcmp(argv[i], b))
            found = 1;
    return found;
}

/* 10054 */
int main(int argc, char **argv)
{
    static CSequencer *name_seq[NAMES];         /* 5914c */
    static POINT       p0[NAMES], p1[NAMES];    /* 59190, 591e8 */
    CMap *tile, *logo, *names, *viriiz, *mask, *roto_map, *noise_map, *map;
    CWindow *win3d, *win_roto, *win_noise, *win_screen, *win;
    CEngine3D *engine;
    CRotozoom *roto;
    CNoise *noise;
    CFade *fade, *screen;
    CSequencer *seq_spin, *seq_zoom, *seq_x, *seq_y, *seq_colour, *seq_level;
    CSequencer *seq_dark, *seq_cross, *seq_map;
    float speed_x[5], speed_y[5];
    SeqKey x_track[6], y_track[6], map_track[3];
    float aspect, spin;
    u16 white = 0xffff;
    POINT pos;
    void *p;
    int i, music, video;

    music = HasOption(argc, argv, "/m", "-m");
    video = HasOption(argc, argv, "/v", "-v");
    if (!System_Init("INTRODT1.DAT", music, video))
        return 0;

    s_screen_w = g_video->mode->width;
    s_screen_h = g_video->mode->height;
    s_x_max = s_screen_w - 1;
    s_y_max = s_screen_h - 1;
    s_w = (float)s_x_max;
    s_h = (float)s_y_max;

    Progress("\n \xfe Loading maps & 3D stuff");
    tile = CMapList_Load(g_maplist, s_tile_file, 256, 256, MAP_565);
    Progress(".");
    logo = CMapList_Load(g_maplist, s_logo_file, s_screen_w, s_screen_h, MAP_565);
    Progress(".");
    names = (CMap *)malloc(sizeof(CMap));
    if (names)
        CMap_Construct(names);
    /* 466 x 718 for 640x480: the scale of the rectangles above */
    CMap_LoadJpeg(names, s_names_file, (int)(s_w * 0.728125f),
                  (int)(s_h * 1.4958333f), MAP_565);
    Progress(".");

    /* --- the 3D model ------------------------------------------------------ */
    win3d = NewWindow(0, 0, 255, 255, WIN_PRIVATE, NULL);
    p = malloc(sizeof(CEngine3D));
    engine = p ? CEngine3D_Construct((CEngine3D *)p, win3d, 0, END_BACK) : NULL;
    if (!EFFECT_COMMAND(engine, CMD_3D_SCENE, s_model_file, 0)) {
        System_Shutdown();
        if (engine->err.error != -1)
            printf("\n%s%s", engine->err.name, engine->err.messages[engine->err.error]);
        exit(0);
    }
    Progress(".");
    aspect = 1.0f;
    EFFECT_COMMAND(engine, CMD_3D_ASPECT, &aspect, 0);
    EFFECT_COMMAND(engine, CMD_3D_BACKGROUND, 1, tile);
    CEngine_Add(g_engine, &engine->base);

    /* --- rotozoom of the above --------------------------------------------- */
    seq_spin = NewSequencer(END_BACK);          /* 5910c */
    seq_zoom = NewSequencer(END_BACK);          /* 59110 */
    seq_x = NewSequencer(END_BACK);             /* 59134 */
    seq_y = NewSequencer(END_BACK);             /* 59138 */
    win_roto = NewWindow(0, 0, s_x_max, s_y_max, WIN_PRIVATE, NULL);
    p = malloc(sizeof(CRotozoom));
    roto = p ? CRotozoom_Construct((CRotozoom *)p, win_roto, 0, END_BACK, 1) : NULL;
    viriiz = CMapList_FromWindow(g_maplist, "Viriiz", win3d);
    mask = CMapList_Create(g_maplist, "VirNoMask", s_screen_w, s_screen_h, MAP_565, NULL);
    CMap_Fill(mask, &white);

    speed_x[0] = 0;                             /* 59250, 59264: never written */
    speed_x[1] = s_w * (1.0f / 640);
    speed_x[2] = speed_x[1] * 5.0f;
    speed_x[3] = speed_x[1] * 10.0f;
    speed_x[4] = speed_x[2];
    speed_y[0] = 0;
    speed_y[1] = s_h * (1.0f / 480);
    speed_y[2] = speed_y[1] * 5.0f;
    speed_y[3] = speed_y[1] * 10.0f;
    speed_y[4] = speed_y[2];
    for (i = 0; i < 5; i++) {
        x_track[i].time = 10.0f;                /* 535f4 */
        x_track[i].value = &speed_x[i];
        y_track[i].time = 10.0f;                /* 53624 */
        y_track[i].value = &speed_y[i];
    }
    x_track[5].time = y_track[5].time = -1.0f;
    x_track[5].value = y_track[5].value = NULL;

    spin = 0.55f;
    EFFECT_COMMAND(roto, CMD_ROTO_SPIN, &spin, 0);
    EFFECT_COMMAND(roto, CMD_ROTO_MAPS, viriiz, mask);
    Sequence(seq_spin, 1, s_spin_track, roto, ROTO_SEQ_SPIN);
    Sequence(seq_zoom, 1, s_zoom_track, roto, ROTO_SEQ_ZOOM);
    Sequence(seq_x, 1, x_track, roto, ROTO_SEQ_SPEED_X);
    Sequence(seq_y, 1, y_track, roto, ROTO_SEQ_SPEED_Y);
    CEngine_Add(g_engine, &seq_spin->base);
    CEngine_Add(g_engine, &seq_zoom->base);
    CEngine_Add(g_engine, &seq_x->base);
    CEngine_Add(g_engine, &seq_y->base);
    CEngine_Add(g_engine, &roto->base);
    roto_map = CMapList_FromWindow(g_maplist, "RotoVir", win_roto);

    /* --- the names, on top of the rotozoom ---------------------------------
     * Number 0 goes at the bottom left; the others from top to bottom, 48
     * lines apart, by turns against the left and the right side. */
    p0[0].x = 0;
    p0[0].y = Y(482.0f - s_height[0]);
    p1[0].x = X(s_width[0]);
    p1[0].y = Y(s_height[0]) + p0[0].y;
    for (i = 1; i < NAMES; i++) {
        p0[i].x = i - 1 & 1 ? X(642.0f - s_width[i]) : 0;
        p0[i].y = Y((float)((i - 1) * 48));
        p1[i].x = X(s_width[i]) + p0[i].x;
        p1[i].y = Y(s_height[i]) + p0[i].y;
    }
    for (i = 0; i < NAMES; i++) {
        win = NewWindow(p0[i].x, p0[i].y, p1[i].x, p1[i].y, WIN_MAP, roto_map);
        p = malloc(sizeof(CFade));
        fade = p ? CFade_Construct((CFade *)p, win, 0, END_NAMES) : NULL;
        name_seq[i] = NewSequencer(END_NAMES);
        map = CMapList_Create(g_maplist, s_map_names[i], X(s_width[i]) + 1,
                              Y(s_height[i]) + 1, MAP_565, NULL);
        pos.x = X(s_src_x[i]);
        pos.y = Y(s_src_y[i]);
        CMap_CopyRect(map, names, &pos);
        EFFECT_COMMAND(fade, CMD_FADE_SOURCE, map, 0);
        s_name_track[0].time = s_name_time[i];
        s_name_track[2].time = i == 0 ? 2.5f : 0.55f;
        Sequence(name_seq[i], 0, s_name_track, fade, FADE_SEQ_LIGHT);
        CEngine_Add(g_engine, &name_seq[i]->base);
        CEngine_Add(g_engine, &fade->base);
    }
    if (names) {
        CMap_Destruct(names);
        free(names);
    }

    /* --- noise over all that ------------------------------------------------ */
    seq_colour = NewSequencer(END_COLOUR);      /* 59114 */
    seq_level = NewSequencer(END_BACK);         /* 59118 */
    win_noise = NewWindow(0, 0, s_x_max, s_y_max, WIN_PRIVATE, NULL);
    p = malloc(sizeof(CNoise));
    noise = p ? CNoise_Construct((CNoise *)p, win_noise, 0, END_BACK) : NULL;
    EFFECT_COMMAND(noise, CMD_NOISE_SOURCE, roto_map, 0);
    Sequence(seq_colour, 1, s_colour_track, noise, NOISE_SEQ_COLOUR);
    Sequence(seq_level, 1, s_level_track, noise, NOISE_SEQ_LEVEL);
    CEngine_Add(g_engine, &seq_colour->base);
    CEngine_Add(g_engine, &seq_level->base);
    CEngine_Add(g_engine, &noise->base);
    noise_map = CMapList_FromWindow(g_maplist, "NoiseVir", win_noise);

    /* --- the only window that is seen --------------------------------------- */
    seq_dark = NewSequencer(END_ALL);           /* 59124 */
    seq_cross = NewSequencer(END_ALL);          /* 59128 */
    seq_map = NewSequencer(END_ALL);            /* 5912c */
    win_screen = NewWindow(0, 0, s_x_max, s_y_max, WIN_DIRECT, NULL);
    p = malloc(sizeof(CFade));
    screen = p ? CFade_Construct((CFade *)p, win_screen, 0, END_ALL) : NULL;
    map_track[0].time = 40.0f;                  /* 5378c */
    map_track[0].value = roto_map;
    map_track[1].time = 20.0f;
    map_track[1].value = logo;
    map_track[2].time = -1.0f;
    map_track[2].value = NULL;
    EFFECT_COMMAND(screen, CMD_FADE_SOURCE, noise_map, 0);
    Sequence(seq_dark, 0, s_screen_track, screen, FADE_SEQ_AMOUNT);
    Sequence(seq_cross, 0, s_cross_track, screen, FADE_SEQ_CROSS);
    Sequence(seq_map, 0, map_track, screen, FADE_SEQ_SOURCE2);
    CEngine_Add(g_engine, &seq_dark->base);
    CEngine_Add(g_engine, &seq_cross->base);
    CEngine_Add(g_engine, &seq_map->base);
    CEngine_Add(g_engine, &screen->base);

    System_Run();

    /* seq_x, seq_y, the names and all the windows are not released */
    CEngine_Remove(g_engine, &seq_map->base, 1);
    CEngine_Remove(g_engine, &seq_cross->base, 1);
    CEngine_Remove(g_engine, &seq_dark->base, 1);
    CEngine_Remove(g_engine, &screen->base, 1);
    CEngine_Remove(g_engine, &seq_level->base, 1);
    CEngine_Remove(g_engine, &seq_colour->base, 1);
    CEngine_Remove(g_engine, &noise->base, 1);
    CEngine_Remove(g_engine, &seq_zoom->base, 1);
    CEngine_Remove(g_engine, &seq_spin->base, 1);
    CEngine_Remove(g_engine, &roto->base, 1);
    CEngine_Remove(g_engine, &engine->base, 1);
    System_Shutdown();
    exit(0);
    return 0;
}
