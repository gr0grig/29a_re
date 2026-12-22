/*
 * object3d.c - per object work of the 3D engine, 21980-2224e: projection,
 * back face culling, lighting, frustum; and the sort of the faces, 22f30.
 */
#include <math.h>
#include "engine3d.h"

/* 243b9 - three fistp in the FPU's default mode, round to nearest */
static int Round(float v)
{
    return (int)floor(v + 0.5);
}

static float Dot(const Vector *a, const Vector *b)
{
    return a->x * b->x + a->y * b->y + a->z * b->z;
}

static void Normalize(Vector *v)
{
    float k = (float)(1.0 / sqrt(Dot(v, v)));

    v->x *= k;
    v->y *= k;
    v->z *= k;
}

/* 21980 */
void Face_ComputeNormal(Face *face)
{
    const Vector *p0 = &face->v[0]->pos, *p1 = &face->v[1]->pos, *p2 = &face->v[2]->pos;
    Vector a, b, n;

    a.x = p0->x - p1->x;
    a.y = p0->y - p1->y;
    a.z = p0->z - p1->z;
    b.x = p2->x - p1->x;
    b.y = p2->y - p1->y;
    b.z = p2->z - p1->z;
    n.x = a.z * b.y - a.y * b.z;
    n.y = a.x * b.z - a.z * b.x;
    n.z = a.y * b.x - a.x * b.y;
    Normalize(&n);
    face->normal = n;
}

/* 21af8 - only the vertices of visible faces */
void Object_Project(Object *obj, const Matrix *m, const CWindow *win,
                    float proj_x, float proj_y)
{
    float kx = proj_x * 65536.0f, ky = proj_y * 65536.0f;
    float cx = (float)(win->width / 2 << 16), cy = (float)(win->height / 2 << 16);
    float x, y, z;
    int i;

    for (i = 0; i < obj->vertex_count; i++) {
        Vertex *v = &obj->vertices[i];
        const Vector *p = &v->pos;

        if (!v->refs)
            continue;
        x = p->x * m->m[0][0] + p->y * m->m[1][0] + p->z * m->m[2][0] + m->m[3][0];
        y = p->x * m->m[0][1] + p->y * m->m[1][1] + p->z * m->m[2][1] + m->m[3][1];
        z = p->x * m->m[0][2] + p->y * m->m[1][2] + p->z * m->m[2][2] + m->m[3][2];
        v->sx = Round(x * kx * (1.0f / z) + cx);
        v->sy = Round(y * ky * (1.0f / z) + cy);
        v->sz = Round(z * 65536.0f);
    }
}

/* 21c34 - parallel projection: one direction for the whole object.  The test is
 * written with <= because the model has degenerate faces, whose normal is NaN:
 * they count as visible in the original. */
void Object_BackfaceCull(Object *obj, const Matrix *m, const Vector *view)
{
    Vector dir;
    int i;

    Vector_InverseRotate(&dir, view, m);
    Normalize(&dir);
    for (i = 0; i < obj->face_count; i++) {
        Face *f = &obj->faces[i];

        if (!(Dot(&dir, &f->normal) <= 0)) {
            f->v[0]->refs++;
            f->v[1]->refs++;
            f->v[2]->refs++;
            if (f->is_quad)
                f->v[3]->refs++;
            f->visible = 1;
        } else {
            f->visible = 0;
        }
    }
}

/* 21d48 - adds one directional light to the normals in use; never called */
void Object_Light(Object *obj, const Matrix *m, const Vector *dir)
{
    Vector d;
    float dot;
    int i;

    Vector_InverseRotate(&d, dir, m);
    Normalize(&d);
    for (i = 0; i < obj->normal_count; i++) {
        Normal *n = &obj->normals[i];

        if (!n->refs)
            continue;
        dot = Dot(&d, &n->dir);
        if (dot > 0)
            n->light += (int)(dot * 256.0f);
    }
}

/* 21e38 */
void Object_ResetFlags(Object *obj)
{
    int i;

    for (i = 0; i < obj->vertex_count; i++)
        obj->vertices[i].refs = 0;
    for (i = 0; i < obj->normal_count; i++) {
        obj->normals[i].light = 0;
        obj->normals[i].refs = 0;
    }
}

/* 21e90 */
void Frustum_Set(Frustum *f, const Camera *cam, const CWindow *win, float aspect)
{
    float w = (float)win->width, h = (float)win->height;
    double angle;
    float s, c;

    f->proj_x = w / cam->fov;
    f->proj_y = w / (w / h * cam->fov * aspect);

    /* the four planes use the same angle: the horizontal and vertical fields
     * of view are not told apart (each pair is computed on its own) */
    angle = atan(2.0 / cam->fov) * 2.0;
    s = (float)sin(angle);
    c = (float)cos(angle);
    f->plane[0].world.x = -s;
    f->plane[0].world.y = 0;
    f->plane[0].world.z = c;
    f->plane[1].world.x = s;
    f->plane[1].world.y = 0;
    f->plane[1].world.z = c;
    f->plane[2].world.x = 0;
    f->plane[2].world.y = s;
    f->plane[2].world.z = c;
    f->plane[3].world.x = 0;
    f->plane[3].world.y = -s;
    f->plane[3].world.z = c;
}

/* 21fa8 - marks as visible the faces completely inside; returns if there is
 * any.  Never called.  The original counts them in a variable that it does not
 * initialise. */
int Frustum_CullObject(Frustum *f, Object *obj, const Vector *pos)
{
    int i, k, any = 0;

    for (i = 0; i < 4; i++) {
        f->plane[i].local = f->plane[i].world;
        f->plane[i].distance = Dot(&f->plane[i].world, pos);
    }
    for (i = 0; i < obj->face_count; i++) {
        Face *face = &obj->faces[i];

        for (k = 0; k < 4; k++)
            if (!Frustum_FaceInside(&f->plane[k], face))
                break;
        face->visible = k == 4;
        any += face->visible;
    }
    return any != 0;
}

/* 221f4 */
int Frustum_FaceInside(const ClipPlane *plane, const Face *face)
{
    int i, inside = 0, n = face->is_quad ? 4 : 3;

    for (i = 0; i < n; i++)
        if (Dot(&plane->local, &face->v[i]->pos) < plane->distance)
            inside++;
    return inside == n;
}

/* 22f30 - ascending by z, 4 bits per pass.  temp holds 16 buckets, each of
 * them big enough for SORT_MAX keys. */
void RadixSort(int count, SortKey *keys, SortKey *temp)
{
    u16 used[16];
    SortKey *out;
    int shift, i, b;

    if (!count)
        return;
    for (shift = 0; shift < 16; shift += 4) {
        memset(used, 0, sizeof(used));
        for (i = 0; i < count; i++) {
            b = keys[i].z >> shift & 15;
            temp[b * SORT_MAX + used[b]++] = keys[i];
        }
        out = keys;
        for (b = 0; b < 16; b++) {
            memcpy(out, temp + b * SORT_MAX, used[b] * sizeof(SortKey));
            out += used[b];
        }
    }
}
