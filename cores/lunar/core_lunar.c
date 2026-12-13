/* SPDX-License-Identifier: MIT */
/* Lunar Modulator (ip2k, MIT: github.com/ip2k/lunar-modulator) as an FM-1 Vita core: its whole application, the
 * one its browser simulator runs (sim/web/src: the stock-style screen, HOME/FX/GLO/ARP/SEQ/RACK/MATRIX pages,
 * popups, the sequencer, modulation), with its engines: FM6 on msfa (the stock FM-1's FM core, DX7 voices and
 * SysEx), Macro and Macro Heavy (Plaits), Shapes (Braids), Six-Op FM, Drums, Sophie and some thirty effects.
 * Built with its GPL switch off (FM1_GPL_MODS=0): nothing GPL is in it.
 *
 * What this file adds is the host's side, as sim/web/src/fm1_web.c is the browser's:
 *   - the panel's events come from the UI thread; they wait in a queue that render() empties (the app is not
 *     thread-safe, and here it lives on the audio thread only);
 *   - render() runs the app 64 frames at a time and redraws its screen up to 30 times a second;
 *   - the state is the app's own project file (binary, not deflated), snapshotted on the audio thread a couple
 *     of seconds after the last touch; state_get hands over the last snapshot;
 *   - .syx files (DX7 voices and banks) put in ux0:data/fm1vita/lunar/ load into FM6's user bank at start. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "fw.h"
#include "fm1_app.h"
#include "fm1_app_state.h"

#define RATE 44100u
#define BLOCK 64u

static fm1_app_t app;
static void knobs_read(void);

/* ---- the panel's events: a single-producer (UI), single-consumer (audio) ring */
enum { EV_KEY, EV_BUTTON, EV_ENC };
static struct { uint8_t kind, id; int16_t v; } evq[256];
static uint32_t ev_w, ev_r;
static uint32_t ev_dropped;

static void push(int kind, int id, int v)
{
    uint32_t w = __atomic_load_n(&ev_w, __ATOMIC_RELAXED), r = __atomic_load_n(&ev_r, __ATOMIC_ACQUIRE);
    if (w - r >= 256u) { ev_dropped++; return; }
    evq[w & 255u].kind = (uint8_t)kind;
    evq[w & 255u].id = (uint8_t)id;
    evq[w & 255u].v = (int16_t)v;
    __atomic_store_n(&ev_w, w + 1u, __ATOMIC_RELEASE);
}

/* our encoder order (fw.h: SELECT, ALGORITHM, KNOB1..4, PRESETS) -> the app's (SELECT, PRESETS, ALGORITHM, KNOB1..4) */
static const uint8_t ENC_MAP[FW_ENCODERS] = {FM1_ENC_SELECT, FM1_ENC_ALGORITHM, FM1_ENC_KNOB1, FM1_ENC_KNOB2,
                                             FM1_ENC_KNOB3, FM1_ENC_KNOB4, FM1_ENC_PRESETS};

static void l_key(uint32_t k, int down) { if (k < FW_KEYS) push(EV_KEY, (int)k, down); }
static void l_button(uint32_t b, int down) { if (b < FW_BUTTONS) push(EV_BUTTON, (int)b, down); }
static void l_enc(uint32_t e, int32_t d) { if (e < FW_ENCODERS && d) push(EV_ENC, ENC_MAP[e], d > 127 ? 127 : d < -127 ? -127 : d); }

/* ---- the screen and the LEDs, as the UI thread reads them */
static uint16_t fb[FW_SCREEN * FW_SCREEN];
static uint32_t fb_seq;
static uint64_t leds;

/* ---- the state: the project, snapshotted on the audio thread */
#define SNAP_MAX FM1_STATE_CAP_PROJECT
static uint8_t snap[2][SNAP_MAX];
static uint32_t snap_n[2];
static int snap_pub = -1;                       /* the buffer published (-1: none yet) */
static uint32_t snap_seq;                       /* bumped around a publish (odd: being changed) */
static uint32_t dirty_at, dirty, frames_total;  /* (in frames) */
static uint8_t *put_buf;
static uint32_t put_n, put_cap;
static int put_over;

static void put(void *ctx, const char *b, size_t n)
{
    (void)ctx;
    if (put_n + n > put_cap) { put_over = 1; return; }
    memcpy(put_buf + put_n, b, n);
    put_n += (uint32_t)n;
}

