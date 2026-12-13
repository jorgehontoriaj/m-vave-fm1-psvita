/* SPDX-License-Identifier: MIT */
/* "Tone": the template core. A small polyphonic synth on the FM-1's panel, written to show what a core does:
 * thread-safe input, the audio and the screen both from render(), state as bytes, all seven encoders.
 *   SELECT     the wave (sine, organ, saw, square)
 *   ALGORITHM  detune: a second oscillator per voice drifting apart, a chorus
 *   PRESETS    a preset (turn: pick it; its settings load at once)
 *   KNOB1..4   level, attack, release, bright
 *   OCT- OCT+  octave
 * Copy this folder to start a port of another firmware (see README.md, "Adding a firmware"). */
#include <string.h>
#include "fw.h"
#include "fw_gfx.h"

#define RATE 44100u

/* ---- input from the UI thread: atomics only */
static uint32_t in_keys;                        /* keys held */
static uint32_t in_btn_edges;                   /* buttons pressed since render() last looked */
static int32_t in_enc[FW_ENCODERS];

static void t_key(uint32_t k, int down)
{
    if (k >= FW_KEYS) return;
    if (down) __atomic_fetch_or(&in_keys, 1u << k, __ATOMIC_ACQ_REL);
    else __atomic_fetch_and(&in_keys, ~(1u << k), __ATOMIC_ACQ_REL);
}
static void t_button(uint32_t b, int down)
{
    if (b < FW_BUTTONS && down) __atomic_fetch_or(&in_btn_edges, 1u << b, __ATOMIC_ACQ_REL);
}
static void t_enc(uint32_t e, int32_t d)
{
    if (e < FW_ENCODERS) __atomic_fetch_add(&in_enc[e], d, __ATOMIC_ACQ_REL);
}

/* ---- the state */
enum { P_WAVE, P_DETUNE, P_LEVEL, P_ATTACK, P_RELEASE, P_BRIGHT, P_PRESET, P_COUNT };
/* which encoder turns which (encoder order: SELECT, ALGORITHM, KNOB1..4, PRESETS) */
static const char *const P_NAME[P_COUNT] = {"WAVE", "DETUNE", "LEVEL", "ATTACK", "RELEASE", "BRIGHT", "PRESET"};
static const int8_t P_MAX[P_COUNT] = {3, 100, 100, 100, 100, 100, 4};
static const char *const WAVE_NAME[4] = {"SINE", "ORGAN", "SAW", "SQUARE"};
#define NPRESET 5
static const struct { const char *name; int8_t p[6]; } PRESET[NPRESET] = {   /* wave detune level att rel bright */
    {"INIT", {0, 0, 70, 10, 40, 30}},
    {"ORGAN", {1, 8, 60, 2, 12, 60}},
    {"STRINGS", {2, 45, 55, 55, 70, 40}},
    {"CHIP", {3, 0, 45, 0, 8, 100}},
    {"PAD", {0, 70, 65, 80, 90, 20}},
};
static struct { uint32_t magic; int8_t p[P_COUNT]; int8_t octave; } st;
#define MAGIC 0x32454E54u                       /* "TNE2" */

static uint64_t leds;

/* ---- the voices */
static int16_t SINE[1024];
static uint32_t phase[FW_KEYS], phase2[FW_KEYS], inc[FW_KEYS];
static float env[FW_KEYS];

static int isin(int a)                          /* 1/1024 turn -> Q15 (Bhaskara) */
{
    int neg = 0, x;
    a &= 1023;
    if (a >= 512) { a -= 512; neg = 1; }
    x = a * (512 - a);
    x = (int)((int64_t)4 * x * 32767 / (5 * 512 * 512 / 4 - x));
    return neg ? -x : x;
}

static void retune(void)
{
    /* F3 = 174.614 Hz; 2^(k/12) from a table; increments of a 32-bit phase */
    static const float SEMI[12] = {1.0f, 1.059463f, 1.122462f, 1.189207f, 1.259921f, 1.334840f, 1.414214f,
                                   1.498307f, 1.587401f, 1.681793f, 1.781797f, 1.887749f};
    int k;
    for (k = 0; k < FW_KEYS; k++) {
        float f = 174.614f * SEMI[k % 12] * (float)(1 << (k / 12));
        int o = st.octave;
        while (o > 0) { f *= 2.0f; o--; }
        while (o < 0) { f *= 0.5f; o++; }
        inc[k] = (uint32_t)(f / (float)RATE * 4294967296.0f);
    }
}

static void load_preset(int i)
{
    int k;
    for (k = 0; k < 6; k++) st.p[k] = PRESET[i].p[k];
    st.p[P_PRESET] = (int8_t)i;
}

