/*
 * xm_player.c - plays the .XM modules of the intros.  Written for this port in place of MIDAS (issues 1, 2)
 * and MiniFMOD (issues 5, 7); it follows the documented behaviour of FastTracker II.
 */
#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#include <process.h>
#else
#include "../posix/plat.h"
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xm_player.h"

typedef unsigned char u8;

#define MAX_CHANNELS  32
#define MAX_PATTERNS  256
#define KEY_OFF       97

typedef struct Note { u8 note, instrument, volume, effect, param; } Note;

typedef struct Pattern { int rows; Note *note; } Pattern;

typedef struct Sample {
    int    length, loop_start, loop_length;     /* in sample points */
    int    loop;                                /* 0 none, 1 forward, 2 ping-pong */
    int    volume, finetune, panning, relative_note;
    short *data;
} Sample;

typedef struct Envelope {
    int points, sustain, loop_start, loop_end;
    int flags;                                  /* 1 on, 2 sustain, 4 loop */
    int x[12], y[12];
} Envelope;

typedef struct Instrument {
    int      sample_count;
    u8       map[96];
    Envelope volume, panning;
    int      vib_type, vib_sweep, vib_depth, vib_rate;
    int      fadeout;
    Sample  *sample;
} Instrument;

typedef struct Channel {
    const Instrument *ins;
    const Sample     *smp;
    Note   cell;
    int    note;                                /* 0-based, with the relative note */
    int    finetune;
    double period, target, offset;              /* offset: vibrato and arpeggio, for this tick */
    int    volume, tremolo, panning;
    int    key_on, fade;
    int    vol_tick, pan_tick;
    int    vib_pos, vib_speed, vib_depth, vib_wave, trem_pos, trem_speed, trem_depth, trem_wave;
    int    auto_pos, auto_sweep;
    int    porta_speed, up, down, fine_up, fine_down, xfine_up, xfine_down;
    int    slide, fine_vol_up, fine_vol_down, pan_slide, global_slide;
    int    retrig, retrig_vol, retrig_tick, tremor, tremor_pos, tremor_off, sample_offset;
    int    glissando;
    int    loop_row, loop_count;
    /* mixer */
    double pos, step;
    int    direction, active;
    float  left, right, left_to, right_to;
} Channel;

struct XmSong {
    int         length, restart, channels, pattern_count, instrument_count, linear;
    int         start_speed, start_bpm;
    u8          order[256];
    Pattern     pattern[MAX_PATTERNS];
    Instrument *instrument;
    /* state */
    int         loop, ended;
    int         position, row, tick, speed, bpm, global_volume, delay;
    int         jump_position, jump_row;        /* -1: none */
    double      tick_left;                      /* output frames until the next tick */
    Channel     channel[MAX_CHANNELS];
};

/* ------------------------------------------------------------------------ */
/* loading                                                                   */
/* ------------------------------------------------------------------------ */

typedef struct Reader { const u8 *data; int size; } Reader;

static int rd8(const Reader *r, int pos)  { return pos >= 0 && pos < r->size ? r->data[pos] : 0; }
static int rd16(const Reader *r, int pos) { return rd8(r, pos) | rd8(r, pos + 1) << 8; }
static int rd32(const Reader *r, int pos) { return rd16(r, pos) | rd16(r, pos + 2) << 16; }

static void read_envelope(const Reader *r, int points, int count, int sustain, int start, int end, int flags,
                          Envelope *e)
{
    int i;

    e->points = count > 12 ? 12 : count;
    e->sustain = sustain;
    e->loop_start = start;
    e->loop_end = end;
    e->flags = e->points ? flags : 0;
    for (i = 0; i < 12; i++) {
        e->x[i] = rd16(r, points + i * 4);
        e->y[i] = rd16(r, points + i * 4 + 2);
    }
    if (e->sustain >= e->points) e->flags &= ~2;
    if (e->loop_start >= e->points || e->loop_end >= e->points) e->flags &= ~4;
}

