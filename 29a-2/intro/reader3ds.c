/*
 * reader3ds.c - C3dsrdr, 1b950-1d9df: reader of Autodesk 3D Studio files.
 *
 * A .3ds file is a tree of chunks { u16 id; u32 length, header included }.
 * Every known id has an optional handler; the handler reads its own data and
 * calls ReadChunks again for the nested chunks.  The whole key framer section
 * is parsed and thrown away: the authors' plans went further than the intro.
 */
#include <math.h>
#include "engine3d.h"

static const char *const s_reader_errors[] = {              /* 53944 */
    "Can't open 3DS file", "Insuficient memory"
};

/* State of the parser, global in the original: 5be2c-5be94. */
static int        s_size;                   /* 5be2c */
static int        s_pos;                    /* 5be30 */
static u8        *s_data;                   /* 5be34 */
static CEngine3D *s_scene;                  /* 5be38 */
static int        s_material;               /* 5be3c - current items */
static int        s_camera;                 /* 5be40 - written only */
static int        s_object;                 /* 5be44 */
static int        s_light;                  /* 5be48 */
static char       s_string[64];             /* 5be54 */
static float     *s_uv;                     /* 5be94 - u,v per vertex of the mesh */

/* The original handlers have one more argument, the nesting depth * 2 (the
 * indentation of a listing that is no longer printed); left out here. */
typedef struct ChunkType {
    u16         id;
    const char *name;                       /* empty strings in this build */
    void      (*read)(int end);             /* NULL: only nested chunks */
} ChunkType;

static void ReadChunks(int end);

/* --- primitive data -------------------------------------------------------- */

static void Read(void *out, int size)
{
    memcpy(out, s_data + s_pos, size);
    s_pos += size;
}

static int ReadWord(void)
{
    u16 v;

    Read(&v, sizeof(v));
    return v;
}

/* 1bba8 - the original also compares each character with -1 (EOF), which an
 * unsigned char never is */
static void ReadString(void)
{
    int i = 0;

    while ((s_string[i] = (char)s_data[s_pos++]) != 0)
        i++;
}

/* 3D Studio has z up; here y points down and z into the screen. */
static void ReadPoint(Vector *out)
{
    float v[3];

    Read(v, sizeof(v));
    out->x = v[0];
    out->y = -v[2];
    out->z = -v[1];
}

static Object *CurrentObject(void)
{
    return SCENE_OBJECT(s_scene, s_object);
}

/* Index of the material called s_string, or the number of materials. */
static int FindMaterial(void)
{
    int i;

    for (i = 0; i < s_scene->materials.count; i++)
        if (!strcmp(s_string, SCENE_MATERIAL(s_scene, i)->name))
            break;
    return i;
}

/* --- chunk handlers -------------------------------------------------------- */

/* 1bb2c - 4111, 4165, 4170 and 7001: skipped */
static void Read_Nothing(int end)
{
    (void)end;
}

/* 1bb30 */
static void Read_ColourF(int end)
{
    float rgb[3];

    (void)end;
    Read(rgb, sizeof(rgb));
}

/* 1bb6c */
static void Read_Colour24(int end)
{
    u8 rgb[3];

    (void)end;
    Read(rgb, sizeof(rgb));
}

/* 1bbf4 */
static void Read_NamedObject(int end)
{
    ReadString();
    ReadChunks(end);
}

/* 1bc5c */
static void Read_Mesh(int end)
{
    s_object = CArray_Add(&s_scene->objects, &g_object_type, NULL);
    strcpy(CurrentObject()->name, s_string);
    ReadChunks(end);
}

/* 1bda0 */
static void Read_Vertices(int end)
{
    Object *obj = CurrentObject();
    int i, n = ReadWord();

    (void)end;
    obj->vertex_count = n;
    obj->vertices = (Vertex *)malloc(n * sizeof(Vertex));
    for (i = 0; i < n; i++)
        ReadPoint(&obj->vertices[i].pos);
}

/* 1be8c - relies on the texture coordinates (4140) being in the file before
 * the faces.  s_uv is freed but not cleared, so a later mesh without mapping
 * would read freed memory. */