static void t_init(void)
{
    int i;
    for (i = 0; i < 1024; i++) SINE[i] = (int16_t)isin(i);
    st.magic = MAGIC;
    load_preset(0);
    st.octave = 0;
    memset(env, 0, sizeof env);
    __atomic_store_n(&in_keys, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&in_btn_edges, 0u, __ATOMIC_RELEASE);
    for (i = 0; i < FW_ENCODERS; i++) __atomic_store_n(&in_enc[i], 0, __ATOMIC_RELEASE);
    retune();
}

/* ---- the screen */
static uint16_t fb[FW_SCREEN * FW_SCREEN];
static uint32_t fb_seq, since_draw;
static float scope[120];
static uint32_t scope_n;

static void draw(uint32_t keys)
{
    static const char *const NOTE[12] = {"F", "F#", "G", "G#", "A", "A#", "B", "C", "C#", "D", "D#", "E"};
    uint16_t bg = fwg_rgb(8, 10, 16), fg = fwg_rgb(220, 220, 210), dim = fwg_rgb(90, 96, 110), lit = fwg_rgb(242, 89, 64);
    char s[24];
    int i, x;
    fwg_fill(fb, 0, 0, FW_SCREEN, FW_SCREEN, bg);
    fwg_text(fb, 8, 4, "TONE", lit);
    fwg_text(fb, 56, 4, PRESET[st.p[P_PRESET]].name, fg);
    fwg_text(fb, 160, 4, WAVE_NAME[st.p[P_WAVE]], dim);
    for (i = 0; i < 5; i++) {                   /* detune and the four knobs as bars */
        static const uint8_t SHOW[5] = {P_DETUNE, P_LEVEL, P_ATTACK, P_RELEASE, P_BRIGHT};
        int y = 26 + i * 21, v = st.p[SHOW[i]];
        fwg_text(fb, 8, y, P_NAME[SHOW[i]], fg);
        fwg_fill(fb, 88, y + 4, 140, 8, dim);
        fwg_fill(fb, 88, y + 4, 140 * v / 100, 8, lit);
    }
    s[0] = 'O'; s[1] = 'C'; s[2] = 'T'; s[3] = ' ';
    s[4] = st.octave < 0 ? '-' : '+'; s[5] = (char)('0' + (st.octave < 0 ? -st.octave : st.octave)); s[6] = 0;
    fwg_text(fb, 8, 134, s, fg);
    for (i = 0, x = 72; i < FW_KEYS && x < 232; i++)   /* the notes held */
        if (keys >> i & 1u) {
            const char *n = NOTE[i % 12];
            x = fwg_text(fb, x, 134, n, lit);
            s[0] = (char)('3' + (i + 7) / 12 + st.octave); s[1] = 0;
            x = fwg_text(fb, x, 134, s, lit) + 6;
        }
    for (i = 0; i < 120; i++) {                 /* a scope of the output */
        int y = 196 - (int)(scope[i] * 40.0f);
        fwg_fill(fb, i * 2, y < 156 ? 156 : y > 236 ? 236 : y, 2, 2, fg);
    }
    fb_seq++;
}

/* one oscillator, the wave chosen */
static float osc(uint32_t ph, int wave, float bright)
{
    float s1 = (float)SINE[ph >> 22] * (1.0f / 32768.0f);
    switch (wave) {
    case 1: {                                   /* organ: drawbars an octave and a twelfth up */
        float s2 = (float)SINE[(ph << 1) >> 22] * (1.0f / 32768.0f);
        float s3 = (float)SINE[(uint32_t)(ph * 3u) >> 22] * (1.0f / 32768.0f);
        return (s1 + bright * (0.6f * s2 + 0.4f * s3)) * 0.7f;
    }
    case 2: {                                   /* saw, softened toward a sine as bright goes down */
        float saw = (float)(int32_t)ph * (1.0f / 2147483648.0f);
        return s1 + (saw - s1) * bright;
    }
    case 3: {                                   /* square, likewise */
        float sq = (int32_t)ph < 0 ? -0.8f : 0.8f;
        return s1 + (sq - s1) * bright;
    }
    default: {                                  /* sine, bright adds the octave */
        float s2 = (float)SINE[(ph << 1) >> 22] * (1.0f / 32768.0f);
        return s1 + bright * 0.5f * s2;
    }
    }
}