static void snapshot(void)
{
    fm1_state_report_t rep;
    int i = snap_pub == 0 ? 1 : 0;
    put_buf = snap[i]; put_n = 0; put_cap = SNAP_MAX; put_over = 0;
    memset(&rep, 0, sizeof rep);
    if (!fm1_app_state_save(&app, 1u /* project */, 0, 2 /* binary, not deflated */, put, 0, &rep) || put_over) return;
    snap_n[i] = put_n;
    __atomic_fetch_add(&snap_seq, 1u, __ATOMIC_ACQ_REL);
    __atomic_store_n(&snap_pub, i, __ATOMIC_RELEASE);
    __atomic_fetch_add(&snap_seq, 1u, __ATOMIC_ACQ_REL);
}

/* ---- the host's side */
static void l_init(void)
{
    __atomic_store_n(&ev_w, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&ev_r, 0u, __ATOMIC_RELEASE);
    fm1_app_init(&app, (float)RATE);
    fm1_app_default_chain(&app);
    fm1_app_master(&app, 1.0f, 0);              /* (the host's MASTER is the volume) */
    snap_pub = -1; dirty = 0; frames_total = 0;
    knobs_read();
    fb_seq = 0;
}

static void apply_events(void)
{
    uint32_t r = __atomic_load_n(&ev_r, __ATOMIC_RELAXED), w = __atomic_load_n(&ev_w, __ATOMIC_ACQUIRE);
    if (r == w) return;
    for (; r != w; r++) {
        int id = evq[r & 255u].id, v = evq[r & 255u].v;
        switch (evq[r & 255u].kind) {
        case EV_KEY: fm1_app_key(&app, id, v, 100); break;
        case EV_BUTTON: fm1_app_button(&app, id, v); break;
        default: fm1_app_encoder(&app, id, v); break;
        }
    }
    __atomic_store_n(&ev_r, r, __ATOMIC_RELEASE);
    dirty = 1;
    dirty_at = frames_total;
}

static uint32_t since_draw;

static void l_render(float *l, float *r, uint32_t n)
{
    uint32_t done = 0, i, k;
    while (done < n) {
        uint32_t m = n - done > BLOCK ? BLOCK : n - done;
        const float *out;
        apply_events();                         /* (between blocks, as the app wants them) */
        out = fm1_app_render(&app, m);
        for (i = 0; i < m; i++) { l[done + i] = out[2 * i]; r[done + i] = out[2 * i + 1]; }
        done += m;
    }
    frames_total += n;

    since_draw += n;
    if (since_draw >= RATE / 30u) {             /* the screen, up to 30 times a second */
        since_draw = 0;
        if (fm1_app_draw(&app, 0) > 0 || fb_seq == 0) {
            const uint16_t *px = app.tft.px;
            for (i = 0; i < FW_SCREEN * FW_SCREEN; i++) fb[i] = (uint16_t)(px[i] >> 8 | px[i] << 8);
            __atomic_fetch_add(&fb_seq, 1u, __ATOMIC_RELEASE);
        }
        {
            uint64_t m = 0;
            for (k = 0; k < FM1_APP_KEYS; k++) if (app.led[k]) m |= (uint64_t)1 << FW_LED_KEY(k);
            for (k = 0; k < FM1_APP_BUTTONS; k++) if (app.led[FM1_APP_KEYS + k]) m |= (uint64_t)1 << k;
            __atomic_store_n(&leds, m, __ATOMIC_RELAXED);
        }
        knobs_read();                           /* (the knobs as the app has them now) */
    }
    /* the project, two seconds after the last touch (or the first time) */
    if ((dirty && frames_total - dirty_at > RATE * 2u) || snap_pub < 0) { snapshot(); dirty = 0; }
}

/* ---- what each encoder turns now, and where it stands: read from the app on the audio thread after each
 * redraw, published under a seqlock for the UI thread (our order: SELECT, ALGORITHM, KNOB1..4, PRESETS) */
typedef struct { char name[24], text[24]; int32_t level; uint8_t lock; } knob_t;
static knob_t knobs[2][FW_ENCODERS];
static int knobs_pub;
static uint32_t knobs_seq;

