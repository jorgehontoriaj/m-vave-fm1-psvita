/* SPDX-License-Identifier: MIT */
/* A Felucca-family firmware (Felucca by Leo Kuroshita, Hügelton Instruments, and its forks: SLOOP, X0X, Hortator,
 * Skiff ...) as an FM-1 Vita core, through the firmware's own browser build: its web/emu/<name>_web.c compiles
 * the firmware's sources against a simulated FM-1 (the device clock driven by the audio asked for, the panel by
 * label, the screen, a 1 MiB NOR flash). Nothing of the firmware changes; this file is its host, as the
 * browser's worklet is. The firmwares are GPL-3.0: each is built as a plugin of its own (build.sh plugins).
 *
 * Compiled with FE_WEB (the web file, as an include path string), FE_ID, FE_NAME, FE_AUTHOR, FE_LICENCE,
 * FE_ABOUT. The whole firmware is in this one translation unit, as in its browser build.
 *
 *   - render() runs the device: web_render(n) asks the firmware's audio interrupt and main loop for n frames;
 *   - the panel's events from the UI thread wait in a queue that render() applies (the firmware is not
 *     thread-safe: it lives on the audio thread);
 *   - the state is the flash's contents, run-length packed (mostly erased, 0xFF), snapshotted on the audio
 *     thread when the firmware has written it;
 *   - the knobs: what the firmware draws on its four knob cards (fe_knobs.h, a hook in its UI when there is one). */
#include <stdint.h>
#include <string.h>
#include "fw.h"

#ifndef FE_WEB
#error "FE_WEB: the firmware's web/emu/<name>_web.c"
#endif
#include FE_WEB

/* the two shapes of the browser build: Felucca's (a NOR flash image; web_screen) and X0X's (saved objects,
 * web_store; web_fb), FE_STORE */
#ifdef FE_STORE
#define FE_SCREEN_PX() web_fb()
#define FE_DRAWS() web_blits()
#define FE_WRITES() web_store_writes()
#define FE_MASTER 4096u
#define SNAP_MAX (8u + (uint32_t)OBJ_NOBJ * (8u + (uint32_t)PLAT_STORE_MAX))
#else
#define FE_SCREEN_PX() web_screen()
#define FE_DRAWS() web_screen_draws()
#define FE_WRITES() web_flash_writes_count()
#define FE_MASTER 1023u
#define SNAP_MAX (sizeof nor + 4096u)
#endif

#define FE_CAT2(a, b) a##b
#define FE_CAT(a, b) FE_CAT2(a, b)
#define FE_STR2(x) #x
#define FE_STR(x) FE_STR2(x)

/* ---- the panel's events: UI thread -> audio thread */
enum { EV_KEYS, EV_BUTTONS, EV_ENC };
static struct { uint8_t kind, id; int16_t v; uint32_t mask; } feq[256];
static uint32_t feq_w, feq_r;
static uint32_t ui_keys, ui_btns;               /* (the UI thread's own view, as masks) */

static void fe_push(int kind, int id, int v, uint32_t mask)
{
    uint32_t w = __atomic_load_n(&feq_w, __ATOMIC_RELAXED), r = __atomic_load_n(&feq_r, __ATOMIC_ACQUIRE);
    if (w - r >= 256u) return;
    feq[w & 255u].kind = (uint8_t)kind; feq[w & 255u].id = (uint8_t)id;
    feq[w & 255u].v = (int16_t)v; feq[w & 255u].mask = mask;
    __atomic_store_n(&feq_w, w + 1u, __ATOMIC_RELEASE);
}
static void fe_key(uint32_t k, int down)
{
    if (k >= 27u) return;
    ui_keys = down ? ui_keys | 1u << k : ui_keys & ~(1u << k);
    fe_push(EV_KEYS, 0, 0, ui_keys);
}
static void fe_button(uint32_t b, int down)     /* ours (OCT-, OCT+, FX ...) -> the firmware's labels (B_FX .. B_OCTUP) */
{
    uint32_t bit;
    if (b >= 14u) return;
    bit = 1u << (b == 0 ? 12u : b == 1 ? 13u : b - 2u);
    ui_btns = down ? ui_btns | bit : ui_btns & ~bit;
    fe_push(EV_BUTTONS, 0, 0, ui_btns);
}
static void fe_enc(uint32_t e, int32_t d)       /* ours (SELECT, ALGORITHM, KNOB1..4, PRESETS) -> its roles */
{
    static const uint8_t MAP[7] = {0 /* SELECT */, 1 /* ALGO */, 3, 4, 5, 6 /* K1..K4 */, 2 /* PRESET */};
    if (e < 7u && d) fe_push(EV_ENC, MAP[e], d > 127 ? 127 : d < -127 ? -127 : d, 0);
}
static void fe_apply(void)
{
    uint32_t r = __atomic_load_n(&feq_r, __ATOMIC_RELAXED), w = __atomic_load_n(&feq_w, __ATOMIC_ACQUIRE);
    for (; r != w; r++) {
        switch (feq[r & 255u].kind) {
        case EV_KEYS: web_keys(feq[r & 255u].mask); break;
        case EV_BUTTONS: web_buttons(feq[r & 255u].mask); break;
        default: web_enc(feq[r & 255u].id, feq[r & 255u].v); break;
        }
    }
    __atomic_store_n(&feq_r, r, __ATOMIC_RELEASE);
}