static int read_pattern(const Reader *r, int pos, int channels, Pattern *p)
{
    int header = rd32(r, pos), packed = rd16(r, pos + 7), i, n, flags;
    int end;
    Note *c;

    p->rows = rd16(r, pos + 5);
    if (p->rows < 1 || p->rows > 256)
        p->rows = 64;
    p->note = calloc(p->rows * channels, sizeof(Note));
    if (p->note == NULL)
        return -1;
    pos += header;
    end = pos + packed;
    n = p->rows * channels;
    for (i = 0; i < n && pos < end; i++) {
        c = &p->note[i];
        flags = rd8(r, pos);
        if (flags & 0x80) pos++; else flags = 0x1F;
        if (flags & 0x01) c->note = (u8)rd8(r, pos++);
        if (flags & 0x02) c->instrument = (u8)rd8(r, pos++);
        if (flags & 0x04) c->volume = (u8)rd8(r, pos++);
        if (flags & 0x08) c->effect = (u8)rd8(r, pos++);
        if (flags & 0x10) c->param = (u8)rd8(r, pos++);
    }
    return end;
}

static int read_instrument(const Reader *r, int pos, Instrument *ins)
{
    int size = rd32(r, pos), header, i, k, base = pos, bytes, type, value;
    Sample *s;

    ins->sample_count = rd16(r, pos + 27);
    pos += size;
    if (ins->sample_count == 0)
        return pos;
    if (ins->sample_count > 128)
        return -1;
    header = rd32(r, base + 29);
    for (i = 0; i < 96; i++)
        ins->map[i] = (u8)rd8(r, base + 33 + i);
    read_envelope(r, base + 129, rd8(r, base + 225), rd8(r, base + 227), rd8(r, base + 228), rd8(r, base + 229),
                  rd8(r, base + 233), &ins->volume);
    read_envelope(r, base + 177, rd8(r, base + 226), rd8(r, base + 230), rd8(r, base + 231), rd8(r, base + 232),
                  rd8(r, base + 234), &ins->panning);
    ins->vib_type = rd8(r, base + 235);
    ins->vib_sweep = rd8(r, base + 236);
    ins->vib_depth = rd8(r, base + 237);
    ins->vib_rate = rd8(r, base + 238);
    ins->fadeout = rd16(r, base + 239);
    ins->sample = calloc(ins->sample_count, sizeof(Sample));
    if (ins->sample == NULL)
        return -1;

    base = pos;
    pos += header * ins->sample_count;
    for (i = 0; i < ins->sample_count; i++, base += header) {
        s = &ins->sample[i];
        bytes = rd32(r, base);
        s->loop_start = rd32(r, base + 4);
        s->loop_length = rd32(r, base + 8);
        s->volume = rd8(r, base + 12);
        s->finetune = (signed char)rd8(r, base + 13);
        type = rd8(r, base + 14);
        s->panning = rd8(r, base + 15);
        s->relative_note = (signed char)rd8(r, base + 16);
        s->loop = type & 3;
        if (bytes < 0 || bytes > 0x4000000)
            return -1;
        s->length = type & 0x10 ? bytes / 2 : bytes;
        if (type & 0x10) {
            s->loop_start /= 2;
            s->loop_length /= 2;
        }
        if (s->loop_start < 0 || s->loop_start >= s->length || s->loop_length <= 0)
            s->loop = 0;
        else if (s->loop_length > s->length - s->loop_start)
            s->loop_length = s->length - s->loop_start;
        s->data = malloc((s->length + 1) * sizeof(short));
        if (s->data == NULL)
            return -1;
        value = 0;
        for (k = 0; k < s->length; k++) {               /* delta coded */
            if (type & 0x10) {
                value = (short)(value + rd16(r, pos + k * 2));
                s->data[k] = (short)value;
            } else {
                value = (signed char)(value + rd8(r, pos + k));
                s->data[k] = (short)(value * 256);
            }
        }
        s->data[s->length] = 0;
        pos += bytes;
    }
    return pos;
}

XmSong *xm_load(const void *data, int size)
{
    Reader r;
    XmSong *song;
    int pos, i;

    r.data = data;
    r.size = size;
    if (size < 80 || memcmp(data, "Extended Module: ", 17) != 0)
        return NULL;
    song = calloc(1, sizeof *song);
    if (song == NULL)
        return NULL;
    song->length = rd16(&r, 64);
    song->restart = rd16(&r, 66);
    song->channels = rd16(&r, 68);
    song->pattern_count = rd16(&r, 70);
    song->instrument_count = rd16(&r, 72);
    song->linear = rd16(&r, 74) & 1;
    song->start_speed = rd16(&r, 76);
    song->start_bpm = rd16(&r, 78);
    if (song->length < 1 || song->length > 256 || song->channels < 1 || song->channels > MAX_CHANNELS ||
        song->pattern_count > MAX_PATTERNS || song->instrument_count > 256) {
        free(song);
        return NULL;
    }
    for (i = 0; i < 256; i++)
        song->order[i] = (u8)rd8(&r, 80 + i);
    if (song->restart >= song->length)
        song->restart = 0;
    if (song->start_bpm < 32) song->start_bpm = 125;
    if (song->start_speed < 1) song->start_speed = 6;

    song->instrument = calloc(song->instrument_count + 1, sizeof(Instrument));
    pos = song->instrument ? 60 + rd32(&r, 60) : -1;
    for (i = 0; i < song->pattern_count && pos >= 0; i++)
        pos = read_pattern(&r, pos, song->channels, &song->pattern[i]);
    for (i = 0; i < song->instrument_count && pos >= 0; i++)
        pos = read_instrument(&r, pos, &song->instrument[i]);
    if (pos < 0) {
        xm_free(song);
        return NULL;
    }
    xm_rewind(song, 1);
    return song;
}

