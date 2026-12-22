/*
 * engine3d.c - CEngine3D, 154c0-1720f: the textured object of the intro.
 */
#include "engine3d.h"

static const char *const s_engine3d_errors[] = {            /* 53854 */
    "No cameras defined!", "Invalid camera selected!", "Can't read scene file!",
    "Insuficient memory!", "Sort stack must be incremented!"
};

static const CEffectVtbl s_engine3d_vtbl = { CEngine3D_Render, CEngine3D_Command };

#define MAX_FACES  SORT_MAX
#define BACK_DEPTH (20000 << 16)

/* 11110 */
static void Camera_Construct(void *item)
{
    ((Camera *)item)->unused1 = 0;
}

/* 11950 */
static void Object_Construct(void *item)
{
    Object *o = (Object *)item;

    /* position, angles and radius are left as they are */
    o->unused = 0;
    o->vertex_count = o->face_count = o->normal_count = 0;
    o->vertices = NULL;
    o->faces = NULL;
    o->normals = NULL;
}

/* 11910 */
static void Object_Destruct(void *item)
{
    Object *o = (Object *)item;

    if (o->vertices)
        free(o->vertices);
    if (o->faces)
        free(o->faces);
    if (o->normals)
        free(o->normals);
}

const CArrayType g_light_type    = { sizeof(Light), NULL, NULL };
const CArrayType g_object_type   = { sizeof(Object), Object_Construct, Object_Destruct };
const CArrayType g_camera_type   = { sizeof(Camera), Camera_Construct, NULL };
const CArrayType g_material_type = { sizeof(Material), NULL, NULL };

/* --- life cycle ------------------------------------------------------------ */

/* 154c0 */
CEngine3D *CEngine3D_Construct(CEngine3D *self, CWindow *win, int start, int end)
{
    CEffect_Construct(&self->base, win, start, end);
    CError_Construct(&self->err, "CEngine3D", s_engine3d_errors);
    self->loaded = 0;
    self->background = 0;
    self->camera = -1;
    self->sort_temp = NULL;
    CArray_Construct(&self->cameras, &g_camera_type, 0x10);
    CArray_Construct(&self->objects, &g_object_type, 0x20);
    CArray_Construct(&self->lights, &g_light_type, 0x20);
    CArray_Construct(&self->materials, &g_material_type, 0x20);
    SpanBuffer_Construct(&self->spans);
    self->rasterizer.vtbl = &g_rasterizer_vtbl;
    self->rasterizer.aspect = 0.75f;
    self->base.vtbl = &s_engine3d_vtbl;
    self->keys = NULL;
    self->visible = NULL;
    return self;
}

/* 164b8 - "visible" is not released, here or anywhere else */
void CEngine3D_FreeScene(CEngine3D *self)
{
    CArray_Clear(&self->objects, &g_object_type);
    CArray_Clear(&self->cameras, &g_camera_type);
    CArray_Clear(&self->lights, &g_light_type);
    CArray_Clear(&self->materials, &g_material_type);
    if (self->keys)
        free(self->keys);
    if (self->sort_temp)
        free(self->sort_temp);
}

/* 15698 */
void CEngine3D_Destruct(CEffect *effect)
{
    CEngine3D *self = (CEngine3D *)effect;

    self->base.vtbl = &s_engine3d_vtbl;
    CEngine3D_FreeScene(self);
    SpanBuffer_Destruct(&self->spans);
    CArray_Destruct(&self->materials, &g_material_type);
    CArray_Destruct(&self->lights, &g_light_type);
    CArray_Destruct(&self->objects, &g_object_type);
    CArray_Destruct(&self->cameras, &g_camera_type);
    CEffect_Destruct(effect);
}

/* --- scene ----------------------------------------------------------------- */

static void UpdateFrustum(CEngine3D *self)
{
    Frustum_Set(&self->frustum, SCENE_CAMERA(self, self->camera),
                self->base.window, self->rasterizer.aspect);
}

/* 16fd4 */
int CEngine3D_SelectCamera(CEngine3D *self, int index)
{
    if (index >= self->cameras.count) {
        self->err.error = 1;
        return 0;
    }
    self->camera = index;
    UpdateFrustum(self);
    return 1;
}

