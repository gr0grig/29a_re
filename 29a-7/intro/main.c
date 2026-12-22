/* main.c - 29A issue #7 intro (Direct3D 9, 640x480 in a window; /f: full screen).
 *
 * Two camera flights.   The first goes along the solid letters "29A#7", rises above them and dives
 * down through them; when the camera gets below y = 0 the second model is loaded, a room with
 * desk, computer, TV and bed, lit by four candles.  The names of the group fade in and out on
 * top.  The program ends after the second flight (2687 frames, about 45 seconds) or when the
 * window is closed; ESC ends it too, in the original no key does. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "intro.h"
#include "resource.h"

#define CAMERA_KEYS  8
#define CAMERA_STEP  0.0049f        /* 205 frames from key to key */
#define NOISE_SIZE   512

typedef struct CameraKey { D3DVECTOR eye, target; } CameraKey;

Engine    *g_engine;
Timer      g_timer;
Display   *g_display;
Particles *g_particles;
Window    *g_window;
Lights    *g_lights;
D3DVECTOR  g_camera_eye = { 0.0f, 20.0f, 0.0f };
D3DVECTOR  g_camera_target;

/* Free camera speed, set by the keys; nothing reads it any more. */
static float g_move_x;      /* 00418e20 */
static float g_move_y;      /* 00418e24 */
static float g_move_z;      /* 00418e28 */

/* 00402924: cubic interpolation between b (t = 0) and c (t = 1) */
static float interpolate(float a, float b, float c, float d, float t)
{
    float  p     = (float)((d - (double)c) - (a - (double)b));
    double cubic = pow(t, 3.0) * p;
    double quad  = ((float)(a - (double)b) - (double)p) * pow(t, 2.0);

    return (float)(b + (((double)c - a) * t + (cubic + quad)));
}

/* 00403873: SPACE appends the camera position to a file; this is how the key tables in WinMain
 * were made */
static LRESULT Window_HandleMessage(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    FILE *f;

    switch (msg) {
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case WM_KEYDOWN:
        switch (wparam) {
        case VK_ESCAPE:
            DestroyWindow(hwnd);
            return 0;
        case VK_SPACE:
            f = fopen("cam.h", "a");            /* c:\cam.h in the original */
            if (f == NULL)
                break;
            fprintf(f, "%ff,%ff,%ff,%ff,%ff,%ff,\n",
                    g_camera_eye.x, g_camera_eye.y, g_camera_eye.z,
                    g_camera_target.x, g_camera_target.y, g_camera_target.z);
            fclose(f);
            Sleep(500);
            break;
        case 'A': g_move_x = -0.1f; break;
        case 'D': g_move_x =  0.1f; break;
        case 'Q': g_move_y =  0.1f; break;
        case 'Z': g_move_y = -0.1f; break;
        case 'W': g_move_z =  0.1f; break;
        case 'S': g_move_z = -0.1f; break;
        }
        break;
    case WM_KEYUP:
        switch (wparam) {
        case 'A': case 'D': g_move_x = 0.0f; break;
        case 'Q': case 'Z': g_move_y = 0.0f; break;
        case 'W': case 'S': g_move_z = 0.0f; break;
        }
        break;
    }
    return DefWindowProcA(hwnd, msg, wparam, lparam);
}

/* 004039ec: static thunk to the method above */
static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    return Window_HandleMessage(hwnd, msg, wparam, lparam);
}

/* One flame particle above a candle, every other frame on average (inline, four times, in the
 * original). */
static void burn_candle(float x, float y, float z)
{
    Particle p;

    if (rand() % 2 != 0)
        return;
    memset(&p, 0, sizeof p);
    p.pos.x     = x;
    p.pos.y     = y;
    p.pos.z     = z;
    p.vel.y     = (float)(rand() % 5 * (1.0f / 260) + 0.015f);
    p.color     = (D3DCOLOR)(0xff00 + rand() % 256) << 8;   /* red to yellow */
    p.intensity = 1.0f;
    p.flags     = PF_ALIVE | PF_FADE;
    p.life      = 0;
    p.fade      = (float)(rand() % 1024 * (1.0 / 1024) * 0.01f + 0.03f);
    Particles_Add(g_particles, &p);
}

