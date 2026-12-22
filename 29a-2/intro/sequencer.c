/*
 * sequencer.c - CSequencer (17440-17679), an effect that draws nothing but
 * animates one parameter of another effect, and CBaseSeq (23de0-2409e), the
 * position inside a list of time intervals.
 */
#include "exo.h"

static const char *const s_sequencer_errors[] = { "Not enought mem!" };     /* 53874 */

static const CEffectVtbl s_sequencer_vtbl = { CSequencer_Render, CSequencer_Command };

/* --- CBaseSeq -------------------------------------------------------------- */

/* 23de0 */
CBaseSeq *CBaseSeq_Construct(CBaseSeq *self)
{
    static const char *const errors[] = {                   /* 54148 */
        "Insuficient memory!", "Invalid sequence initialization!"
    };

    CError_Construct(&self->base, "CBaseSeq", errors);
    self->times = NULL;
    return self;
}

/* 23e10 */
void CBaseSeq_Destruct(CBaseSeq *self)
{
    if (self->times)
        free(self->times);
    self->count = 0;
}

/* 23e30 - loop 0..2, mode 0..1; only loop 0 and 1 with mode 0 do anything */
int CBaseSeq_Init(CBaseSeq *self, int loop, int mode)
{
    if (self->times) {
        free(self->times);
        self->count = 0;
    }
    if (loop >= 3 || loop < 0 || mode >= 2 || mode < 0) {
        self->base.error = 1;
        return 0;
    }
    self->times = (float *)malloc(SEQ_MAX_KEYS * sizeof(float));
    if (!self->times) {
        self->base.error = 0;
        return 0;
    }
    self->count = 0;
    self->loop = loop;
    self->mode = mode;
    return 1;
}

/* 23ea0 - never called */
void CBaseSeq_Free(CBaseSeq *self)
{
    if (self->times)
        free(self->times);
    self->count = 0;
}

/* 23ebc */
int CBaseSeq_AddKey(CBaseSeq *self, float time)
{
    if (!self->times || self->count >= SEQ_MAX_KEYS) {
        self->base.error = 1;
        return 0;
    }
    self->times[self->count] = time;
    self->index = 0;
    self->elapsed = 0;
    self->count++;
    return 1;
}

/* 23f0c - moves dt seconds on; returns the interval, the one after it and the
 * position between them.  Past the end of a track that does not loop, both are
 * the last key and self->index is left alone. */
int CBaseSeq_Advance(CBaseSeq *self, float dt, int *from, int *to, float *t)
{
    int i;

    if (!self->times)
        return 0;
    i = self->index;
    self->elapsed += dt;
    /* The original compares times[i] before it checks i: with i == count that
     * is one element past the list, harmless because i is checked next. */
    while (self->elapsed > self->times[i] && i < self->count) {
        self->elapsed -= self->times[i];
        i++;
    }

    switch (self->loop) {
    case 0:
        if (i == self->count) {
            *to = self->count - 1;
            *from = self->count - 1;
            *t = 1.0f;
            return 1;
        }
        self->index = i;
        *t = (self->times[i] - (self->times[i] - self->elapsed)) / self->times[i];
        *from = i;
        *to = i == self->count - 1 ? self->count - 1 : i + 1;
        return 1;

    case 1:
        while (i == self->count) {
            /* wrapped: start again with what is left */
            if (self->elapsed > self->times[i - 1])
                self->elapsed -= self->times[i - 1];
            i = 0;
            while (self->elapsed > self->times[i] && i < self->count) {
                self->elapsed -= self->times[i];
                i++;
            }
        }
        self->index = i;
        *from = i;
        *t = (self->times[i] - (self->times[i] - self->elapsed)) / self->times[i];
        *to = i == self->count - 1 ? 0 : i + 1;
        return 1;
    }
    return 1;
}

/* --- CSequencer ------------------------------------------------------------ */

/* 17440 */
CSequencer *CSequencer_Construct(CSequencer *self, CWindow *win, int start, int end)
{
    CEffect_Construct(&self->base, win, start, end);
    CError_Construct(&self->err, "CSequencer", s_sequencer_errors);
    CBaseSeq_Construct(&self->seq);
    self->track = NULL;
    self->base.vtbl = &s_sequencer_vtbl;
    return self;
}

/* 17484 */
void CSequencer_Destruct(CEffect *effect)
{
    CSequencer *self = (CSequencer *)effect;

    CBaseSeq_Destruct(&self->seq);
    CEffect_Destruct(effect);
}

/* 174b4 */
int CSequencer_Command(CEffect *effect, int cmd, void *p1, void *p2, int p3)
{
    CSequencer *self = (CSequencer *)effect;
    const SeqDef *def = (const SeqDef *)p1;
    const SeqKey *key;
    float previous;

    (void)p3;
    if (cmd != CMD_SEQ_DEFINE)
        return CEffect_Command(effect, cmd, p1, p2, 0);

    if (!def || !CBaseSeq_Init(&self->seq, def->loop, 0) || !def->track)
        return 0;
    if ((int)(intptr_t)p2 == 0) {
        /* the times are the lengths of the intervals */
        for (key = def->track; key->time != -1.0f; key++)
            if (!CBaseSeq_AddKey(&self->seq, key->time))
                return 0;
    } else if ((int)(intptr_t)p2 == 1) {
        /* the times are absolute; not used by the intro */
        previous = def->track->time;
        for (key = def->track + 1; key->time != -1.0f; key++) {
            if (!CBaseSeq_AddKey(&self->seq, key->time - previous))
                return 0;
            previous += key->time;      /* sic: should be = key->time */
        }
    } else {
        return 0;
    }
    if (!def->effect)
        return 0;
    self->def = *def;
    self->track = def->track;
    CEffect_ResetTime(effect);
    return 1;
}

/* 175e4 */
int CSequencer_Render(CEffect *effect)
{
    CSequencer *self = (CSequencer *)effect;
    SeqValue value;
    int from, to;
    CEffect *target;

    if (self->track) {
        CBaseSeq_Advance(&self->seq, CEffect_Elapsed(effect) * SECONDS_PER_TICK,
                         &from, &to, &value.t);
        value.from = self->track[from].value;
        value.to = self->track[to].value;
        value.param = self->def.param;
        target = (CEffect *)self->def.effect;
        if (!target->vtbl->command(target, CMD_SEQUENCE, &value, NULL, 0))
            return 0;
    }
    return CEffect_Render(effect);
}