/* 15f44 - reads a .3ds file and prepares it for drawing */
int CEngine3D_LoadScene(CEngine3D *self, const char *filename)
{
    int i, j, k, faces, height;
    Material *mat;

    if (self->loaded)
        CEngine3D_FreeScene(self);

    /* number 0, for the faces without a material */
    CArray_Add(&self->materials, &g_material_type, NULL);
    mat = SCENE_MATERIAL(self, 0);
    strcpy(mat->name, "_Default_");
    mat->textured = 0;
    mat->unused = 0;

    if (!C3dsrdr_Load(g_3ds_reader, self, filename)) {
        self->err.error = 2;
        return 0;
    }

    for (i = 0; i < self->objects.count; i++) {
        Object *obj = SCENE_OBJECT(self, i);
        float r2, max = 0;

        for (j = 0; j < obj->vertex_count; j++) {
            const Vector *p = &obj->vertices[j].pos;

            r2 = p->x * p->x + p->y * p->y + p->z * p->z;
            if (r2 > max)
                max = r2;
        }
        obj->radius2 = max;
    }

    faces = 0;
    for (i = 0; i < self->objects.count; i++)
        faces += SCENE_OBJECT(self, i)->face_count;
    self->keys = (SortKey *)malloc(faces * sizeof(SortKey));
    self->visible = (Face **)malloc(faces * sizeof(Face *));
    if (faces > MAX_FACES) {
        self->err.error = 4;
        return 0;
    }
    self->sort_temp = (SortKey *)malloc(SORT_TEMP_SIZE);
    if (!self->keys || !self->visible || !self->sort_temp) {
        self->err.error = 3;
        return 0;
    }

    /* the reader leaves u, v as fractions of the texture (16.16); turn them
     * into texels, and swap them for the mapper */
    for (i = 0; i < self->objects.count; i++) {
        Object *obj = SCENE_OBJECT(self, i);

        for (j = 0; j < obj->face_count; j++) {
            Face *face = &obj->faces[j];
            const CMap *map;

            face->rasterizer = &self->rasterizer;
            if (!face->material->textured)
                continue;
            map = face->material->map;
            for (k = 0; k < (face->is_quad ? 4 : 3); k++) {
                int u = face->uv[k].u * map->height;
                int v = face->uv[k].v * map->width;

                face->uv[k].u = -v;
                face->uv[k].v = -u;
            }
        }
    }

    height = self->base.window->height;
    if (!SpanBuffer_Init(&self->spans, height, faces * (height / 4), faces)) {
        self->err.error = 3;
        return 0;
    }
    if (self->cameras.count < 1) {
        self->err.error = 1;
        self->err.error = 0;            /* sic: "No cameras defined!" */
        return 0;
    }
    self->camera = 0;
    UpdateFrustum(self);
    self->loaded = 1;
    CEffect_ResetTime(&self->base);
    return 1;
}

/* 15884 */
int CEngine3D_Command(CEffect *effect, int cmd, void *p1, void *p2, int p3)
{
    CEngine3D *self = (CEngine3D *)effect;
    Material *mat;

    (void)p3;
    switch (cmd) {
    case CMD_3D_CAMERA:
        return CEngine3D_SelectCamera(self, (int)(intptr_t)p1);           /* inlined */

    case CMD_3D_SCENE:
        return CEngine3D_LoadScene(self, (const char *)p1);     /* inlined */

    case CMD_3D_ASPECT:
        self->rasterizer.aspect = *(const float *)p1;
        /* the index is -1 before a scene is loaded, which passes the test;
         * the intro loads it first */
        if (self->camera < self->cameras.count)
            UpdateFrustum(self);
        else
            self->err.error = 1;
        return 1;

    case CMD_3D_UNKNOWN:
        self->unknown = (int)(intptr_t)p1;
        return 1;

    case CMD_3D_BACKGROUND:
        if (!p1 || !p2) {
            self->background = 0;
            return 1;
        }
        self->background = 1;
        self->bg_material = CArray_Add(&self->materials, &g_material_type, NULL);
        mat = SCENE_MATERIAL(self, self->bg_material);
        strcpy(mat->name, "Background");
        mat->textured = 1;
        mat->unused = 0;
        mat->map = (CMap *)p2;
        return 1;
    }
    return CEffect_Command(effect, cmd, p1, p2, 0);
}

/* --- drawing --------------------------------------------------------------- */