static void Read_Faces(int end)
{
    Object *obj = CurrentObject();
    Vertex *vertices = obj->vertices;
    int i, k, n = ReadWord();
    u16 index[3];

    obj->face_count = n;
    obj->faces = (Face *)malloc(n * sizeof(Face));
    for (i = 0; i < n; i++) {
        Face *face = &obj->faces[i];

        Read(index, sizeof(index));
        face->is_quad = 0;
        for (k = 0; k < 3; k++)
            face->v[k] = &vertices[index[k]];
        face->flags = ReadWord();
        Face_ComputeNormal(face);
        for (k = 0; k < 3; k++) {
            if (s_uv) {
                face->uv[k].u = (int)(s_uv[index[k] * 2] * 65536.0f);
                face->uv[k].v = (int)(s_uv[index[k] * 2 + 1] * 65536.0f);
            } else {
                face->uv[k].u = 0;
                face->uv[k].v = 0;
            }
        }
        face->material = SCENE_MATERIAL(s_scene, 0);
    }
    if (s_uv)
        free(s_uv);
    ReadChunks(end);
}

/* 1c104 - the faces that use a material */
static void Read_FaceMaterial(int end)
{
    Face *faces;
    int n, index;

    (void)end;
    ReadString();
    n = ReadWord();
    index = FindMaterial();
    if (index == s_scene->materials.count)
        index = 0;                          /* not defined: the default one */
    faces = CurrentObject()->faces;
    while (n-- > 0)
        faces[ReadWord()].material = SCENE_MATERIAL(s_scene, index);
}

/* 1c290 */
static void Read_TexCoords(int end)
{
    int i, k, n = ReadWord();
    float uv[2];

    (void)end;
    s_uv = (float *)malloc(n * 2 * sizeof(float));
    for (i = 0; i < n; i++) {
        Read(uv, sizeof(uv));
        for (k = 0; k < 2; k++)
            s_uv[i * 2 + k] = uv[k] > 0.999 ? 0.999f : uv[k];
    }
}

/* 1c3c8 - smoothing groups, one 32 bit mask per face; not used */
static void Read_Smoothing(int end)
{
    s32 groups;
    int i;

    while (s_pos < end) {
        Read(&groups, sizeof(groups));
        for (i = 0; i < 32; i++)
            ;                               /* an empty loop remains */
    }
}

/* 1c424 - 3x3 axes (dropped) and the position of the pivot */
static void Read_LocalAxes(int end)
{
    Object *obj = CurrentObject();
    float axes[9];

    (void)end;
    Read(axes, sizeof(axes));
    obj->rot.x = 0;
    obj->rot.y = 0;
    obj->rot.z = 0;
    ReadPoint(&obj->pos);
}

/* 1c538 */
static void Read_Light(int end)
{
    Vector pos;

    ReadPoint(&pos);
    s_light = CArray_Add(&s_scene->lights, &g_light_type, NULL);
    SCENE_LIGHT(s_scene, s_light)->pos = pos;
    ReadChunks(end);
}

/* 1c6a0 - target, hot spot and fall off (the last two dropped) */
static void Read_Spotlight(int end)
{
    float angles[2];

    (void)end;
    ReadPoint(&SCENE_LIGHT(s_scene, s_light)->target);
    Read(angles, sizeof(angles));
}

/* 1c738 - position, target, roll and lens; the last two dropped */
static void Read_Camera(int end)
{
    Vector pos, target;
    float roll_lens[2];
    Camera *cam;

    (void)end;
    ReadPoint(&pos);
    ReadPoint(&target);
    Read(roll_lens, sizeof(roll_lens));
    s_camera = CArray_Add(&s_scene->cameras, &g_camera_type, NULL);
    cam = SCENE_CAMERA(s_scene, s_camera);
    cam->pos = pos;
    cam->target = target;
    cam->fov = (float)(2.0 / tan(1.047197580337524));       /* 60 degrees */
}

/* 1c8d4 */
static void Read_MaterialName(int end)
{
    Material *mat;

    (void)end;
    ReadString();
    s_material = FindMaterial();
    if (s_material != s_scene->materials.count)
        return;                             /* already there */
    s_material = CArray_Add(&s_scene->materials, &g_material_type, NULL);
    mat = SCENE_MATERIAL(s_scene, s_material);
    strcpy(mat->name, s_string);
    mat->textured = 0;
    mat->unused = 0;
}

/* 1cad0 - texture file: always scaled to 256x256 */
static void Read_MapName(int end)
{
    CMap *map;

    (void)end;
    ReadString();
    if (s_material == -1)
        return;
    map = CMapList_Load(g_maplist, s_string, 256, 256, MAP_565);
    if (map) {
        SCENE_MATERIAL(s_scene, s_material)->map = map;
        SCENE_MATERIAL(s_scene, s_material)->textured = 1;
    }
}

/* --- key framer: everything is read and forgotten -------------------------- */

