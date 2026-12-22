/*
 * effect.c - CEffect, the base class of everything that is drawn or that
 * drives something in time (119f0-11aff), and CEngine, the scheduler
 * (17320-1743d).
 */
#include "exo.h"

static const CEffectVtbl s_effect_vtbl = { CEffect_Render, CEffect_Command };  /* 52f48 */

/* 119f0 */
CEffect *CEffect_Construct(CEffect *self, CWindow *win, int start, int end)
{
    self->vtbl = &s_effect_vtbl;
    self->end = end;
    self->window = win;
    self->start = start;
    if (win)
        CWindow_Attach(win, self);
    return self;
}

/* 11a18 */
void CEffect_Destruct(CEffect *self)
{
    self->vtbl = &s_effect_vtbl;
    if (self->window)
        CWindow_Detach(self->window, self);
}

/* 11a50 */
int CEffect_Command(CEffect *self, int cmd, void *p1, void *p2, int p3)
{
    switch (cmd) {
    case CMD_START_NOW:
        self->start = Timer_Now();
        if (p1)
            self->end = (int)(intptr_t)p1;
        return 1;
    case CMD_STOP_NOW:
        self->end = Timer_Now();
        return 1;
    case CMD_RESET:
        self->last = Timer_Now();
        return 1;
    case CMD_SEQUENCE:
        return 1;
    case CMD_SET_START:
        self->start = (int)(intptr_t)p1;
        return 1;
    case CMD_SET_END:
        self->end = (int)(intptr_t)p1;
        return 1;
    }
    return 0;
}

/* 11ab8 - clock units since the last call */
int CEffect_Elapsed(CEffect *self)
{
    int now = Timer_Now();
    int elapsed = now - self->last;

    self->last = now;
    return elapsed;
}

/* 11ad0 */
void CEffect_ResetTime(CEffect *self)
{
    self->last = Timer_Now();
}

/* 11ae0 - end of every Render: tell the window this effect is done */
int CEffect_Render(CEffect *self)
{
    if (self->window)
        return CWindow_Present(self->window, self);
    return 1;
}

/* ------------------------------------------------------------------------ */

/* 17320 */
CEngine *CEngine_Construct(CEngine *self)
{
    int i;

    self->unused = 0;
    for (i = 0; i < MAX_EFFECTS; i++)
        self->effects[i] = NULL;
    return self;
}

/* 17348 - renders the active effects in the order they were added and
 * returns how many there were; 0 ends the show */
int CEngine_Frame(CEngine *self)
{
    int i, now, active = 0;

    for (i = 0; i < MAX_EFFECTS; i++) {
        CEffect *e = self->effects[i];

        now = Timer_Now();
        if (e && now >= e->start && now <= e->end) {
            active++;
            e->vtbl->render(e);
        }
    }
    CVideo_EndFrame(g_video);
    return active;
}

/* 17390 */
void CEngine_Clear(CEngine *self)
{
    int i;

    for (i = 0; i < MAX_EFFECTS; i++)
        self->effects[i] = NULL;
}

/* 173a8 */
int CEngine_Add(CEngine *self, CEffect *effect)
{
    int i;

    for (i = 0; i < MAX_EFFECTS; i++)
        if (!self->effects[i]) {
            self->effects[i] = effect;
            return 1;
        }
    return 0;
}

/* 173c8 - destroy only runs the base class destructor (it is not virtual), so
 * tables owned by the derived class are leaked */
int CEngine_Remove(CEngine *self, CEffect *effect, int destroy)
{
    int i;

    for (i = 0; i < MAX_EFFECTS; i++)
        if (self->effects[i] == effect) {
            if (destroy && effect) {
                CEffect_Destruct(effect);
                free(effect);
            }
            self->effects[i] = NULL;
            return 1;
        }
    return 0;
}

/* 17410 - zero the clock */
void CEngine_Start(CEngine *self)
{
    int i;

    Timer_Reset();
    for (i = 0; i < MAX_EFFECTS; i++)
        if (self->effects[i])
            CEffect_ResetTime(self->effects[i]);
}