/* ---- the screen and the LEDs, for the UI thread */
static uint16_t fe_fb[240 * 240];
static uint32_t fe_fb_seq, fe_draws_seen;
static uint64_t fe_leds;

/* ---- the state. Felucca's: the flash, run-length packed (u32 magic, then runs: u32 count of 0xFF, u32 count of
 * bytes, the bytes; to the end of the flash). X0X's: its saved objects (u32 magic, then each: u32 object, u32
 * length, the bytes). */
#define FE_MAGIC 0x31464546u                    /* "FEF1" */
#define FE_MAGIC_STORE 0x31534546u              /* "FES1" */
static uint8_t fe_snap[2][SNAP_MAX];
static uint32_t fe_snap_n[2], fe_snap_seq, fe_writes_seen;
static int fe_snap_pub = -1;
#ifdef FE_STORE
static uint32_t pack(uint8_t *out, uint32_t cap)
{
    uint32_t n = 4, o;
    memcpy(out, &(uint32_t){FE_MAGIC_STORE}, 4);
    for (o = 0; o < web_nobj(); o++) {
        int len = web_store_len(o);
        uint32_t l = (uint32_t)len;
        if (len < 0) continue;
        if (n + 8u + l > cap) return 0;
        memcpy(out + n, &o, 4); memcpy(out + n + 4, &l, 4);
        memcpy(out + n + 8, web_store(o), l);
        n += 8u + l;
    }
    return n;
}
static int unpack(const uint8_t *in, uint32_t n)
{
    uint32_t at = 4, m, o;
    if (n < 4u) return -1;
    memcpy(&m, in, 4);
    if (m != FE_MAGIC_STORE) return -1;
    for (o = 0; o < web_nobj(); o++) web_store_set_len(o, -1);
    while (at + 8u <= n) {
        uint32_t l;
        memcpy(&o, in + at, 4); memcpy(&l, in + at + 4, 4);
        at += 8u;
        if (o >= web_nobj() || l > web_store_max() || l > n - at) return -1;
        memcpy(web_store(o), in + at, l);
        web_store_set_len(o, (int)l);
        at += l;
    }
    return 0;
}
#else
static uint32_t pack(uint8_t *out, uint32_t cap)
{
    uint32_t i = 0, n = 4, total = sizeof nor;
    memcpy(out, &(uint32_t){FE_MAGIC}, 4);
    while (i < total) {
        uint32_t ff = 0, lit = 0, j;
        while (i + ff < total && nor[i + ff] == 0xFFu) ff++;
        j = i + ff;
        while (j + lit < total && !(nor[j + lit] == 0xFFu && j + lit + 8u < total && !memcmp(nor + j + lit, "\xFF\xFF\xFF\xFF\xFF\xFF\xFF\xFF", 8)))
            lit++;
        if (n + 8u + lit > cap) return 0;
        memcpy(out + n, &ff, 4); memcpy(out + n + 4, &lit, 4);
        memcpy(out + n + 8, nor + j, lit);
        n += 8u + lit;
        i = j + lit;
    }
    return n;
}
static int unpack(const uint8_t *in, uint32_t n)
{
    uint32_t at = 4, i = 0, m;
    if (n < 4u) return -1;
    memcpy(&m, in, 4);
    if (m != FE_MAGIC) return -1;
    memset(nor, 0xFF, sizeof nor);
    while (at + 8u <= n) {
        uint32_t ff, lit;
        memcpy(&ff, in + at, 4); memcpy(&lit, in + at + 4, 4);
        at += 8u;
        if (ff > sizeof nor - i || lit > sizeof nor - i - ff || lit > n - at) return -1;
        i += ff;
        memcpy(nor + i, in + at, lit);
        i += lit; at += lit;
    }
    return 0;
}
#endif
static void fe_snapshot(void)
{
    int k = fe_snap_pub == 0 ? 1 : 0;
    uint32_t n = pack(fe_snap[k], SNAP_MAX);
    if (!n) return;
    fe_snap_n[k] = n;
    __atomic_fetch_add(&fe_snap_seq, 1u, __ATOMIC_ACQ_REL);
    __atomic_store_n(&fe_snap_pub, k, __ATOMIC_RELEASE);
    __atomic_fetch_add(&fe_snap_seq, 1u, __ATOMIC_ACQ_REL);
}