XmSong *xm_load_file(const char *name)
{
    FILE *f = fopen(name, "rb");
    XmSong *song = NULL;
    void *data;
    long size;

    if (f == NULL)
        return NULL;
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    data = malloc(size > 0 ? size : 1);
    if (data != NULL && fread(data, 1, size, f) == (size_t)size)
        song = xm_load(data, size);
    free(data);
    fclose(f);
    return song;
}

/* ------------------------------------------------------------------------ */
/* playing: pitch and notes                                                  */
/* ------------------------------------------------------------------------ */

static double note_period(const XmSong *s, double note, int finetune)
{
    if (s->linear)
        return 10.0 * 12 * 16 * 4 - note * 16 * 4 - finetune / 2.0;
    return 8.0 * 856 * pow(2.0, (24 - note - finetune / 128.0) / 12.0);     /* C-2 (24): 6848 */
}

static double period_step(const XmSong *s, double period)
{
    double hz;

    if (period < 1)
        period = 1;
    if (s->linear)
        hz = 8363.0 * pow(2.0, (6 * 12 * 16 * 4 - period) / (12 * 16 * 4));
    else
        hz = 8363.0 * 1712.0 / period;
    return hz / XM_RATE;
}

static void clamp(int *v, int low, int high)
{
    if (*v < low) *v = low;
    if (*v > high) *v = high;
}

static void clamp_period(const XmSong *s, Channel *c)
{
    double top = s->linear ? 7680 : 32000;

    if (c->period < 1) c->period = 1;
    if (c->period > top) c->period = top;
}

static void slide_by(int param, int *value, int high)       /* upper digit up, lower digit down */
{
    *value += param >> 4 ? param >> 4 : -(param & 15);
    clamp(value, 0, high);
}

static double wave(int type, int pos)                       /* 64 steps, -1..1 */
{
    pos &= 63;
    switch (type & 3) {
    case 0: return sin(pos * 3.14159265358979 / 32);
    case 1: return 1 - pos / 32.0;
    default: return pos < 32 ? 1 : -1;
    }
}

static void restart_envelopes(Channel *c)
{
    c->key_on = 1;
    c->fade = 65536;
    c->vol_tick = c->pan_tick = 0;
    c->auto_pos = c->auto_sweep = 0;
    c->tremor_pos = 0;
    c->tremor_off = 0;
    if (!(c->vib_wave & 4)) c->vib_pos = 0;
    if (!(c->trem_wave & 4)) c->trem_pos = 0;
}

static void start_sample(Channel *c, int offset)
{
    c->pos = offset;
    c->direction = 1;
    c->active = c->smp != NULL && c->smp->length > offset;
}

static void release_key(Channel *c)
{
    c->key_on = 0;
    if (c->ins == NULL || !(c->ins->volume.flags & 1))
        c->volume = 0;
}

