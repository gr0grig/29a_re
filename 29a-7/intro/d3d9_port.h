/* d3d9_port.h - Direct3D for the intro.  The original uses Direct3D 8 and two functions of D3DX 8; current
 * SDKs have neither, so this version uses Direct3D 9, which has the same fixed function pipeline. */
#ifndef D3D9_PORT_H
#define D3D9_PORT_H

#include <windows.h>
#include <d3d9.h>

/* display.c; the D3DX functions of the original, left-handed */
void Matrix_PerspectiveFovLH(D3DMATRIX *out, float fovy, float aspect, float zn, float zf);     /* 00405c86 */
void Matrix_LookAtLH(D3DMATRIX *out, const D3DVECTOR *eye, const D3DVECTOR *at, const D3DVECTOR *up);   /* 004073d9 */

#endif