/* ---- the knobs: what the firmware's UI shows on its four knob cards (fe_knob_hook, if its build has one) */
typedef struct { char name[24], text[24]; int32_t level; } fe_knob_t;
static fe_knob_t fe_knobs[2][7], fe_knob_ui[7];
static int fe_knobs_pub;
static uint32_t fe_knobs_seq;
/* the four cards as the firmware last drew them (FE_CARD in its draw code: tools/fe_patch.py), audio thread only */
static fe_knob_t fe_cap[4];
static void fe_copy(char *d, const char *s, int n)
{
    int i = 0;
    if (s)
        for (; s[i] && i < n - 1; i++)
            d[i] = (s[i] >= 'a' && s[i] <= 'z') ? (char)(s[i] - 32) : s[i];   /* (the panel's font: capitals) */
    d[i] = 0;
}
void fe_card_clear(void)
{
    int i;
    for (i = 0; i < 4; i++) { fe_cap[i].name[0] = fe_cap[i].text[0] = 0; fe_cap[i].level = -1; }
}
void fe_card(int32_t slot, const char *label, const char *val, const char *unit, int32_t ratio)
{
    fe_knob_t *k;
    int n;
    if (slot < 0 || slot > 3)
        return;
    k = &fe_cap[slot];
    fe_copy(k->name, label, (int)sizeof k->name);
    fe_copy(k->text, val, (int)sizeof k->text);
    n = 0;
    while (k->text[n]) n++;
    if (unit && unit[0] && n && n < (int)sizeof k->text - 2) {
        k->text[n] = ' ';
        fe_copy(k->text + n + 1, unit, (int)sizeof k->text - n - 1);
    }
    k->level = !label || !label[0] || ratio < 0 ? -1 : (ratio > 1000 ? 32767 : ratio * 32767 / 1000);
}
/* the footer as last drawn (FE_FOOT, Felucca / Skiff / MAKU): the engine, the sound, the page */
static char fe_eng[16], fe_snd[16], fe_page[16];
void fe_foot(const char *engine, const char *sound, const char *page)
{
    fe_copy(fe_eng, engine, (int)sizeof fe_eng);
    fe_copy(fe_snd, sound, (int)sizeof fe_snd);
    fe_copy(fe_page, page, (int)sizeof fe_page);
}
#ifdef FE_KNOBS
#include FE_KNOBS                               /* defines fe_knobs_read(fe_knob_t k[7]) from the firmware's UI state */
#else
static void fe_knobs_read(fe_knob_t *k)         /* SELECT, ALGORITHM, PRESETS: the firmware names none; KNOB 1..4 its cards */
{
    int i;
    for (i = 0; i < 7; i++) { k[i].name[0] = k[i].text[0] = 0; k[i].level = -1; }
    for (i = 0; i < 4; i++) k[2 + i] = fe_cap[i];
}
#endif
static void fe_knobs_publish(void)
{
    int k = fe_knobs_pub == 0 ? 1 : 0;
    fe_knobs_read(fe_knobs[k]);
    __atomic_fetch_add(&fe_knobs_seq, 1u, __ATOMIC_ACQ_REL);
    __atomic_store_n(&fe_knobs_pub, k, __ATOMIC_RELEASE);
    __atomic_fetch_add(&fe_knobs_seq, 1u, __ATOMIC_ACQ_REL);
}
static const fe_knob_t *fe_knob_get(uint32_t e)
{
    int tries;
    if (e >= 7u) return 0;
    for (tries = 0; tries < 4; tries++) {
        uint32_t s0 = __atomic_load_n(&fe_knobs_seq, __ATOMIC_ACQUIRE);
        if (s0 & 1u) continue;
        fe_knob_ui[e] = fe_knobs[__atomic_load_n(&fe_knobs_pub, __ATOMIC_ACQUIRE)][e];
        if (__atomic_load_n(&fe_knobs_seq, __ATOMIC_ACQUIRE) == s0) break;
    }
    return &fe_knob_ui[e];
}

/* ---- the core */
static int fe_started;
static uint32_t fe_since_ui;