static void trigger(XmSong *s, Channel *c)
{
    const Note *n = &c->cell;
    int porta = n->effect == 3 || n->effect == 5 || n->volume >> 4 == 0xF;
    int note = n->note, index, offset = 0;
    const Instrument *ins;

    if (n->instrument != 0) {
        ins = n->instrument <= s->instrument_count ? &s->instrument[n->instrument - 1] : NULL;
        if (ins != NULL && ins->sample_count == 0)
            ins = NULL;
        if (!porta || c->ins == NULL)
            c->ins = ins;
        if (c->ins == NULL)
            c->active = 0;
    }
    if (note >= 1 && note <= 96 && c->ins != NULL) {
        index = c->ins->map[note - 1];
        if (index < c->ins->sample_count) {
            if (porta && c->active) {
                c->target = note_period(s, note - 1 + c->smp->relative_note, c->smp->finetune);
            } else {
                c->smp = &c->ins->sample[index];
                c->finetune = c->smp->finetune;
                if (n->effect == 0x0E && n->param >> 4 == 5)
                    c->finetune = (n->param & 15) * 16 - 128;
                c->note = note - 1 + c->smp->relative_note;
                c->period = c->target = note_period(s, c->note, c->finetune);
                clamp_period(s, c);
                if (n->effect == 9) {
                    if (n->param) c->sample_offset = n->param * 256;
                    offset = c->sample_offset;
                }
                start_sample(c, offset);
            }
        }
    }
    if (n->instrument != 0 && c->smp != NULL && c->ins != NULL) {
        c->volume = c->smp->volume;
        c->panning = c->smp->panning;
        restart_envelopes(c);
    }
    if (note == KEY_OFF)
        release_key(c);
}

static void do_retrigger(Channel *c)
{
    static const int add[16] = { 0, -1, -2, -4, -8, -16, 0, 0, 0, 1, 2, 4, 8, 16, 0, 0 };

    if (c->retrig <= 0 || ++c->retrig_tick < c->retrig)
        return;
    c->retrig_tick = 0;
    start_sample(c, 0);
    switch (c->retrig_vol) {
    case 6:  c->volume = c->volume * 2 / 3; break;
    case 7:  c->volume /= 2; break;
    case 14: c->volume = c->volume * 3 / 2; break;
    case 15: c->volume *= 2; break;
    default: c->volume += add[c->retrig_vol];
    }
    clamp(&c->volume, 0, 64);
}

/* ------------------------------------------------------------------------ */
/* effects                                                                   */
/* ------------------------------------------------------------------------ */

#define KEEP(memory, value) do { if (value) (memory) = (value); } while (0)

static void row_effects(XmSong *s, Channel *c, int index)
{
    int v = c->cell.volume, x = c->cell.param >> 4, y = c->cell.param & 15, p = c->cell.param;

    switch (v >> 4) {                                       /* volume column */
    case 1: case 2: case 3: case 4: c->volume = v - 0x10; break;
    case 5: c->volume = 64; break;
    case 8: c->volume -= v & 15; break;
    case 9: c->volume += v & 15; break;
    case 0xA: KEEP(c->vib_speed, v & 15); break;
    case 0xB: KEEP(c->vib_depth, v & 15); break;
    case 0xC: c->panning = (v & 15) * 17; break;
    case 0xF: KEEP(c->porta_speed, (v & 15) << 4); break;
    }
    clamp(&c->volume, 0, 64);

    switch (c->cell.effect) {
    case 0x1: KEEP(c->up, p); break;
    case 0x2: KEEP(c->down, p); break;
    case 0x3: KEEP(c->porta_speed, p); break;
    case 0x4:
        KEEP(c->vib_speed, x);
        KEEP(c->vib_depth, y);
        break;
    case 0x5: case 0x6: case 0xA: KEEP(c->slide, p); break;
    case 0x7:
        KEEP(c->trem_speed, x);
        KEEP(c->trem_depth, y);
        break;
    case 0x8: c->panning = p; break;
    case 0xB:
        s->jump_position = p;
        if (s->jump_row < 0) s->jump_row = 0;
        break;
    case 0xC:
        c->volume = p;
        clamp(&c->volume, 0, 64);
        break;
    case 0xD:
        s->jump_row = x * 10 + y;
        if (s->jump_position < 0) s->jump_position = s->position + 1;
        break;
    case 0xE:
        switch (x) {
        case 0x1: KEEP(c->fine_up, y); c->period -= c->fine_up * 4; break;
        case 0x2: KEEP(c->fine_down, y); c->period += c->fine_down * 4; break;
        case 0x3: c->glissando = y; break;
        case 0x4: c->vib_wave = y; break;
        case 0x6:
            if (y == 0) {
                c->loop_row = s->row;
            } else if (c->loop_count == 0 || --c->loop_count > 0) {
                if (c->loop_count == 0)
                    c->loop_count = y;
                s->jump_position = s->position;
                s->jump_row = c->loop_row;
            }
            break;
        case 0x7: c->trem_wave = y; break;
        case 0x8: c->panning = y * 17; break;
        case 0x9:
            c->retrig = y;
            c->retrig_vol = 0;
            c->retrig_tick = 0;
            break;
        case 0xA: KEEP(c->fine_vol_up, y); c->volume += c->fine_vol_up; clamp(&c->volume, 0, 64); break;
        case 0xB: KEEP(c->fine_vol_down, y); c->volume -= c->fine_vol_down; clamp(&c->volume, 0, 64); break;
        case 0xE: s->delay = y; break;
        }
        break;
    case 0xF:
        if (p >= 32) s->bpm = p;
        else if (p > 0) s->speed = p;
        break;
    case 0x10:                                              /* G */
        s->global_volume = p;
        clamp(&s->global_volume, 0, 64);
        break;
    case 0x11: KEEP(c->global_slide, p); break;             /* H */
    case 0x15:                                              /* L */
        c->vol_tick = c->pan_tick = p;
        break;
    case 0x19: KEEP(c->pan_slide, p); break;                /* P */
    case 0x1B:                                              /* R */
        KEEP(c->retrig, y);
        KEEP(c->retrig_vol, x);
        break;
    case 0x1D: KEEP(c->tremor, p); break;                   /* T */
    case 0x21:                                              /* X */
        if (x == 1) { KEEP(c->xfine_up, y); c->period -= c->xfine_up; }
        if (x == 2) { KEEP(c->xfine_down, y); c->period += c->xfine_down; }
        break;
    }
    clamp_period(s, c);
    (void)index;
}