static void fmt_value(const fm1_param_t *p, float v, char *out, size_t cap)
{
    static const char *const UNIT[] = {"", " st", " ms", " Hz", "%", "\xb0", " dB"};
    if (p->type == FM1_PARAM_ENUM && p->enum_names) {
        int i = (int)(v - p->min + 0.5f), n = (int)(p->max - p->min + 1.5f);
        snprintf(out, cap, "%s", i >= 0 && i < n ? p->enum_names[i] : "?");
        return;
    }
    {
        float a = v < 0 ? -v : v;
        const char *u = p->unit < sizeof UNIT / sizeof UNIT[0] ? UNIT[p->unit] : "";
        if (p->unit == FM1_UNIT_DEG) u = "";
        if (p->unit == FM1_UNIT_HZ && a >= 1000.0f) snprintf(out, cap, "%.1fk", (double)(v / 1000.0f));
        else if (p->max - p->min > 20.0f || a >= 100.0f) snprintf(out, cap, "%d%s", (int)(v + (v < 0 ? -0.5f : 0.5f)), u);
        else snprintf(out, cap, "%.2f%s", (double)v, u);
    }
}

static void knob_param(knob_t *k, const fm1_param_t *p, float v)
{
    float pos = fm1_param_pos(p, v);
    snprintf(k->name, sizeof k->name, "%s", p->name);
    fmt_value(p, v, k->text, sizeof k->text);
    k->level = (int32_t)((pos < 0 ? 0 : pos > 1 ? 1 : pos) * 32767.0f);
}

static void knobs_read(void)
{
    knob_t *k = knobs[knobs_pub == 0 ? 1 : 0];
    int kind[4], unit[4], index[4], i, su = fm1_app_sound_unit(app.sound);
    const fm1_app_unit_t *snd = su >= 0 && su < FM1_APP_UNITS ? &app.unit[su] : 0;
    memset(k, 0, sizeof knobs[0]);
    for (i = 0; i < FW_ENCODERS; i++) k[i].level = -1;
    /* KNOB1..4: what the page's knobs turn (fm1_app_knobs) */
    fm1_app_knobs(&app, kind, unit, index);
    for (i = 0; i < 4; i++) {
        knob_t *o = &k[2 + i];
        if (kind[i] == 1 && unit[i] >= 0 && unit[i] < FM1_APP_UNITS && app.unit[unit[i]].e
            && index[i] >= 0 && index[i] < app.unit[unit[i]].e->n_params)
            knob_param(o, &app.unit[unit[i]].e->params[index[i]], app.unit[unit[i]].value[index[i]]);
        else if (kind[i] == 2) {
            float lv = fm1_app_unit_level(&app, unit[i]);
            snprintf(o->name, sizeof o->name, "Level %d", unit[i] + 1);
            snprintf(o->text, sizeof o->text, "%d%%", (int)(lv + 0.5f));
            o->level = (int32_t)(lv / 100.0f * 32767.0f);
        } else if (kind[i] == 3) {
            const fm1_engine_t *m = fm1_app_mfx_engine(&app, unit[i]);
            if (m && index[i] >= 0 && index[i] < m->n_params)
                knob_param(o, &m->params[index[i]], fm1_app_arp_get_param(&app, unit[i], index[i]));
        } else if (kind[i] == 4) {
            snprintf(o->name, sizeof o->name, "Mod");
        }
    }
    /* PRESETS: the sound's engine; ALGORITHM: its first list parameter (its model, shape or patch);
     * SELECT: the page (HOME's sound page, or the mode's) */
    if (snd && snd->e) {
        const fm1_engine_t *e = snd->e;
        int j;
        snprintf(k[6].name, sizeof k[6].name, "Engine");
        snprintf(k[6].text, sizeof k[6].text, "%s", e->name);
        if (fm1_engine_count > 1) k[6].level = (int32_t)((int64_t)snd->index * 32767 / (int64_t)(fm1_engine_count - 1));
        if (k[6].level > 32767) k[6].level = 32767;
        for (j = 0; j < e->n_params; j++)
            if (e->params[j].type == FM1_PARAM_ENUM) { knob_param(&k[1], &e->params[j], snd->value[j]); break; }
    }
    snprintf(k[0].name, sizeof k[0].name, "Page");
    snprintf(k[0].text, sizeof k[0].text, "%d", app.page + 1);
    k[0].level = (int32_t)((app.page & 7) * 32767 / 7);
    __atomic_fetch_add(&knobs_seq, 1u, __ATOMIC_ACQ_REL);
    __atomic_store_n(&knobs_pub, knobs_pub == 0 ? 1 : 0, __ATOMIC_RELEASE);
    __atomic_fetch_add(&knobs_seq, 1u, __ATOMIC_ACQ_REL);
}

