/*
 * engine3d.h - the 3D half of the engine: scene structures (as filled by the
 * .3ds reader), vector and matrix helpers, the span buffer rasteriser and the
 * CEngine3D effect.
 *
 * Conventions: row vectors (v' = v * M), left handed view space with z going
 * into the screen, screen coordinates and texture coordinates in 16.16.
 */
#ifndef ENGINE3D_H
#define ENGINE3D_H

#include "exo.h"

#pragma pack(push, 1)

typedef struct Vector {
    float x, y, z;
} Vector;

typedef struct Matrix {
    float m[4][4];                  /* row 3 is the translation */
} Matrix;

/* ------------------------------------------------------------------ scene */

typedef struct Vertex {
    Vector pos;                     /* object space */
    int    sx, sy, sz;              /* screen, 16.16 */
    int    refs;                    /* visible faces that use it */
} Vertex;                                   /* 0x1c bytes */

typedef struct Normal {             /* no reader fills them in */
    Vector dir;
    int    light;                   /* 256 = full */
    int    refs;
} Normal;                                   /* 0x14 bytes */

typedef struct TexCoord {
    int u, v;                       /* 16.16 texels; u is the texture row */
} TexCoord;

typedef struct Material {
    char  name[64];
    int   textured;
    int   unused;                   /* always 0 */
    CMap *map;
} Material;                                 /* 0x4c bytes */

struct Rasterizer;

typedef struct Face {
    Vertex            *v[4];        /* v[3] for quads */
    Normal            *n[4];        /* never set */
    Vector             normal;
    TexCoord           uv[4];
    Material          *material;
    int                is_quad;     /* always 0 */
    int                visible;
    int                flags;       /* of the .3ds file */
    struct Rasterizer *rasterizer;
} Face;                                     /* 0x60 bytes */

typedef struct Object {
    char    name[64];
    int     unused;
    Vector  pos;
    Vector  rot;                    /* angles around x, y and z */
    int     vertex_count;
    int     face_count;
    int     normal_count;
    Vertex *vertices;
    Face   *faces;
    Normal *normals;
    float   radius2;                /* square of the bounding radius */
} Object;                                   /* 0x78 bytes */

typedef struct Camera {
    char   name[64];                /* never set */
    int    unused1;                 /* 0 */
    Vector pos;
    Vector unused2;
    Vector target;
    float  fov;                     /* 2 / tan(60 degrees) */
} Camera;                                   /* 0x6c bytes */

typedef struct Light {
    char   name[64];                /* never set */
    int    unused1;
    Vector pos;
    u8     unused2[16];
    Vector target;                  /* spot lights */
    u8     unused3[20];
} Light;                                    /* 0x80 bytes */

typedef struct ClipPlane {
    Vector world;                   /* normal in view space */
    Vector local;                   /* the same, a plain copy */
    float  distance;
    float  unused;
} ClipPlane;

typedef struct Frustum {
    ClipPlane plane[4];             /* left, right, and the two horizontal ones */
    int       unused;
    float     proj_x, proj_y;       /* projection distances, in pixels */
} Frustum;                                  /* 0x8c bytes */

extern const CArrayType g_camera_type;      /* 52ef8 */
extern const CArrayType g_object_type;      /* 52ee4 */
extern const CArrayType g_light_type;       /* 52ed0 */
extern const CArrayType g_material_type;

/* ------------------------------------------------------------ span buffer */

struct Span;
typedef void (*SpanDrawFn)(struct Span *span);

/* One face on one screen line.  The spans of a line form a ring in the order
 * the faces were drawn, front to back. */
typedef struct Span {
    int          flags;             /* SPAN_GRADIENTS */
    u16          x0, x1;            /* inclusive */
    int          z0, z1;            /* written only */
    TexCoord     t0, t1;            /* at x0 and x1 */
    TexCoord     step;              /* per pixel, if SPAN_GRADIENTS */
    SpanDrawFn   draw;
    const u16   *texture;           /* 256x256, 565 */
    struct Span *prev, *next;
} Span;                                     /* 0x38 bytes */

#define SPAN_GRADIENTS 1

/* An interval of the current line that is already covered. */
typedef struct Interval {
    u16              x0, x1;
    struct Interval *next;
} Interval;                                 /* 8 bytes */

typedef struct SpanBuffer {
    Span    **lines;                /* first span of every line, or NULL */
    Span     *pool;
    Span      clipped;              /* what remains of a partly hidden span */
    Interval *interval_pool;
    Interval *covered;              /* list for the current line, by x0 */
    int       height;
    int       span_count;
    int       interval_count;
} SpanBuffer;                               /* 0x54 bytes */

SpanBuffer *SpanBuffer_Construct(SpanBuffer *self);
void SpanBuffer_Destruct(SpanBuffer *self);
int  SpanBuffer_Init(SpanBuffer *self, int height, int max_spans, int max_intervals);
void SpanBuffer_Free(SpanBuffer *self);
void SpanBuffer_Clear(SpanBuffer *self);
void SpanBuffer_Render(SpanBuffer *self, CWindow *win);
void SpanBuffer_RenderLine(SpanBuffer *self, Span *first);

extern u8 *g_span_line;                     /* 54150: screen line being drawn */
void Span_DrawTextured(Span *span);

/* ------------------------------------------------------------- rasteriser */

typedef struct RasterizerVtbl {
    void (*draw_face)(struct Rasterizer *self, Face *face, SpanBuffer *buf);
} RasterizerVtbl;

typedef struct Rasterizer {
    const RasterizerVtbl *vtbl;
    float                 aspect;   /* pixel aspect used by the camera */
} Rasterizer;                               /* 8 bytes */

