/* SPDX-License-Identifier: MIT */
/* fm1-base's platform (include/plat.h, Charles Vestal, MPL-2.0) on an FM-1 Vita core: enough of it for an
 * fm1-base app that keeps to the panel, the screen and its saved objects (the five Haunted FM-1 firmwares, say).
 * One copy of this file and of fm1-base's gfx.c goes into each app's object; build.sh links each app on its own
 * and leaves only its fw_core_<id> global, so several apps (each with app_init, app_render ...) live side by side.
 *
 * Compiled with FB_ID (the core's id), FB_NAME, FB_AUTHOR, FB_ABOUT and FB_LICENCE defined.
 *
 *   - the app runs on the audio thread only, as on the device's two contexts folded into one: render() calls
 *     app_render 256 frames at a time, then app_frame every 16 ms (else app_input_only), as main_fm1.c does;
 *   - app_init waits for the first render, so the saved objects (state_set) are there when it reads them;
 *   - plat_buttons/keys/enc read the panel's state, set by the UI thread with atomics;
 *   - lcd_blit draws into the 240 x 240 frame the host shows; the LEDs go out as fw.h's bits;
 *   - the store (plat_store_load/save) is a few objects in RAM, which state_get/state_set hand to the host. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define PLAT_HOST 1
#include "plat.h"
#include "app.h"
#include "fw.h"

#ifndef FB_ID
#error "FB_ID: the core's id"
#endif
#define FB_CAT2(a, b) a##b
#define FB_CAT(a, b) FB_CAT2(a, b)
#define FB_STR2(x) #x
#define FB_STR(x) FB_STR2(x)

#define RATE 44100u
#define REND 256u                               /* app_render's frames a call (the device's half buffer) */

/* ---- the screen (gfx.c draws through these) */
static uint16_t fb[240 * 240];
static uint32_t fb_seq;
static void lcd_sync(void) {}
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    uint32_t i, j;
    for (j = 0; j < h && y + j < 240u; j++)
        for (i = 0; i < w && x + i < 240u; i++) fb[(y + j) * 240u + x + i] = c;
    fb_seq++;
}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    uint32_t j;
    for (j = 0; j < h && y + j < 240u; j++)
        memcpy(fb + (y + j) * 240u + x, px + j * w, (x + w <= 240u ? w : 240u - x) * 2u);
    fb_seq++;
}
#include "gfx.c"                                /* fm1-base's canvas and fonts (MPL-2.0) */

/* ---- the panel, from the UI thread */
static uint32_t in_btn, in_keys;                /* held: plat's bits (B_*), keys */
static int32_t in_enc[NE];
static uint32_t ms_now;                         /* from the audio: frames / 44.1 */

uint32_t plat_ms(void) { return ms_now; }
uint32_t plat_buttons(void) { return __atomic_load_n(&in_btn, __ATOMIC_ACQUIRE); }
uint32_t plat_keys(void) { return __atomic_load_n(&in_keys, __ATOMIC_ACQUIRE); }
int32_t plat_enc(int role) { return role >= 0 && role < NE ? __atomic_exchange_n(&in_enc[role], 0, __ATOMIC_ACQ_REL) : 0; }
uint32_t plat_master(void) { return 4096u; }   /* (the host's MASTER is the volume) */
int plat_midi_in(uint32_t *pkt, int *port) { (void)pkt; (void)port; return 0; }
uint32_t plat_cpu_pct(void) { return 0; }

/* ---- the LEDs, as fw.h has them: our buttons 0..13 (OCT-, OCT+, FX ...), keys 14.. */
static uint64_t leds;
static uint32_t led_b, led_k;
static int glow;
static void leds_out(void)
{
    uint64_t m = (uint64_t)led_k << 14;
    uint32_t b;
    for (b = 0; b < NB; b++) {
        int ours = b == B_OCTDN ? 0 : b == B_OCTUP ? 1 : (int)b + 2;
        if (led_b >> b & 1u) m |= (uint64_t)1 << ours;
    }
    __atomic_store_n(&leds, m, __ATOMIC_RELAXED);
}
void plat_leds(uint32_t buttons, uint32_t keys) { led_b = buttons; led_k = keys; leds_out(); }
void plat_lights(uint32_t buttons, uint32_t keys, uint32_t dim_b, uint32_t dim_k, int g)
{
    (void)dim_b; (void)dim_k; (void)g;
    led_b = buttons; led_k = keys; leds_out();
}
void plat_glow(int on) { glow = on; }
void plat_play_red(int red) { (void)red; }