/* the UI thread's copy (a seqlock: never a torn name) */
static knob_t knob_ui[FW_ENCODERS];
static const knob_t *knob_get(uint32_t e)
{
    int tries;
    if (e >= FW_ENCODERS) return 0;
    for (tries = 0; tries < 4; tries++) {
        uint32_t s0 = __atomic_load_n(&knobs_seq, __ATOMIC_ACQUIRE);
        if (s0 & 1u) continue;
        knob_ui[e] = knobs[__atomic_load_n(&knobs_pub, __ATOMIC_ACQUIRE)][e];
        if (__atomic_load_n(&knobs_seq, __ATOMIC_ACQUIRE) == s0) break;
    }
    return &knob_ui[e];
}

static const uint16_t *l_screen(uint32_t *seq) { *seq = __atomic_load_n(&fb_seq, __ATOMIC_ACQUIRE); return fb; }
static uint64_t l_leds(void) { return __atomic_load_n(&leds, __ATOMIC_RELAXED); }
static const char *l_enc_name(uint32_t e) { const knob_t *k = knob_get(e); return k ? k->name : ""; }
static int32_t l_enc_level(uint32_t e, int *lock) { const knob_t *k = knob_get(e); *lock = k && k->lock; return k ? k->level : -1; }
static const char *l_enc_text(uint32_t e) { const knob_t *k = knob_get(e); return k ? k->text : ""; }

static uint32_t l_state_get(void *buf, uint32_t cap)
{
    uint32_t s0, n;
    int i, tries = 0;
    do {                                        /* (a seqlock: a copy not torn by a publish) */
        s0 = __atomic_load_n(&snap_seq, __ATOMIC_ACQUIRE);
        i = __atomic_load_n(&snap_pub, __ATOMIC_ACQUIRE);
        if (i < 0 || (s0 & 1u)) continue;
        n = snap_n[i];
        if (n > cap) return 0;
        memcpy(buf, snap[i], n);
        if (__atomic_load_n(&snap_seq, __ATOMIC_ACQUIRE) == s0) return n;
    } while (++tries < 8);
    return 0;
}

static int l_state_set(const void *buf, uint32_t n)
{
    fm1_app_load_opts_t o;
    fm1_app_state_report_t rep;
    fm1_app_state_mem_t m;
    m.b = (const uint8_t *)buf;
    m.n = n;
    fm1_app_load_opts_init(&o);
    o.kind = 0;                                 /* (the file's own) */
    o.flags = FM1_APP_LOAD_WITHOUT | FM1_APP_LOAD_QUIET;   /* what doesn't fit is left out; no banner */
    memset(&rep, 0, sizeof rep);
    if (!fm1_app_state_load(&app, fm1_app_state_mem_read, &m, n, &o, &rep)) return -1;
    snapshot();
    return 0;
}

/* .syx files: DX7 voices and 32-voice banks into FM6's user bank */
static int l_import(const char *name, const void *data, uint32_t n)
{
    fm1_dx7_sysex_result_t res;
    uint32_t len = 0;
    (void)name;
    while (name[len]) len++;
    if (len < 4 || (name[len - 1] | 32) != 'x' || (name[len - 2] | 32) != 'y' || (name[len - 3] | 32) != 's') return -1;
    memset(&res, 0, sizeof res);
    return fm1_app_dx7_load(&app, (const uint8_t *)data, n, &res) > 0 ? 0 : -1;
}

#ifdef LUNAR_GPL                                /* built with Lunar's GPL switch on: a plugin of its own */
#define LUNAR_SYM fw_core_lunargpl
#define LUNAR_ID "lunargpl"
#define LUNAR_NAME "Lunar Modulator GPL"
#define LUNAR_LICENCE "GPL-3.0 (+ MIT, Apache-2.0)"
#define LUNAR_ABOUT "Lunar plus its GPL engines: Acid Bass (303), Comet Kit (909), Crater Kit (808), Drawbar, Trio."
#else
#define LUNAR_SYM fw_core_lunar
#define LUNAR_ID "lunar"
#define LUNAR_NAME "Lunar Modulator"
#define LUNAR_LICENCE "MIT (+ Apache-2.0, BSD)"
#define LUNAR_ABOUT "FM6 (the stock FM core, DX7 SysEx), Plaits, Braids, drums, 30 effects, ARP, SEQ."
#endif
const fw_core_t LUNAR_SYM = {
    LUNAR_ID, LUNAR_NAME, "ip2k", LUNAR_LICENCE, LUNAR_ABOUT,
    RATE, SNAP_MAX,
    {0, 0, 0, "SHIFT", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    l_init, l_render, l_button, l_key, l_enc, l_screen, l_leds, l_enc_name, l_enc_level, l_state_get, l_state_set,
    l_import, l_enc_text,
};
