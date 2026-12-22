/*
 * matrix.c - 4x4 matrices of floats, 22250-22f2a.  Row vectors: v' = v * M,
 * the translation is in row 3.
 */
#include <math.h>
#include "engine3d.h"

#define HALF_PI 1.5707963705062866f

/* 22250 */
Matrix *Matrix_AddTo(Matrix *self, const Matrix *b)
{
    int i, j;

    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++)
            self->m[i][j] += b->m[i][j];
    return self;
}

/* 22288 */
Matrix *Matrix_SubFrom(Matrix *self, const Matrix *b)
{
    int i, j;

    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++)
            self->m[i][j] -= b->m[i][j];
    return self;
}

/* 222c0 - self = self * b */
Matrix *Matrix_MulBy(Matrix *self, const Matrix *b)
{
    Matrix a = *self;

    Matrix_Mul(self, &a, b);        /* the original has its own copy of the loop */
    return self;
}

/* 22334 */
Matrix *Matrix_ScaleBy(Matrix *self, float k)
{
    int i, j;

    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++)
            self->m[i][j] *= k;
    return self;
}

/* 22370 */
Matrix *Matrix_Identity(Matrix *self)
{
    int i, j;

    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++)
            self->m[i][j] = i == j ? 1.0f : 0.0f;
    return self;
}

/* 223a8 */
Matrix *Matrix_Zero(Matrix *self)
{
    int i, j;

    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++)
            self->m[i][j] = 0;
    return self;
}

/* 223d8 */
Matrix *Matrix_Translation(Matrix *self, const Vector *pos)
{
    Matrix_Identity(self);
    self->m[3][0] = pos->x;
    self->m[3][1] = pos->y;
    self->m[3][2] = pos->z;
    return self;
}

/* 22424 - around z, then x, then y */
Matrix *Matrix_Rotation(Matrix *self, const Vector *angles)
{
    float cx = (float)cos(angles->x), sx = (float)sin(angles->x);
    float cy = (float)cos(angles->y), sy = (float)sin(angles->y);
    float cz = (float)cos(angles->z), sz = (float)sin(angles->z);
    int i;

    self->m[0][0] = cy * cz + sx * sy * sz;
    self->m[0][1] = sz * cx;
    self->m[0][2] = -cz * sy + sx * sz * cy;
    self->m[1][0] = -sz * cy + sx * sy * cz;
    self->m[1][1] = cz * cx;
    self->m[1][2] = sy * sz + sx * cy * cz;
    self->m[2][0] = sy * cx;
    self->m[2][1] = -sx;
    self->m[2][2] = cx * cy;
    for (i = 0; i < 3; i++)
        self->m[i][3] = self->m[3][i] = 0;
    self->m[3][3] = 1.0f;
    return self;
}

/* 22570 */
Matrix *Matrix_Scaling(Matrix *self, const Vector *scale)
{
    Matrix_Identity(self);
    self->m[0][0] = scale->x;
    self->m[1][1] = scale->y;
    self->m[2][2] = scale->z;
    return self;
}

/* 225bc - view matrix: moves pos to the origin and turns target onto +z */
Matrix *Matrix_LookAt(Matrix *self, const Vector *pos, const Vector *target)
{
    Matrix pitch_m, yaw_m, roll_m, turn, all, move;
    Vector dir, angles, back;
    float pitch, yaw, roll = 0;

    dir.x = target->x - pos->x;
    dir.y = target->y - pos->y;
    dir.z = target->z - pos->z;

    pitch = (float)atan2(dir.y, dir.z);
    angles.x = pitch;
    angles.y = 0;
    angles.z = 0;
    Matrix_Rotation(&pitch_m, &angles);
    Vector_Transform(&dir, &pitch_m, &dir);         /* inlined */

    yaw = (float)-atan2(dir.x, dir.z);
    angles.x = 0;
    angles.y = yaw;
    angles.z = 0;
    Matrix_Rotation(&yaw_m, &angles);

    /* undo the flip of the image when looking backwards */
    pitch = (float)fabs(pitch);
    yaw = (float)fabs(yaw);
    if (pitch >= HALF_PI)
        roll = (pitch - HALF_PI) * 2.0f;
    if (yaw >= HALF_PI)
        roll += (yaw - HALF_PI) * 2.0f;
    angles.x = 0;
    angles.y = 0;
    angles.z = roll;
    Matrix_Rotation(&roll_m, &angles);

    back.x = -pos->x;
    back.y = -pos->y;
    back.z = -pos->z;
    Matrix_Translation(&move, &back);
    Matrix_Mul(&turn, &pitch_m, &yaw_m);
    Matrix_Mul(&all, &turn, &roll_m);
    Matrix_Mul(self, &move, &all);
    return self;
}