/* ---- the store: objects in RAM, one blob for the host */
#define STORE_MAX (64u * 1024u)
static uint8_t store[STORE_MAX];                /* [obj u32][len u32][bytes, padded to 4] ... */
static uint32_t store_n, store_seq;

static uint8_t *store_find(uint32_t obj, uint32_t *len)
{
    uint32_t at = 0, o, l;
    while (at + 8u <= store_n) {
        memcpy(&o, store + at, 4); memcpy(&l, store + at + 4, 4);
        if (o == obj) { *len = l; return store + at; }
        at += 8u + ((l + 3u) & ~3u);
    }
    return 0;
}
int plat_store_load(uint32_t obj, void *dst, uint32_t max)
{
    uint32_t len;
    uint8_t *p = store_find(obj, &len);
    if (!p || len > max) return -1;
    memcpy(dst, p + 8, len);
    return (int)len;
}
int plat_store_save(uint32_t obj, const void *src, uint32_t len)
{
    uint32_t old, need = 8u + ((len + 3u) & ~3u);
    uint8_t *p = store_find(obj, &old);
    __atomic_fetch_add(&store_seq, 1u, __ATOMIC_ACQ_REL);    /* (odd: changing) */
    if (p) {                                    /* out, then in again at the end */
        uint32_t span = 8u + ((old + 3u) & ~3u), at = (uint32_t)(p - store);
        memmove(p, p + span, store_n - at - span);
        store_n -= span;
    }
    if (store_n + need > STORE_MAX) { __atomic_fetch_add(&store_seq, 1u, __ATOMIC_ACQ_REL); return -8; }
    memcpy(store + store_n, &obj, 4); memcpy(store + store_n + 4, &len, 4);
    memcpy(store + store_n + 8, src, len);
    store_n += need;
    __atomic_fetch_add(&store_seq, 1u, __ATOMIC_ACQ_REL);
    return 0;
}

/* ---- the screen reader (fm1-base's announce.c): nobody listens here */
#define ANN_NOW 1u
#define ANN_KEEP 2u
static int ann_on(void) { return 0; }
static void ann_say(const char *a, const char *b, uint32_t flags) { (void)a; (void)b; (void)flags; }
static void ann_later(const char *s, uint32_t flags, uint32_t quiet_ms, uint32_t now) { (void)s; (void)flags; (void)quiet_ms; (void)now; }
static int ann_where(void) { return 0; }
static void ann_tick(uint32_t now) { (void)now; }

/* ---- what each encoder turns, and where it stands: the app's own (our order: SELECT, ALGORITHM, KNOB1..4,
 * PRESETS). KNOB1..4 as the app draws its four knobs (hui_knobs, caught on the way: names, 0..1 positions, the
 * values' text); SELECT, ALGORITHM and PRESETS from its parameter table (EN_PARAMS, proj.par) where build.sh
 * names the parameter each turns (FB_PAR_SEL, FB_PAR_ALG, FB_PAR_PRE). Taken on the audio thread after each
 * frame, published under a seqlock. */
typedef struct { char name[24], text[24]; int32_t level; } fb_knob_t;
static fb_knob_t fb_knobs[2][7], fb_knob_ui[7], fb_knob_cap[4];
static int fb_knobs_pub, fb_fb_knob_cap_on;
static uint32_t fb_knobs_seq;

