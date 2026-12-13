/* SPDX-License-Identifier: MIT */
/* Quod (Kip DeCastro, MIT: github.com/tulpasoftworks/quod) as an FM-1 Vita core. Quod's own engine
 * (engine/quod_engine.c, through quod_slot0.c) already has a host's interface; this only renames it.
 * The state is kept as an FM-1 backup (a .quodstate), so it moves between the FM-1, the Mac app, the browser and
 * the Vita. */
#include "fw.h"
#include "quod_engine.h"

extern const quod_slot_t quod_slot_0;

uint64_t quod_clock_us(void) { return fw_clock_us(); }   /* (Quod's knobs and timing read it) */
#define Q (&quod_slot_0)

static void q_init(void) { Q->init(); }
static void q_render(float *l, float *r, uint32_t n) { Q->render(l, r, n); }
static void q_button(uint32_t b, int d) { Q->button(b, d); }
static void q_key(uint32_t k, int d) { Q->key(k, d); }
static void q_enc(uint32_t e, int32_t d) { Q->enc(e, d); }
static const uint16_t *q_screen(uint32_t *seq) { return Q->screen(seq); }
static uint64_t q_leds(void) { return Q->leds(); }
static const char *q_enc_name(uint32_t e) { return Q->enc_name(e); }
static int32_t q_enc_level(uint32_t e, int *lock) { return Q->enc_level(e, lock); }
/* the value encoder e turns, as a number: the parameter whose name the engine gives it */
static const char *q_enc_text(uint32_t e)
{
    static char t[7][12];
    const char *n = Q->enc_name(e);
    uint32_t i, c;
    if (e >= 7u || !n[0]) return "";
    c = Q->param_count();
    for (i = 0; i < c; i++) {
        const char *m = Q->param_name(i);
        uint32_t k = 0;
        while (n[k] && n[k] == m[k]) k++;
        if (!n[k] && !m[k]) {
            int32_t v = Q->param_get(i), u = v < 0 ? -v : v, j = 0;
            char r[12];
            do { r[j++] = (char)('0' + u % 10); u /= 10; } while (u && j < 10);
            k = 0;
            if (v < 0) t[e][k++] = '-';
            while (j) t[e][k++] = r[--j];
            t[e][k] = 0;
            return t[e];
        }
    }
    return "";
}

static uint32_t q_state_get(void *b, uint32_t cap) { return Q->backup_get(b, cap); }
static int q_state_set(const void *b, uint32_t n) { return Q->backup_set(b, n); }

const fw_core_t fw_core_quod = {
    "quod", "Quod", "Kip DeCastro", "MIT",
    "Drone: one root, thirteen sine voices on just intervals, heaven and hell.",
    QUOD_FS, QUOD_BACKUP_MAX,
    {0, 0, 0, "SHIFT", 0, 0, "SETTLE", "SHOWCASE", 0, 0, 0, "STEPS", 0, 0},
    q_init, q_render, q_button, q_key, q_enc, q_screen, q_leds, q_enc_name, q_enc_level, q_state_get, q_state_set,
    0, q_enc_text,
};