/* ---- the audio, and everything else, from here */
static void t_render(float *l, float *r, uint32_t n)
{
    uint32_t keys = __atomic_load_n(&in_keys, __ATOMIC_ACQUIRE);
    uint32_t edges = __atomic_exchange_n(&in_btn_edges, 0u, __ATOMIC_ACQ_REL);
    float level, att, rel, bright, det;
    uint32_t i, k;
    int wave;

    for (k = 0; k < P_COUNT; k++) {             /* encoder k turns parameter k */
        int32_t d = __atomic_exchange_n(&in_enc[k], 0, __ATOMIC_ACQ_REL);
        int v;
        if (!d) continue;
        if (k == P_WAVE || k == P_PRESET) v = st.p[k] + (d > 0 ? 1 : -1);   /* (a choice: one a detent) */
        else v = st.p[k] + d * 2;
        v = v < 0 ? 0 : v > P_MAX[k] ? P_MAX[k] : v;
        if (k == P_PRESET) { if (v != st.p[P_PRESET]) load_preset(v); }
        else st.p[k] = (int8_t)v;
    }
    if (edges & 1u << FW_BTN_OCT_DOWN && st.octave > -2) { st.octave--; retune(); }
    if (edges & 1u << FW_BTN_OCT_UP && st.octave < 2) { st.octave++; retune(); }

    wave = st.p[P_WAVE];
    level = (float)st.p[P_LEVEL] * 0.01f;
    level *= level * 0.25f;                     /* (room for a few keys at once) */
    att = 1.0f / (1.0f + (float)st.p[P_ATTACK] * (float)st.p[P_ATTACK] * 4.4f);
    rel = 1.0f / (1.0f + (float)st.p[P_RELEASE] * (float)st.p[P_RELEASE] * 8.8f);
    bright = (float)st.p[P_BRIGHT] * 0.01f;
    det = (float)st.p[P_DETUNE] * 0.01f;

    for (i = 0; i < n; i++) {
        float accl = 0.0f, accr = 0.0f;
        for (k = 0; k < FW_KEYS; k++) {
            float e = env[k], a, b;
            if (keys >> k & 1u) e += (1.0f - e) * att;
            else if (e > 0.00001f) e -= e * rel;
            else { env[k] = 0.0f; continue; }
            env[k] = e;
            phase[k] += inc[k];
            a = osc(phase[k], wave, bright);
            if (det > 0.0f) {                   /* the second oscillator, up to 12 cents sharp, to the right */
                phase2[k] += inc[k] + (uint32_t)((float)inc[k] * det * 0.0070f);
                b = osc(phase2[k], wave, bright);
                accl += e * (a * (1.0f - 0.5f * det) + b * 0.25f * det);
                accr += e * (b * (0.5f + 0.5f * det) + a * (1.0f - det) * 0.5f);
            } else { accl += e * a; accr += e * a; }
        }
        accl *= level; accr *= level;
        l[i] = accl;
        r[i] = accr;
        if ((i & 7u) == 0) { scope[scope_n % 120u] = accl * 2.0f; scope_n++; }
    }

    leds = 0;
    for (k = 0; k < FW_KEYS; k++) if (env[k] > 0.01f) leds |= (uint64_t)1 << FW_LED_KEY(k);
    if (st.octave < 0) leds |= 1u << FW_BTN_OCT_DOWN;
    if (st.octave > 0) leds |= 1u << FW_BTN_OCT_UP;

    since_draw += n;
    if (since_draw >= RATE / 30u) { since_draw = 0; draw(keys); }
}

static const uint16_t *t_screen(uint32_t *seq) { *seq = fb_seq; return fb; }
static uint64_t t_leds(void) { return leds; }
static const char *t_enc_name(uint32_t e) { return e < P_COUNT ? P_NAME[e] : ""; }
static const char *t_enc_text(uint32_t e)
{
    static char t[P_COUNT][8];
    int v, k = 0, j = 0;
    char r[6];
    if (e == P_WAVE) return WAVE_NAME[st.p[P_WAVE]];
    if (e == P_PRESET) return PRESET[st.p[P_PRESET]].name;
    if (e >= P_COUNT) return "";
    v = st.p[e];
    do { r[j++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (j) t[e][k++] = r[--j];
    t[e][k] = 0;
    return t[e];
}
static int32_t t_enc_level(uint32_t e, int *lock)
{
    *lock = 0;
    return e < P_COUNT ? st.p[e] * 32767 / P_MAX[e] : -1;
}
static uint32_t t_state_get(void *buf, uint32_t cap)
{
    if (cap < sizeof st) return 0;
    memcpy(buf, &st, sizeof st);
    return sizeof st;
}
static int t_state_set(const void *buf, uint32_t n)
{
    uint32_t magic;
    if (n != sizeof st) return -1;
    memcpy(&magic, buf, 4);                     /* (the buffer may not be aligned) */
    if (magic != MAGIC) return -1;
    memcpy(&st, buf, sizeof st);
    retune();
    return 0;
}

const fw_core_t fw_core_tone = {
    "tone", "Tone (template)", "FM-1 Vita", "MIT",
    "A small synth on all the knobs: the template to copy for a new port.",
    RATE, sizeof st,
    {0},
    t_init, t_render, t_button, t_key, t_enc, t_screen, t_leds, t_enc_name, t_enc_level, t_state_get, t_state_set,
    0, t_enc_text,
};