static void tone_portamento(const XmSong *s, Channel *c)
{
    double step = c->porta_speed * 4;

    if (c->period < c->target) {
        c->period += step;
        if (c->period > c->target) c->period = c->target;
    } else {
        c->period -= step;
        if (c->period < c->target) c->period = c->target;
    }
    if (c->glissando && s->linear)
        c->offset += floor(c->period / 64 + 0.5) * 64 - c->period;
}

static void vibrato(Channel *c, int advance)
{
    c->offset += wave(c->vib_wave, c->vib_pos) * c->vib_depth * 8;
    if (advance)
        c->vib_pos += c->vib_speed;
}

static void tick_effects(XmSong *s, Channel *c)
{
    int v = c->cell.volume, x = c->cell.param >> 4, y = c->cell.param & 15, k;

    switch (v >> 4) {
    case 6: c->volume -= v & 15; clamp(&c->volume, 0, 64); break;
    case 7: c->volume += v & 15; clamp(&c->volume, 0, 64); break;
    case 0xB: vibrato(c, 1); break;
    case 0xD: c->panning -= v & 15; clamp(&c->panning, 0, 255); break;
    case 0xE: c->panning += v & 15; clamp(&c->panning, 0, 255); break;
    case 0xF: tone_portamento(s, c); break;
    }

    switch (c->cell.effect) {
    case 0x0:
        k = s->tick % 3;
        if (c->cell.param && k)
            c->offset += note_period(s, c->note + (k == 1 ? x : y), c->finetune)
                       - note_period(s, c->note, c->finetune);
        break;
    case 0x1: c->period -= c->up * 4; break;
    case 0x2: c->period += c->down * 4; break;
    case 0x3: tone_portamento(s, c); break;
    case 0x4: vibrato(c, 1); break;
    case 0x5: tone_portamento(s, c); slide_by(c->slide, &c->volume, 64); break;
    case 0x6: vibrato(c, 1); slide_by(c->slide, &c->volume, 64); break;
    case 0x7:
        c->tremolo = (int)(wave(c->trem_wave, c->trem_pos) * c->trem_depth * 4);
        c->trem_pos += c->trem_speed;
        break;
    case 0xA: slide_by(c->slide, &c->volume, 64); break;
    case 0xE:
        if (x == 9) do_retrigger(c);
        if (x == 0xC && s->tick == y) c->volume = 0;
        if (x == 0xD && s->tick == y) {
            trigger(s, c);
            if (v >= 0x10 && v <= 0x50) c->volume = v - 0x10;
        }
        break;
    case 0x11: slide_by(c->global_slide, &s->global_volume, 64); break;
    case 0x14: if (s->tick == c->cell.param) release_key(c); break;     /* K */
    case 0x19: slide_by(c->pan_slide, &c->panning, 255); break;
    case 0x1B: do_retrigger(c); break;
    case 0x1D:
        if (++c->tremor_pos > (c->tremor_off ? c->tremor & 15 : c->tremor >> 4)) {
            c->tremor_pos = 0;
            c->tremor_off ^= 1;
        }
        break;
    }
    clamp_period(s, c);
}