/* 1cb84 */
static void Read_KfSegment(int end)
{
    s32 first_last[2];

    (void)end;
    Read(first_last, sizeof(first_last));
}

/* 1cbc0 */
static void Read_KfNode(int end)
{
    u16 flags[2];

    (void)end;
    ReadString();
    Read(flags, sizeof(flags));
    ReadWord();                             /* parent */
}

/* 1cc6c */
static void Read_KfPivot(int end)
{
    float pivot[3];

    (void)end;
    Read(pivot, sizeof(pivot));
}

/* 1cca8 - one float per flag: Tension, Continuity, Bias, Ease To, Ease From */
static void Read_SplineData(int flags)
{
    float value;
    int i;

    for (i = 0; i < 16; i++)
        if (flags & 1 << i)
            Read(&value, sizeof(value));
}

/* Track header: five words (flags and unknown ones), the number of keys and
 * one more word. */
static int Read_TrackHeader(void)
{
    int i, keys;

    for (i = 0; i < 5; i++)
        ReadWord();
    keys = ReadWord();
    ReadWord();
    return keys;
}

static void Read_KeyHeader(void)
{
    ReadWord();                             /* frame */
    ReadWord();
    Read_SplineData(ReadWord());            /* inlined */
}

static void Read_Track(int value_size)
{
    u8 value[16];
    int keys = Read_TrackHeader();

    while (keys-- > 0) {
        Read_KeyHeader();
        Read(value, value_size);
    }
}

/* 1cd14 - position */
static void Read_KfPosition(int end) { (void)end; Read_Track(3 * sizeof(float)); }
/* 1cf00 - rotation: angle and axis */
static void Read_KfRotation(int end) { (void)end; Read_Track(4 * sizeof(float)); }
/* 1d0ec - scale */
static void Read_KfScale(int end)    { (void)end; Read_Track(3 * sizeof(float)); }
/* 1d2c8 - field of view */
static void Read_KfFov(int end)      { (void)end; Read_Track(sizeof(float)); }
/* 1d4b0 - roll */
static void Read_KfRoll(int end)     { (void)end; Read_Track(sizeof(float)); }

/* 1d688 - morph: the name of an object per key */
static void Read_KfMorph(int end)
{
    int keys = Read_TrackHeader();

    (void)end;
    while (keys-- > 0) {
        Read_KeyHeader();
        ReadString();
    }
}

/* 1d874 - hide: no spline data */
static void Read_KfHide(int end)
{
    int i, keys = Read_TrackHeader();

    (void)end;
    while (keys-- > 0) {
        ReadWord();
        for (i = 0; i < 2; i++)
            ReadWord();
    }
}

/* 1d9a0 */
static void Read_KfNumber(int end)
{
    (void)end;
    ReadWord();
}

/* 5394c - same order as in the original; the comments are the names of the
 * chunks in the 3D Studio file toolkit */