static void fe_init(void)
{
    int i;
    fe_started = 0;
    __atomic_store_n(&feq_w, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&feq_r, 0u, __ATOMIC_RELEASE);
    ui_keys = ui_btns = 0;
    fe_snap_pub = -1;
#ifndef FE_STORE
    web_nor_erase();                            /* (state_set, before the first render, puts the saved flash back) */
#endif
    for (i = 0; i < 7; i++) fe_knobs[0][i].level = fe_knobs[1][i].level = -1;
    fe_card_clear();
}

static void fe_render(float *l, float *r, uint32_t n)
{
    uint32_t done = 0;
    if (!fe_started) {                          /* boot with the flash as state_set left it */
        web_master(FE_MASTER);                  /* (the host's MASTER is the volume) */
        web_boot();
        fe_started = 1;
        fe_writes_seen = FE_WRITES();
        if (fe_snap_pub < 0) fe_snapshot();
    }
    fe_apply();
    while (done < n) {
        uint32_t m = n - done > 1024u ? 1024u : n - done;
        web_render(m);
        memcpy(l + done, web_out_l(), m * sizeof(float));
        memcpy(r + done, web_out_r(), m * sizeof(float));
        done += m;
    }
    fe_since_ui += n;
    if (fe_since_ui >= 44100u / 30u) {          /* the screen, the LEDs and the knobs, ~30 times a second */
        uint32_t d = FE_DRAWS(), b, bl, kl;
        uint64_t m = 0;
        fe_since_ui = 0;
        if (d != fe_draws_seen) {
            fe_draws_seen = d;
            memcpy(fe_fb, FE_SCREEN_PX(), sizeof fe_fb);
            __atomic_fetch_add(&fe_fb_seq, 1u, __ATOMIC_RELEASE);
        }
        bl = web_lit_buttons(); kl = web_lit_keys();
        m = (uint64_t)(kl & ((1u << 27) - 1u)) << 14;
        for (b = 0; b < 14u; b++)
            if (bl >> b & 1u) m |= (uint64_t)1 << (b == 12u ? 0u : b == 13u ? 1u : b + 2u);
        if (bl >> 14 & 1u) m |= (uint64_t)1 << 12;   /* (PLAY's green) */
        __atomic_store_n(&fe_leds, m, __ATOMIC_RELAXED);
        fe_knobs_publish();
        if (FE_WRITES() != fe_writes_seen) { fe_writes_seen = FE_WRITES(); fe_snapshot(); }
    }
}

static const uint16_t *fe_screen(uint32_t *seq) { *seq = __atomic_load_n(&fe_fb_seq, __ATOMIC_ACQUIRE); return fe_fb; }
static uint64_t fe_leds_get(void) { return __atomic_load_n(&fe_leds, __ATOMIC_RELAXED); }
static const char *fe_enc_name(uint32_t e) { const fe_knob_t *k = fe_knob_get(e); return k ? k->name : ""; }
static int32_t fe_enc_level(uint32_t e, int *lock) { const fe_knob_t *k = fe_knob_get(e); *lock = 0; return k ? k->level : -1; }
static const char *fe_enc_text(uint32_t e) { const fe_knob_t *k = fe_knob_get(e); return k ? k->text : ""; }

static uint32_t fe_state_get(void *buf, uint32_t cap)
{
    int tries;
    for (tries = 0; tries < 8; tries++) {
        uint32_t s0 = __atomic_load_n(&fe_snap_seq, __ATOMIC_ACQUIRE), n;
        int k = __atomic_load_n(&fe_snap_pub, __ATOMIC_ACQUIRE);
        if (k < 0) return 0;
        if (s0 & 1u) continue;
        n = fe_snap_n[k];
        if (n > cap) return 0;
        memcpy(buf, fe_snap[k], n);
        if (__atomic_load_n(&fe_snap_seq, __ATOMIC_ACQUIRE) == s0) return n;
    }
    return 0;
}
static int fe_state_set(const void *buf, uint32_t n)   /* (before the first render: the boot reads the flash) */
{
    if (fe_started || unpack(buf, n) != 0) return -1;
    fe_snapshot();
    return 0;
}

const fw_core_t FE_CAT(fw_core_, FE_ID) = {
    FE_STR(FE_ID), FE_NAME, FE_AUTHOR, FE_LICENCE, FE_ABOUT,
    44100u, SNAP_MAX,
    {0},
    fe_init, fe_render, fe_button, fe_key, fe_enc, fe_screen, fe_leds_get, fe_enc_name, fe_enc_level,
    fe_state_get, fe_state_set, 0, fe_enc_text,
};