/* 00402a7b */
int WINAPI WinMain(HINSTANCE instance, HINSTANCE prev, LPSTR cmdline, int show)
{
    static const CameraKey path[2][CAMERA_KEYS] = {
        {   /* scene 1: the letters */
            { { -38.599983f,  6.799956f,  1.4f      }, { -39.57818f,   5.866622f,  1.19232f  } },
            { { -17.70003f,   6.799956f,  0.4f      }, { -16.700214f,  6.399956f,  0.380798f } },
            { {  30.600082f,  6.799956f,  0.4f      }, {  29.786667f,  3.966622f,  0.981684f } },
            { {  -3.099997f, 46.89982f,   0.1f      }, {  -2.31667f,  43.916485f,  0.721609f } },
            { {  -0.499998f, 90.69915f,  -4.999998f }, {  -0.27202f,  85.06582f,  -4.026331f } },
            { {  -0.599998f, 95.19908f,  -6.499996f }, {  -0.779027f, 89.56575f,  -5.516152f } },
            { {   1.400002f,  3.699959f, -6.699996f }, {   0.818968f, -2.000041f, -5.886117f } },
            { {   1.400002f,  1.69996f,  -6.699996f }, {   0.818968f, -4.00004f,  -5.886117f } }
        },
        {   /* scene 2: the room */
            { { -9.700001f,  8.699957f, -45.39988f  }, { -8.719464f, 10.516623f, -45.203545f } },
            { { -9.700001f,  8.699957f, -45.39988f  }, { -8.725795f,  8.38329f,  -45.174217f } },
            { { -8.799997f, 27.100027f, -16.600025f }, { -8.741627f, 26.683361f, -17.59832f  } },
            { { -8.799997f, 30.000038f, -10.700003f }, { -7.817546f, 29.633371f, -10.513483f } },
            { { -8.799997f, 30.000038f,  -3.799997f }, { -8.796827f, 29.500038f,  -2.800002f } },
            { { -8.799997f, 30.000038f,  -0.899998f }, { -7.818446f, 28.916704f,  -1.091197f } },
            { { 21.500046f, 21.200005f,  -2.499998f }, { 22.489927f, 20.833338f,  -2.6419f   } },
            { { 21.500046f, 21.200005f,  -2.499998f }, { 22.489927f, 20.833338f,  -2.6419f   } }
        }
    };
    const CameraKey *k0, *k1, *k2, *k3;
    IDirect3DDevice9 *dev;
    D3DLOCKED_RECT rect;
    DWORD *row;
    POINT cursor;
    float t = 0.0f;
    int   key = 0, scene = 0;
    int   x, y, r, g, b;

    (void)instance; (void)prev; (void)show;
    SetProcessDPIAware();

    g_display   = Display_Create();
    g_lights    = Lights_Create();
    g_engine    = Engine_Create();
    g_particles = Particles_Create();
    g_window    = Window_Create("klasse_x", WindowProc);
    Display_SetWindow(g_display, Window_Open(g_window, "29a#7 intro", 640, 480));
    Display_Init(g_display, (BYTE)(strstr(cmdline, "/f") != NULL));
    ShowCursor(FALSE);

    if (Engine_Init(g_engine) && Display_IsReady(g_display)) {
        Engine_LoadModel(g_engine, IDR_MODEL_1);

        dev = g_engine->device;
        dev->lpVtbl->CreateTexture(dev, NOISE_SIZE, NOISE_SIZE, 1, 0, D3DFMT_A8R8G8B8,
                                   D3DPOOL_MANAGED, &g_engine->noise_tex, NULL);
        g_engine->noise_tex->lpVtbl->LockRect(g_engine->noise_tex, 0, &rect, NULL, 0);
        row = (DWORD *)rect.pBits;
        for (y = 0; y < NOISE_SIZE; y++, row += rect.Pitch / 4) {
            for (x = 0; x < NOISE_SIZE; x++) {
                r = rand() % 256;
                g = rand() % 256;
                b = rand() % 256;
                row[x] = D3DCOLOR_XRGB(r, g, b);
            }
        }
        g_engine->noise_tex->lpVtbl->UnlockRect(g_engine->noise_tex, 0);
        LoadTextureResource(IDR_TEX_SCENE, &g_engine->scene_tex);
        LoadTextureResource(IDR_TEX_TITLES, &g_engine->titles_tex);

        /* show the first picture for three seconds, then start music and flight */
        Engine_RenderFrame(g_engine);
        Sleep(3000);
        Song_Start();
        GetCursorPos(&cursor);

        while (Window_PumpMessage() != -1) {
            if (g_camera_eye.y < 0.0f && scene == 0) {
                scene = 1;
                Engine_LoadModel(g_engine, IDR_MODEL_2);
                key = 0;
                t = 0.0f;
            }
            if (t < 1.0f) {
                t += CAMERA_STEP;
                k0 = &path[scene][key > 0 ? key - 1 : 0];
                k1 = &path[scene][key];
                k2 = &path[scene][key + 1 < CAMERA_KEYS ? key + 1 : CAMERA_KEYS - 1];
                k3 = &path[scene][key + 2 < CAMERA_KEYS ? key + 2 : CAMERA_KEYS - 1];
#define CURVE(field) interpolate(k0->field, k1->field, k2->field, k3->field, t)
                g_camera_eye.x    = CURVE(eye.x);
                g_camera_eye.y    = CURVE(eye.y);
                g_camera_eye.z    = CURVE(eye.z);
                g_camera_target.x = CURVE(target.x);
                g_camera_target.y = CURVE(target.y);
                g_camera_target.z = CURVE(target.z);
#undef CURVE
            } else {
                t = 0.0f;
                if (++key == CAMERA_KEYS - 1)
                    break;
            }
            Display_SetCamera(g_display, &g_camera_eye, &g_camera_target);
            if (scene != 0)
                Lights_Update(g_lights);
            Engine_RenderFrame(g_engine);

            /* same positions as the lights, a little lower.  In scene 1 rand() is still called. */
            if (scene != 0) {
                burn_candle(23.9f, 12.0f, 17.0f);
                burn_candle(21.7f, 11.9f, -12.0f);
                burn_candle(0.4f, 17.8f, 28.1f);
                burn_candle(20.6f, 9.2f, -35.8f);
            } else {
                rand(); rand(); rand(); rand();
            }
        }
    } else {
        MessageBoxA(NULL, "something went wrong. your videocard isn't supported. or your videocard "
                          "doesn't support this intro...", "oops!", MB_OK);
    }

    if (g_particles != NULL)
        Particles_Destroy(g_particles);
    if (g_window != NULL)
        Window_Destroy(g_window);
    if (g_engine != NULL)
        Engine_Destroy(g_engine);
    if (g_lights != NULL)
        Lights_Destroy(g_lights);
    if (g_display != NULL)
        Display_Destroy(g_display);
    Mem_Report();
    return 0;
}