/* ------------------------------------------------------------------------ */
/* envelopes and the tick                                                    */
/* ------------------------------------------------------------------------ */

static double envelope_value(const Envelope *e, int tick)   /* 0..1 */
{
    int i;

    for (i = 0; i < e->points - 1; i++)
        if (tick < e->x[i + 1]) {
            if (e->x[i + 1] == e->x[i])
                break;
            return (e->y[i] + (double)(e->y[i + 1] - e->y[i]) * (tick - e->x[i]) / (e->x[i + 1] - e->x[i])) / 64;
        }
    return e->y[i] / 64.0;
}

static void advance_envelope(const Envelope *e, int *tick, int key_on)
{
    if ((e->flags & 2) && key_on && *tick == e->x[e->sustain])
        return;
    ++*tick;
    if ((e->flags & 4) && *tick >= e->x[e->loop_end])
        *tick = e->x[e->loop_start];
    else if (*tick > e->x[e->points - 1])
        *tick = e->x[e->points - 1];
}

static void update_channel(XmSong *s, Channel *c)
{
    double volume, pan, period, auto_depth = 0;
    int v;

    if (c->ins == NULL || c->smp == NULL || !c->active) {
        c->left_to = c->right_to = 0;
        return;
    }
    v = c->volume + c->tremolo;
    clamp(&v, 0, 64);
    volume = v / 64.0 * s->global_volume / 64.0 * c->fade / 65536.0;
    if (c->tremor_off)
        volume = 0;
    if (c->ins->volume.flags & 1) {
        volume *= envelope_value(&c->ins->volume, c->vol_tick);
        advance_envelope(&c->ins->volume, &c->vol_tick, c->key_on);
    }
    pan = c->panning;
    if (c->ins->panning.flags & 1) {
        pan += (envelope_value(&c->ins->panning, c->pan_tick) * 64 - 32) * (128 - fabs(pan - 128)) / 32;
        advance_envelope(&c->ins->panning, &c->pan_tick, c->key_on);
    }
    pan = pan < 0 ? 0 : pan > 255 ? 255 : pan;
    if (!c->key_on) {
        c->fade -= c->ins->fadeout * 2;
        if (c->fade < 0) c->fade = 0;
    }
    if (c->ins->vib_depth) {
        auto_depth = c->ins->vib_depth;
        if (c->ins->vib_sweep > c->auto_sweep)
            auto_depth = auto_depth * c->auto_sweep / c->ins->vib_sweep;
        if (c->key_on)
            c->auto_sweep++;
        switch (c->ins->vib_type) {
        case 0: auto_depth *= sin(c->auto_pos * 3.14159265358979 / 128); break;
        case 1: auto_depth *= (c->auto_pos & 255) < 128 ? 1 : -1; break;
        case 2: auto_depth *= ((c->auto_pos + 128) & 255) / 128.0 - 1; break;
        case 3: auto_depth *= 1 - ((c->auto_pos + 128) & 255) / 128.0; break;
        }
        c->auto_pos += c->ins->vib_rate;
    }
    period = c->period + c->offset + auto_depth;
    c->step = period_step(s, period);
    c->left_to = (float)(volume * sqrt((255 - pan) / 255));
    c->right_to = (float)(volume * sqrt(pan / 255));
}

/* Patterns that the file does not hold are empty ones of 64 rows. */
static int rows_at(const XmSong *s, int position)
{
    int p = s->order[position];

    return p < s->pattern_count ? s->pattern[p].rows : 64;
}

static void next_row(XmSong *s)
{
    int pos = s->position, row = s->row + 1;

    if (s->jump_position >= 0) {
        if (s->jump_position <= pos && !(s->jump_position == pos && s->jump_row <= s->row) && !s->loop)
            s->ended = 1;                       /* a jump back is how many songs loop */
        else if (s->jump_position < pos && !s->loop)
            s->ended = 1;
        pos = s->jump_position;
        row = s->jump_row;
    } else if (row >= rows_at(s, pos)) {
        pos++;
        row = 0;
    }
    if (pos >= s->length) {
        pos = s->restart;
        if (!s->loop)
            s->ended = 1;
    }
    if (pos != s->position) {
        int i;

        for (i = 0; i < s->channels; i++)
            s->channel[i].loop_row = s->channel[i].loop_count = 0;
    }
    if (row >= rows_at(s, pos))
        row = 0;
    s->position = pos;
    s->row = row;
    s->jump_position = s->jump_row = -1;
}