static const ChunkType s_chunks[] = {
    { 0x0010, "", Read_ColourF },           /* COLOR_F */
    { 0x0011, "", Read_Colour24 },          /* COLOR_24 */
    { 0xc23d, "", NULL },                   /* PRJDATA */
    { 0x3daa, "", NULL },                   /* MLIBMAGIC */
    { 0x4d4d, "", NULL },                   /* M3DMAGIC, the whole file */
    { 0x3d3d, "", NULL },                   /* MDATA, the scene */
    { 0x1200, "", NULL },                   /* SOLID_BGND */
    { 0x2100, "", NULL },                   /* AMBIENT_LIGHT */
    { 0x4000, "", Read_NamedObject },       /* NAMED_OBJECT */
    { 0x4100, "", Read_Mesh },              /* N_TRI_OBJECT */
    { 0x4110, "", Read_Vertices },          /* POINT_ARRAY */
    { 0x4111, "", Read_Nothing },           /* POINT_FLAG_ARRAY */
    { 0x4120, "", Read_Faces },             /* FACE_ARRAY */
    { 0x4165, "", Read_Nothing },           /* MESH_COLOR */
    { 0x4130, "", Read_FaceMaterial },      /* MSH_MAT_GROUP */
    { 0x4140, "", Read_TexCoords },         /* TEX_VERTS */
    { 0x4170, "", Read_Nothing },           /* MESH_TEXTURE_INFO */
    { 0x4150, "", Read_Smoothing },         /* SMOOTH_GROUP */
    { 0x4160, "", Read_LocalAxes },         /* MESH_MATRIX */
    { 0x4600, "", Read_Light },             /* N_DIRECT_LIGHT */
    { 0x4610, "", Read_Spotlight },         /* DL_SPOTLIGHT */
    { 0x4700, "", Read_Camera },            /* N_CAMERA */
    { 0x4f00, "", NULL },
    { 0x7001, "", Read_Nothing },           /* VIEWPORT_LAYOUT */
    { 0xafff, "", NULL },                   /* MAT_ENTRY */
    { 0xa000, "", Read_MaterialName },      /* MAT_NAME */
    { 0xa010, "", NULL },                   /* MAT_AMBIENT */
    { 0xa020, "", NULL },                   /* MAT_DIFFUSE */
    { 0xa030, "", NULL },                   /* MAT_SPECULAR */
    { 0xa200, "", NULL },                   /* MAT_TEXMAP */
    { 0xa230, "", NULL },                   /* MAT_BUMPMAP */
    { 0xa300, "", Read_MapName },           /* MAT_MAPNAME */
    { 0xb000, "", NULL },                   /* KFDATA */
    { 0xb001, "", NULL },                   /* AMBIENT_NODE_TAG */
    { 0xb002, "", NULL },                   /* OBJECT_NODE_TAG */
    { 0xb008, "", Read_KfSegment },         /* KFSEG */
    { 0xb010, "", Read_KfNode },            /* NODE_HDR */
    { 0xb013, "", Read_KfPivot },           /* PIVOT */
    { 0xb020, "", Read_KfPosition },        /* POS_TRACK_TAG */
    { 0xb021, "", Read_KfRotation },        /* ROT_TRACK_TAG */
    { 0xb022, "", Read_KfScale },           /* SCL_TRACK_TAG */
    { 0xb026, "", Read_KfMorph },           /* MORPH_TRACK_TAG */
    { 0xb029, "", Read_KfHide },            /* HIDE_TRACK_TAG */
    { 0xb030, "", Read_KfNumber },          /* NODE_ID */
    { 0xb003, "", NULL },                   /* CAMERA_NODE_TAG */
    { 0xb004, "", NULL },                   /* TARGET_NODE_TAG */
    { 0xb005, "", NULL },                   /* LIGHT_NODE_TAG */
    { 0xb006, "", NULL },                   /* L_TARGET_NODE_TAG */
    { 0xb007, "", NULL },                   /* SPOTLIGHT_NODE_TAG */
    { 0xb023, "", Read_KfFov },             /* FOV_TRACK_TAG */
    { 0xb024, "", Read_KfRoll },            /* ROLL_TRACK_TAG */
};
#define CHUNK_TYPES ((int)(sizeof(s_chunks) / sizeof(s_chunks[0])))

/* --- parser ---------------------------------------------------------------- */

/* 1ba24 - inlined in ReadChunks */
static int FindChunk(u16 id)
{
    int i;

    for (i = 0; i < CHUNK_TYPES; i++)
        if (s_chunks[i].id == id)
            return i;
    return -1;
}

/* 1ba50 - all the chunks from the current position to end */
static void ReadChunks(int end)
{
    int next, type;
    u16 id;
    s32 length;

    while (s_pos < end) {
        next = s_pos;
        Read(&id, sizeof(id));
        Read(&length, sizeof(length));
        if (!length)
            return;
        next += length;
        type = FindChunk(id);
        if (type >= 0) {
            if (s_chunks[type].read)
                s_chunks[type].read(next);
            else
                ReadChunks(next);
        }
        s_pos = next;
    }
}

/* --- C3dsrdr --------------------------------------------------------------- */

/* 1b950 */
C3dsrdr *C3dsrdr_Construct(C3dsrdr *self)
{
    CError_Construct(&self->base, "C3dsrdr", s_reader_errors);
    return self;
}

/* 1b978 - adds the contents of a file of the database to the scene */
int C3dsrdr_Load(C3dsrdr *self, CEngine3D *engine, const char *filename)
{
    s_scene = engine;
    s_size = CDatabase_FileSize(g_database, filename);
    if (!s_size) {
        self->base.error = 0;
        return 0;
    }
    s_data = (u8 *)malloc(s_size);
    if (!s_data) {
        self->base.error = 1;
        return 0;
    }
    if (!CDatabase_Read(g_database, filename, s_data, s_size, 0)) {
        self->base.error = 0;               /* s_data is leaked */
        return 0;
    }
    s_material = 0;
    s_light = 0;
    s_object = 0;
    s_camera = 0;
    s_pos = 0;
    ReadChunks(s_size);
    free(s_data);
    return 1;
}