#include <stdlib.h>
#define hui_knobs hui_knobs_drawn
#include "hui.h"
#undef hui_knobs
static void hui_knobs(const char *const name[4], const float v[4], const char *const val[4], const uint8_t *bipolar,
                      const uint16_t *colour)
{
    uint32_t i;
    for (i = 0; i < 4u; i++) {
        float x = v[i] < 0.0f ? 0.0f : v[i] > 1.0f ? 1.0f : v[i];
        snprintf(fb_knob_cap[i].name, sizeof fb_knob_cap[i].name, "%s", name[i] ? name[i] : "");
        snprintf(fb_knob_cap[i].text, sizeof fb_knob_cap[i].text, "%s", val[i] ? val[i] : "");
        fb_knob_cap[i].level = name[i] && name[i][0] ? (int32_t)(x * 32767.0f) : -1;
    }
    fb_fb_knob_cap_on = 1;
    hui_knobs_drawn(name, v, val, bipolar, colour);
}

/* ---- the app itself, in this file as on the device (it uses gfx.c's statics) */
#include "app.c"

static void fb_knob_par(fb_knob_t *k, int p)
{
    const hp_t *t = &EN_PARAMS[p];
    int v = proj.par[p];
    snprintf(k->name, sizeof k->name, "%s", t->name);
    hp_text(t, v, k->text);
    k->level = t->hi > t->lo ? (int32_t)((int64_t)(v - t->lo) * 32767 / (t->hi - t->lo)) : 0;
}

static void fb_knobs_read(void)
{
    fb_knob_t *k = fb_knobs[fb_knobs_pub == 0 ? 1 : 0];
    int i;
    for (i = 0; i < 7; i++) { k[i].name[0] = k[i].text[0] = 0; k[i].level = -1; }
#ifdef FB_PAR_SEL
    fb_knob_par(&k[0], FB_PAR_SEL);
#endif
#ifdef FB_PAR_ALG
    fb_knob_par(&k[1], FB_PAR_ALG);
#endif
#ifdef FB_PAR_PRE
    fb_knob_par(&k[6], FB_PAR_PRE);
#endif
    if (fb_fb_knob_cap_on) for (i = 0; i < 4; i++) k[2 + i] = fb_knob_cap[i];
    __atomic_fetch_add(&fb_knobs_seq, 1u, __ATOMIC_ACQ_REL);
    __atomic_store_n(&fb_knobs_pub, fb_knobs_pub == 0 ? 1 : 0, __ATOMIC_RELEASE);
    __atomic_fetch_add(&fb_knobs_seq, 1u, __ATOMIC_ACQ_REL);
}
static const fb_knob_t *fb_knob_get(uint32_t e)
{
    int tries;
    if (e >= 7u) return 0;
    for (tries = 0; tries < 4; tries++) {
        uint32_t s0 = __atomic_load_n(&fb_knobs_seq, __ATOMIC_ACQUIRE);
        if (s0 & 1u) continue;
        fb_knob_ui[e] = fb_knobs[__atomic_load_n(&fb_knobs_pub, __ATOMIC_ACQUIRE)][e];
        if (__atomic_load_n(&fb_knobs_seq, __ATOMIC_ACQUIRE) == s0) break;
    }
    return &fb_knob_ui[e];
}

/* ---- the core */
static int started;
static uint32_t frames, last_frame_ms;
static int32_t abuf[2 * REND];

static void c_init(void)
{
    int i;
    started = 0;
    frames = 0; ms_now = 0; last_frame_ms = 0;
    store_n = 0;
    __atomic_store_n(&in_btn, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&in_keys, 0u, __ATOMIC_RELEASE);
    for (i = 0; i < NE; i++) __atomic_store_n(&in_enc[i], 0, __ATOMIC_RELEASE);
    memset(fb, 0, sizeof fb);
    fb_fb_knob_cap_on = 0;
    memset(fb_knobs, 0, sizeof fb_knobs);
    for (i = 0; i < 7; i++) fb_knobs[0][i].level = fb_knobs[1][i].level = -1;
}