static void do_tick(XmSong *s)
{
    static const Note empty;
    const Pattern *p;
    Channel *c;
    int i;

    for (i = 0; i < s->channels; i++) {
        s->channel[i].offset = 0;
        s->channel[i].tremolo = 0;
    }
    if (s->tick == 0) {
        p = s->order[s->position] < s->pattern_count ? &s->pattern[s->order[s->position]] : NULL;
        for (i = 0; i < s->channels; i++) {
            c = &s->channel[i];
            c->cell = p != NULL && s->row < p->rows ? p->note[s->row * s->channels + i] : empty;
            if (!(c->cell.effect == 0xE && c->cell.param >> 4 == 0xD && (c->cell.param & 15)))
                trigger(s, c);
            row_effects(s, c, i);
        }
    } else {
        for (i = 0; i < s->channels; i++)
            tick_effects(s, &s->channel[i]);
    }
    for (i = 0; i < s->channels; i++)
        update_channel(s, &s->channel[i]);
    if (++s->tick >= s->speed * (s->delay + 1)) {
        s->tick = 0;
        s->delay = 0;
        next_row(s);
    }
}

/* ------------------------------------------------------------------------ */
/* mixer                                                                     */
/* ------------------------------------------------------------------------ */

static void mix_channel(Channel *c, float *out, int frames)
{
    const Sample *s = c->smp;
    const float ramp = 1.0f / 128;                          /* 3 ms: no clicks */
    int i, k, next, end;
    double f;
    float v;

    if (s == NULL || !c->active)
        return;
    end = s->loop ? s->loop_start + s->loop_length : s->length;
    for (i = 0; i < frames; i++) {
        k = (int)c->pos;
        next = k + 1;
        if (next >= end)
            next = s->loop == 1 ? s->loop_start : s->loop == 2 ? end - 1 : k;
        f = c->pos - k;
        v = (float)(s->data[k] + (s->data[next] - s->data[k]) * f);
        if (c->left < c->left_to) { c->left += ramp; if (c->left > c->left_to) c->left = c->left_to; }
        else if (c->left > c->left_to) { c->left -= ramp; if (c->left < c->left_to) c->left = c->left_to; }
        if (c->right < c->right_to) { c->right += ramp; if (c->right > c->right_to) c->right = c->right_to; }
        else if (c->right > c->right_to) { c->right -= ramp; if (c->right < c->right_to) c->right = c->right_to; }
        out[i * 2] += v * c->left;
        out[i * 2 + 1] += v * c->right;

        c->pos += c->step * c->direction;
        if (c->direction > 0 && c->pos >= end) {
            if (s->loop == 1) {
                c->pos = s->loop_start + fmod(c->pos - s->loop_start, s->loop_length);
            } else if (s->loop == 2) {
                c->pos = 2.0 * end - c->pos - 1e-6;
                c->direction = -1;
                if (c->pos < s->loop_start) c->pos = s->loop_start;
            } else {
                c->active = 0;
                return;
            }
        } else if (c->direction < 0 && c->pos < s->loop_start) {
            c->pos = 2.0 * s->loop_start - c->pos;
            c->direction = 1;
            if (c->pos >= end) c->pos = s->loop_start;
        }
    }
}

void xm_rewind(XmSong *s, int loop)
{
    int i;

    memset(s->channel, 0, sizeof s->channel);
    for (i = 0; i < s->channels; i++) {
        s->channel[i].panning = 128;
        s->channel[i].direction = 1;
        s->channel[i].fade = 65536;
        s->channel[i].period = s->channel[i].target = 4608;
    }
    s->loop = loop;
    s->ended = 0;
    s->position = s->row = s->tick = s->delay = 0;
    s->jump_position = s->jump_row = -1;
    s->speed = s->start_speed;
    s->bpm = s->start_bpm;
    s->global_volume = 64;
    s->tick_left = 0;
}