extern const RasterizerVtbl g_rasterizer_vtbl;
void Rasterizer_DrawFace(Rasterizer *self, Face *face, SpanBuffer *buf);

/* ----------------------------------------------------------------- matrix */

Matrix *Matrix_AddTo(Matrix *self, const Matrix *b);
Matrix *Matrix_SubFrom(Matrix *self, const Matrix *b);
Matrix *Matrix_MulBy(Matrix *self, const Matrix *b);
Matrix *Matrix_ScaleBy(Matrix *self, float k);
Matrix *Matrix_Identity(Matrix *self);
Matrix *Matrix_Zero(Matrix *self);
Matrix *Matrix_Translation(Matrix *self, const Vector *pos);
Matrix *Matrix_Rotation(Matrix *self, const Vector *angles);
Matrix *Matrix_Scaling(Matrix *self, const Vector *scale);
Matrix *Matrix_LookAt(Matrix *self, const Vector *pos, const Vector *target);
Matrix *Matrix_Invert(Matrix *self);
void    Matrix_Add(Matrix *out, const Matrix *a, const Matrix *b);
void    Matrix_Sub(Matrix *out, const Matrix *a, const Matrix *b);
void    Matrix_Mul(Matrix *out, const Matrix *a, const Matrix *b);
void    Matrix_Scale(Matrix *out, const Matrix *a, float k);
Vector *Vector_Transform(Vector *out, const Matrix *m, const Vector *v);
Vector *Vector_InverseRotate(Vector *out, const Vector *v, const Matrix *m);

/* ---------------------------------------------------------------- objects */

void Face_ComputeNormal(Face *face);
void Object_Project(Object *obj, const Matrix *m, const CWindow *win,
                    float proj_x, float proj_y);
void Object_BackfaceCull(Object *obj, const Matrix *m, const Vector *view);
void Object_Light(Object *obj, const Matrix *m, const Vector *dir);
void Object_ResetFlags(Object *obj);
void Frustum_Set(Frustum *f, const Camera *cam, const CWindow *win, float aspect);
int  Frustum_CullObject(Frustum *f, Object *obj, const Vector *pos);
int  Frustum_FaceInside(const ClipPlane *plane, const Face *face);

typedef struct SortKey {
    u16 index;                      /* into CEngine3D.visible */
    u16 z;
} SortKey;

#define SORT_MAX       0x2000       /* keys per bucket */
#define SORT_TEMP_SIZE (16 * SORT_MAX * sizeof(SortKey))    /* 0x80000 */

void RadixSort(int count, SortKey *keys, SortKey *temp);

/* -------------------------------------------------------------- CEngine3D */

enum {
    CMD_3D_CAMERA = 6,              /* p1: index */
    CMD_3D_SCENE = 7,               /* p1: file name */
    CMD_3D_ASPECT = 8,              /* p1: float */
    CMD_3D_UNKNOWN = 9,             /* p1: a flag nobody reads */
    CMD_3D_BACKGROUND = 10          /* p1: 0/1, p2: CMap (256x256) */
};

typedef struct CEngine3D {
    CEffect     base;
    CError      err;
    int         loaded;
    int         unknown;            /* CMD_3D_UNKNOWN; not initialised */
    int         background;
    Face        bg_faces[2];
    Vertex      bg_vertices[4];
    int         bg_material;
    int         camera;             /* the active one */
    int         visible_count;
    SortKey    *keys;
    Face      **visible;
    SortKey    *sort_temp;
    Frustum     frustum;
    CArray      cameras;
    CArray      objects;
    CArray      lights;
    CArray      materials;
    SpanBuffer  spans;
    Rasterizer  rasterizer;
} CEngine3D;                                /* 0x2f8 bytes */

#define SCENE_CAMERA(s, i)   ((Camera *)(s)->cameras.data + (i))
#define SCENE_OBJECT(s, i)   ((Object *)(s)->objects.data + (i))
#define SCENE_LIGHT(s, i)    ((Light *)(s)->lights.data + (i))
#define SCENE_MATERIAL(s, i) ((Material *)(s)->materials.data + (i))

CEngine3D *CEngine3D_Construct(CEngine3D *self, CWindow *win, int start, int end);
void       CEngine3D_Destruct(CEffect *self);
int        CEngine3D_Command(CEffect *self, int cmd, void *p1, void *p2, int p3);
int        CEngine3D_Render(CEffect *self);
int        CEngine3D_LoadScene(CEngine3D *self, const char *filename);
void       CEngine3D_FreeScene(CEngine3D *self);
int        CEngine3D_SelectCamera(CEngine3D *self, int index);
void       CEngine3D_AddObject(CEngine3D *self, Object *obj, const Matrix *view);
void       CEngine3D_DrawBackground(CEngine3D *self);

#pragma pack(pop)

EXO_SIZE_CHECK(Vertex, 0x1c);
EXO_SIZE_CHECK(Normal, 0x14);
EXO_SIZE_CHECK(Material, 0x4c);
EXO_SIZE_CHECK(Face, 0x60);
EXO_SIZE_CHECK(Object, 0x78);
EXO_SIZE_CHECK(Camera, 0x6c);
EXO_SIZE_CHECK(Light, 0x80);
EXO_SIZE_CHECK(Frustum, 0x8c);
EXO_SIZE_CHECK(Span, 0x38);
EXO_SIZE_CHECK(Interval, 8);
EXO_SIZE_CHECK(SpanBuffer, 0x54);
EXO_SIZE_CHECK(Rasterizer, 8);
EXO_SIZE_CHECK(CEngine3D, 0x2f8);

#endif