/* 22a68 - Gauss-Jordan without pivoting; never called */
Matrix *Matrix_Invert(Matrix *self)
{
    Matrix inv;
    int i, j, k;
    float f;

    Matrix_Identity(&inv);
    for (i = 0; i < 4; i++) {
        if (self->m[i][i] != 1.0f) {
            f = 1.0f / self->m[i][i];
            for (k = 0; k < 4; k++) {
                inv.m[i][k] *= f;
                self->m[i][k] *= f;
            }
        }
        for (j = 0; j < 4; j++) {
            if (j == i || self->m[j][i] == 0)
                continue;
            f = self->m[j][i];
            for (k = 0; k < 4; k++) {
                self->m[j][k] -= f * self->m[i][k];
                inv.m[j][k] -= f * inv.m[i][k];
            }
        }
    }
    *self = inv;
    return self;
}

/* 22bec */
void Matrix_Add(Matrix *out, const Matrix *a, const Matrix *b)
{
    Matrix r = *a;

    *out = *Matrix_AddTo(&r, b);
}

/* 22c58 */
void Matrix_Sub(Matrix *out, const Matrix *a, const Matrix *b)
{
    Matrix r = *a;

    *out = *Matrix_SubFrom(&r, b);
}

/* 22cc4 - out may be one of the operands */
void Matrix_Mul(Matrix *out, const Matrix *a, const Matrix *b)
{
    Matrix r;
    int i, j;

    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++)
            r.m[i][j] = a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j]
                      + a->m[i][2] * b->m[2][j] + a->m[i][3] * b->m[3][j];
    *out = r;
}

/* 22d58 - point times matrix.  w is taken as the sum of the last column,
 * without the coordinates: right only because that column is always 0,0,0,1. */
Vector *Vector_Transform(Vector *out, const Matrix *m, const Vector *v)
{
    float k = 1.0f / (m->m[0][3] + m->m[1][3] + m->m[2][3] + m->m[3][3]);
    Vector r;

    r.x = (v->x * m->m[0][0] + v->y * m->m[1][0] + v->z * m->m[2][0] + m->m[3][0]) * k;
    r.y = (v->x * m->m[0][1] + v->y * m->m[1][1] + v->z * m->m[2][1] + m->m[3][1]) * k;
    r.z = (v->x * m->m[0][2] + v->y * m->m[1][2] + v->z * m->m[2][2] + m->m[3][2]) * k;
    *out = r;
    return out;
}

/* 22e00 */
void Matrix_Scale(Matrix *out, const Matrix *a, float k)
{
    Matrix r = *a;

    *out = *Matrix_ScaleBy(&r, k);
}

/* 22e70 - direction times the transposed (= inverse) rotation, with z forced
 * to be positive so that the null vector gives the viewing direction. */
Vector *Vector_InverseRotate(Vector *out, const Vector *v, const Matrix *m)
{
    Vector d = *v;

    if (d.z < 0)
        d.z = -d.z;
    else if (d.z == 0)
        d.z = 1e-12f;
    out->x = d.x * m->m[0][0] + d.y * m->m[0][1] + d.z * m->m[0][2];
    out->y = d.x * m->m[1][0] + d.y * m->m[1][1] + d.z * m->m[1][2];
    out->z = d.x * m->m[2][0] + d.y * m->m[2][1] + d.z * m->m[2][2];
    return out;
}