int xm_render(XmSong *s, short *out, int frames)
{
    float buffer[512 * 2];
    float v, gain;
    int done = 0, n, i;

    gain = 1.6f / (float)sqrt(s->channels < 4 ? 4 : s->channels);
    while (done < frames) {
        if (s->tick_left < 1) {
            if (s->ended)
                break;
            do_tick(s);
            s->tick_left += XM_RATE * 2.5 / s->bpm;
        }
        n = frames - done;
        if (n > 512) n = 512;
        if (n > (int)s->tick_left) n = (int)s->tick_left;
        memset(buffer, 0, n * 2 * sizeof(float));
        for (i = 0; i < s->channels; i++)
            mix_channel(&s->channel[i], buffer, n);
        for (i = 0; i < n * 2; i++) {
            v = buffer[i] * gain;
            *out++ = (short)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
        s->tick_left -= n;
        done += n;
    }
    return done;
}

/* ------------------------------------------------------------------------ */
/* output                                                                    */
/* ------------------------------------------------------------------------ */

#ifdef _WIN32
#define BUFFERS       4
#define BUFFER_FRAMES 1024                                  /* 4 x 23 ms */

static HWAVEOUT device;
static HANDLE   device_event, player;
static volatile int stopping;
static WAVEHDR  header[BUFFERS];
static short    samples[BUFFERS][BUFFER_FRAMES * 2];

static unsigned __stdcall player_thread(void *param)
{
    XmSong *song = param;
    int i, n, playing = 1;

    while (!stopping && playing) {
        for (i = 0; i < BUFFERS; i++) {
            if (header[i].dwFlags & WHDR_INQUEUE)
                continue;
            n = xm_render(song, samples[i], BUFFER_FRAMES);
            if (n < BUFFER_FRAMES)
                memset(samples[i] + n * 2, 0, (BUFFER_FRAMES - n) * 2 * sizeof(short));
            if (n == 0) {
                playing = 0;
                break;
            }
            waveOutWrite(device, &header[i], sizeof header[i]);
        }
        WaitForSingleObject(device_event, 100);
    }
    return 0;
}

void xm_stop(void)
{
    int i;

    if (device == NULL)
        return;
    stopping = 1;
    SetEvent(device_event);
    WaitForSingleObject(player, INFINITE);
    CloseHandle(player);
    waveOutReset(device);
    for (i = 0; i < BUFFERS; i++)
        waveOutUnprepareHeader(device, &header[i], sizeof header[i]);
    waveOutClose(device);
    CloseHandle(device_event);
    device = NULL;
}

int xm_play(XmSong *song, int loop)
{
    WAVEFORMATEX format;
    int i;

    xm_stop();
    if (song == NULL)
        return 0;
    xm_rewind(song, loop);
    ZeroMemory(&format, sizeof format);
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 2;
    format.nSamplesPerSec = XM_RATE;
    format.wBitsPerSample = 16;
    format.nBlockAlign = 4;
    format.nAvgBytesPerSec = XM_RATE * 4;
    device_event = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (waveOutOpen(&device, WAVE_MAPPER, &format, (DWORD_PTR)device_event, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        CloseHandle(device_event);
        device = NULL;
        return 0;
    }
    for (i = 0; i < BUFFERS; i++) {
        ZeroMemory(&header[i], sizeof header[i]);
        header[i].lpData = (LPSTR)samples[i];
        header[i].dwBufferLength = sizeof samples[i];
        waveOutPrepareHeader(device, &header[i], sizeof header[i]);
    }
    stopping = 0;
    player = (HANDLE)_beginthreadex(NULL, 0, player_thread, song, 0, NULL);
    return player != NULL;
}

#else  /* SDL */

static XmSong *playing;

static void music_source(void *user, int *mix, int frames)
{
    short part[512 * 2];
    int i, n;

    while (frames > 0) {
        n = xm_render(user, part, frames > 512 ? 512 : frames);
        if (n == 0)
            break;
        for (i = 0; i < n * 2; i++)
            *mix++ += part[i];
        frames -= n;
    }
}

void xm_stop(void)
{
    if (playing != NULL)
        plat_sound(PLAT_MUSIC, NULL, NULL);
    playing = NULL;
}

int xm_play(XmSong *song, int loop)
{
    xm_stop();
    if (song == NULL)
        return 0;
    xm_rewind(song, loop);
    if (!plat_sound(PLAT_MUSIC, music_source, song))
        return 0;
    playing = song;
    return 1;
}
#endif

void xm_free(XmSong *s)
{
    int i, k;

    if (s == NULL)
        return;
    for (i = 0; i < MAX_PATTERNS; i++)
        free(s->pattern[i].note);
    for (i = 0; s->instrument != NULL && i < s->instrument_count; i++) {
        for (k = 0; s->instrument[i].sample != NULL && k < s->instrument[i].sample_count; k++)
            free(s->instrument[i].sample[k].data);
        free(s->instrument[i].sample);
    }
    free(s->instrument);
    free(s);
}