static void c_render(float *l, float *r, uint32_t n)
{
    uint32_t done = 0, i;
    if (!started) { app_init(); app_ui_init(); started = 1; }
    while (done < n) {
        uint32_t m = n - done > REND ? REND : n - done;
        memset(abuf, 0, sizeof abuf);
        app_render(abuf, m, 4096u);
        for (i = 0; i < m; i++) {
            l[done + i] = (float)abuf[2 * i] * (1.0f / 8388608.0f);
            r[done + i] = (float)abuf[2 * i + 1] * (1.0f / 8388608.0f);
        }
        done += m;
        frames += m;
        ms_now = (uint32_t)((uint64_t)frames * 1000u / RATE);
    }
    if (ms_now - last_frame_ms >= 16u) { last_frame_ms = ms_now; app_frame(); fb_knobs_read(); }   /* (~60 a second) */
    else app_input_only();
}

static void c_button(uint32_t b, int down)
{
    uint32_t bit;
    if (b >= 14u) return;
    bit = 1u << (b == 0 ? B_OCTDN : b == 1 ? B_OCTUP : b - 2u);
    if (down) __atomic_fetch_or(&in_btn, bit, __ATOMIC_ACQ_REL);
    else __atomic_fetch_and(&in_btn, ~bit, __ATOMIC_ACQ_REL);
}
static void c_key(uint32_t k, int down)
{
    if (k >= NKEYS) return;
    if (down) __atomic_fetch_or(&in_keys, 1u << k, __ATOMIC_ACQ_REL);
    else __atomic_fetch_and(&in_keys, ~(1u << k), __ATOMIC_ACQ_REL);
}
static void c_enc(uint32_t e, int32_t d)        /* ours (SELECT, ALGORITHM, KNOB1..4, PRESETS) -> plat's EN_* */
{
    static const uint8_t MAP[7] = {EN_SELECT, EN_ALGO, EN_K1, EN_K2, EN_K3, EN_K4, EN_PRESET};
    if (e < 7u) __atomic_fetch_add(&in_enc[MAP[e]], d, __ATOMIC_ACQ_REL);
}
static const uint16_t *c_screen(uint32_t *seq) { *seq = fb_seq; return fb; }
static uint64_t c_leds(void) { return __atomic_load_n(&leds, __ATOMIC_RELAXED); }
static const char *c_enc_name(uint32_t e) { const fb_knob_t *k = fb_knob_get(e); return k ? k->name : ""; }
static int32_t c_enc_level(uint32_t e, int *lock) { const fb_knob_t *k = fb_knob_get(e); *lock = 0; return k ? k->level : -1; }
static const char *c_enc_text(uint32_t e) { const fb_knob_t *k = fb_knob_get(e); return k ? k->text : ""; }

#define FB_MAGIC 0x31534246u                    /* "FBS1" */
static uint32_t c_state_get(void *buf, uint32_t cap)
{
    int tries;
    for (tries = 0; tries < 8; tries++) {       /* (a seqlock against a save on the audio thread) */
        uint32_t s0 = __atomic_load_n(&store_seq, __ATOMIC_ACQUIRE), n = store_n;
        if ((s0 & 1u) || 8u + n > cap) continue;
        memcpy(buf, &(uint32_t){FB_MAGIC}, 4);
        memcpy((uint8_t *)buf + 4, &n, 4);
        memcpy((uint8_t *)buf + 8, store, n);
        if (__atomic_load_n(&store_seq, __ATOMIC_ACQUIRE) == s0) return 8u + n;   /* (empty: 8 bytes) */
    }
    return 0;
}
static int c_state_set(const void *buf, uint32_t n)   /* (before the first render: app_init reads it) */
{
    uint32_t magic, len;
    if (n < 8u) return -1;
    memcpy(&magic, buf, 4); memcpy(&len, (const uint8_t *)buf + 4, 4);
    if (magic != FB_MAGIC || len + 8u != n || len > STORE_MAX) return -1;
    memcpy(store, (const uint8_t *)buf + 8, len);
    store_n = len;
    return 0;
}

const fw_core_t FB_CAT(fw_core_, FB_ID) = {
    FB_STR(FB_ID), FB_NAME, FB_AUTHOR, FB_LICENCE, FB_ABOUT,
    RATE, 8u + STORE_MAX,
    {0},
    c_init, c_render, c_button, c_key, c_enc, c_screen, c_leds, c_enc_name, c_enc_level, c_state_get, c_state_set,
    0, c_enc_text,
};