/* 16db8 - transforms an object and adds its visible faces to the list */
void CEngine3D_AddObject(CEngine3D *self, Object *obj, const Matrix *view)
{
    const Camera *cam = SCENE_CAMERA(self, self->camera);
    Matrix rotation, translation, world, m;
    int i, k, z, min, n = self->visible_count;

    Matrix_Rotation(&rotation, &obj->rot);
    Matrix_Translation(&translation, &obj->pos);
    Matrix_Mul(&world, &rotation, &translation);
    Matrix_Mul(&m, &world, view);
    Object_ResetFlags(obj);
    /* the target is always 0,0,0: see Vector_InverseRotate */
    Object_BackfaceCull(obj, &m, &cam->target);
    Object_Project(obj, &m, self->base.window, self->frustum.proj_x,
                   self->frustum.proj_y);

    for (i = 0; i < obj->face_count; i++) {
        Face *face = &obj->faces[i];

        if (!face->visible)
            continue;
        min = face->v[0]->sz >> 12;
        for (k = 1; k < (face->is_quad ? 4 : 3); k++) {
            z = face->v[k]->sz >> 12;
            if (z < min)
                min = z;
        }
        self->keys[n].z = (u16)min;
        self->keys[n].index = (u16)n;
        self->visible[n] = face;
        n++;
    }
    self->visible_count = n;
}

static void SetTexCoord(TexCoord *t, int u, int v)
{
    t->u = u;
    t->v = v;
}

/* 17030 - two triangles behind everything else */
void CEngine3D_DrawBackground(CEngine3D *self)
{
    Material *mat;
    int right, bottom, u_max, v_max, i;
    Vertex *v = self->bg_vertices;
    Face *f = self->bg_faces;

    if (!self->bg_material)
        return;
    mat = SCENE_MATERIAL(self, self->bg_material);
    right = (self->base.window->width - 1) << 16;
    bottom = (self->base.window->height - 1) << 16;
    u_max = (mat->map->width - 1) << 16;
    v_max = (mat->map->height - 1) << 16;

    for (i = 0; i < 4; i++) {
        v[i].sx = i & 1 ? right : 0;
        v[i].sy = i & 2 ? bottom : 0;
        v[i].sz = BACK_DEPTH;
    }
    f[0].v[0] = &v[0];
    f[0].v[1] = &v[1];
    f[0].v[2] = &v[2];
    SetTexCoord(&f[0].uv[0], 0, 0);
    SetTexCoord(&f[0].uv[1], u_max, 0);
    SetTexCoord(&f[0].uv[2], 0, v_max);
    f[1].v[0] = &v[1];
    f[1].v[1] = &v[2];
    f[1].v[2] = &v[3];
    SetTexCoord(&f[1].uv[0], u_max, 0);
    SetTexCoord(&f[1].uv[1], 0, v_max);
    SetTexCoord(&f[1].uv[2], u_max, v_max);
    for (i = 0; i < 2; i++) {
        f[i].material = mat;
        f[i].is_quad = 0;
        self->rasterizer.vtbl->draw_face(&self->rasterizer, &f[i], &self->spans);
    }
}

/* 16614 - the script is wired in here: the camera stays 350 units in front of
 * the origin and object 0 spins around it, all in radians per second */
int CEngine3D_Render(CEffect *effect)
{
    static const Vector origin = { 0, 0, 0 };
    CEngine3D *self = (CEngine3D *)effect;
    Camera *cam;
    Object *obj;
    Matrix view;
    float dt;
    int i;

    dt = CEffect_Elapsed(effect) * SECONDS_PER_TICK;
    cam = SCENE_CAMERA(self, self->camera);
    obj = SCENE_OBJECT(self, 0);
    obj->pos = origin;
    obj->rot.x += (float)(dt * 0.015);
    obj->rot.y += dt;
    obj->rot.z += (float)(dt * 0.001);
    cam->pos.x = 0;
    cam->pos.y = 0;
    cam->pos.z = -350.0f;
    cam->target = origin;
    Matrix_LookAt(&view, &cam->pos, &cam->target);

    self->visible_count = 0;
    for (i = 0; i < self->objects.count; i++)
        CEngine3D_AddObject(self, SCENE_OBJECT(self, i), &view);    /* inlined */
    RadixSort(self->visible_count, self->keys, self->sort_temp);

    SpanBuffer_Clear(&self->spans);
    for (i = 0; i < self->visible_count; i++)
        Rasterizer_DrawFace(&self->rasterizer, self->visible[self->keys[i].index],
                            &self->spans);
    if (self->background)
        CEngine3D_DrawBackground(self);                             /* inlined */
    SpanBuffer_Render(&self->spans, self->base.window);
    return CEffect_Render(effect);
}
