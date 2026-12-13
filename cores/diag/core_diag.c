/* SPDX-License-Identifier: MIT */
/* "Diagnostics": tests the whole port on the machine itself: every key, button and encoder, the LEDs, the
 * screen, the audio and how much of the CPU the audio thread has to spare.
 *
 *   SELECT     the audio test: KEYS (a sine a key), SWEEP (20 Hz - 20 kHz), L/R (a beep left, then right),
 *              NOISE, CLICK (a metronome), TONE (a steady sine), SILENCE
 *   ALGORITHM  the screen page: STATUS, COLOURS, GRADIENTS, GRID, MOTION
 *   KNOB1      level            KNOB2  frequency / speed / tempo, as the test takes it
 *   KNOB3      pan              KNOB4  CPU stress: extra work in the audio thread, to see the headroom
 *   PRESETS    a plain counter: each detent, +1 or -1
 *   PLAY       the LED chase on/off          REC   clears the timing figures
 *   SAVE       counts a save (in the state)  OCT-/OCT+  the octave of KEYS
 * The state counts the times it was loaded (RUNS) and SAVE's presses: restart the app to see them kept. */
#include <string.h>
#include "fw.h"
#include "fw_gfx.h"

#define RATE 44100u

/* ---- input from the UI thread */
static uint32_t in_keys, in_btns, in_btn_edges;
static int32_t in_enc[FW_ENCODERS];

static void d_key(uint32_t k, int down)
{
    if (k >= FW_KEYS) return;
    if (down) __atomic_fetch_or(&in_keys, 1u << k, __ATOMIC_ACQ_REL);
    else __atomic_fetch_and(&in_keys, ~(1u << k), __ATOMIC_ACQ_REL);
}
static void d_button(uint32_t b, int down)
{
    if (b >= FW_BUTTONS) return;
    if (down) {
        __atomic_fetch_or(&in_btns, 1u << b, __ATOMIC_ACQ_REL);
        __atomic_fetch_or(&in_btn_edges, 1u << b, __ATOMIC_ACQ_REL);
    } else __atomic_fetch_and(&in_btns, ~(1u << b), __ATOMIC_ACQ_REL);
}
static void d_enc(uint32_t e, int32_t d)
{
    if (e < FW_ENCODERS) __atomic_fetch_add(&in_enc[e], d, __ATOMIC_ACQ_REL);
}

/* ---- the state */
enum { M_KEYS, M_SWEEP, M_LR, M_NOISE, M_CLICK, M_TONE, M_SILENCE, M_COUNT };
static const char *const MODE_NAME[M_COUNT] = {"KEYS", "SWEEP", "L/R", "NOISE", "CLICK", "TONE", "SILENCE"};
enum { G_STATUS, G_COLOURS, G_GRAD, G_GRID, G_MOTION, G_COUNT };
static const char *const PAGE_NAME[G_COUNT] = {"STATUS", "COLOURS", "GRADIENTS", "GRID", "MOTION"};
static struct {
    uint32_t magic, runs, saves;
    int32_t counter;
    int8_t mode, page, level, freq, pan, stress, octave, pad;
} st;
#define MAGIC 0x31474144u                       /* "DAG1" */

/* ---- what render() keeps */
static int32_t enc_total[FW_ENCODERS];          /* detents seen on each, + and - */
static uint32_t btn_count[FW_BUTTONS];
static uint32_t keys_now, btns_now, chase_on, chase_i, chase_t;
static uint64_t leds;
static uint64_t samples;                        /* since init */
static uint32_t calls, late;                    /* render calls; ones that came over 1.5x late */
static uint64_t t_last;                         /* when the last render began (us) */
static uint32_t load_avg, load_max;             /* per mille of the buffer's own time, spent rendering */
static volatile float sink;                     /* (where the stress work goes, so it is done) */

/* ---- a little maths without libm */
static float exp2f_(float x)                    /* 2^x, good to ~1e-4 for the sweep */
{
    int i = (int)(x < 0 ? x - 1.0f : x);
    float f = x - (float)i, p;
    union { float f; uint32_t u; } v;
    p = 1.0f + f * (0.6931472f + f * (0.2402265f + f * (0.0555041f + f * 0.0096181f)));
    if (i < -126) return 0.0f;
    if (i > 127) i = 127;
    v.u = (uint32_t)(i + 127) << 23;
    return v.f * p;
}
static int16_t SINE[1024];
static int isin(int a)
{
    int neg = 0, x;
    a &= 1023;
    if (a >= 512) { a -= 512; neg = 1; }
    x = a * (512 - a);
    x = (int)((int64_t)4 * x * 32767 / (5 * 512 * 512 / 4 - x));
    return neg ? -x : x;
}
static float sinp(uint32_t ph) { return (float)SINE[ph >> 22] * (1.0f / 32768.0f); }
static uint32_t inc_of(float hz) { return (uint32_t)(hz / (float)RATE * 4294967296.0f); }

/* ---- the voices and the tests */
static uint32_t kph[FW_KEYS];
static float kenv[FW_KEYS];
static uint32_t ph, sweep_n, click_n, noise = 1u;
static uint32_t stress_ph[64];

static void d_init(void)
{
    int i;
    for (i = 0; i < 1024; i++) SINE[i] = (int16_t)isin(i);
    memset(&st, 0, sizeof st);
    st.magic = MAGIC;
    st.level = 50; st.freq = 50; st.pan = 50; st.stress = 0;
    memset(enc_total, 0, sizeof enc_total);
    memset(btn_count, 0, sizeof btn_count);
    memset(kenv, 0, sizeof kenv);
    samples = 0; calls = late = 0; t_last = 0; load_avg = load_max = 0;
    chase_on = 0;
    __atomic_store_n(&in_keys, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&in_btns, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&in_btn_edges, 0u, __ATOMIC_RELEASE);
    for (i = 0; i < FW_ENCODERS; i++) __atomic_store_n(&in_enc[i], 0, __ATOMIC_RELEASE);
}

static float key_hz(int k)
{
    float f = 174.614f * exp2f_((float)k / 12.0f);
    int o = st.octave;
    while (o > 0) { f *= 2.0f; o--; }
    while (o < 0) { f *= 0.5f; o++; }
    return f;
}

/* KNOB2 as each test reads it */
static float tone_hz(void) { return 50.0f * exp2f_((float)st.freq * 0.0664f); }     /* 50 Hz .. 5 kHz */
static float sweep_s(void) { return 2.0f + (float)st.freq * 0.18f; }                 /* 2 .. 20 s */
static int bpm(void) { return 40 + st.freq * 2; }                                    /* 40 .. 240 */

static void controls(void)
{
    uint32_t e, edges, b;
    for (e = 0; e < FW_ENCODERS; e++) {
        int32_t d = __atomic_exchange_n(&in_enc[e], 0, __ATOMIC_ACQ_REL), v;
        if (!d) continue;
        enc_total[e] += d;
        switch (e) {
        case 0: v = st.mode + (d > 0 ? 1 : -1); st.mode = (int8_t)(v < 0 ? 0 : v >= M_COUNT ? M_COUNT - 1 : v); break;
        case 1: v = st.page + (d > 0 ? 1 : -1); st.page = (int8_t)(v < 0 ? 0 : v >= G_COUNT ? G_COUNT - 1 : v); break;
        case 6: st.counter += d; break;
        default: {
            int8_t *p = e == 2 ? &st.level : e == 3 ? &st.freq : e == 4 ? &st.pan : &st.stress;
            v = *p + d * 2;
            *p = (int8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
        }
        }
    }
    edges = __atomic_exchange_n(&in_btn_edges, 0u, __ATOMIC_ACQ_REL);
    for (b = 0; b < FW_BUTTONS; b++) if (edges >> b & 1u) btn_count[b]++;
    if (edges & 1u << FW_BTN_PLAY) chase_on = !chase_on;
    if (edges & 1u << FW_BTN_REC) { late = 0; load_max = 0; calls = 0; }
    if (edges & 1u << FW_BTN_SAVE) st.saves++;
    if (edges & 1u << FW_BTN_OCT_DOWN && st.octave > -2) st.octave--;
    if (edges & 1u << FW_BTN_OCT_UP && st.octave < 2) st.octave++;
    keys_now = __atomic_load_n(&in_keys, __ATOMIC_ACQUIRE);
    btns_now = __atomic_load_n(&in_btns, __ATOMIC_ACQUIRE);
}

static void audio(float *l, float *r, uint32_t n)
{
    float lvl = (float)st.level * 0.01f, gl, gr, pan = (float)(st.pan - 50) * 0.02f;   /* -1 .. 1 */
    uint32_t i, k, nst = (uint32_t)st.stress * 64u / 100u;
    float acc_stress = 0.0f;
    lvl = lvl * lvl * 0.5f;
    gl = pan > 0 ? 1.0f - pan : 1.0f;
    gr = pan < 0 ? 1.0f + pan : 1.0f;
    for (i = 0; i < n; i++) {
        float s = 0.0f, sl, sr;
        int lr = -1;                            /* (L/R: which side) */
        switch (st.mode) {
        case M_KEYS:
            for (k = 0; k < FW_KEYS; k++) {
                float e = kenv[k];
                if (keys_now >> k & 1u) e += (1.0f - e) * 0.01f;
                else if (e > 0.00001f) e -= e * 0.0005f;
                else continue;
                kenv[k] = e;
                kph[k] += inc_of(key_hz((int)k));
                s += e * sinp(kph[k]) * 0.3f;
            }
            break;
        case M_SWEEP: {                         /* 20 Hz .. 20 kHz, log, then again */
            float len = sweep_s() * (float)RATE, x = (float)sweep_n / len;
            ph += inc_of(20.0f * exp2f_(x * 9.9658f));
            s = sinp(ph) * 0.7f;
            if (++sweep_n >= (uint32_t)len) sweep_n = 0;
            break;
        }
        case M_LR: {                            /* half a second each side, a gap between */
            uint32_t t = (uint32_t)(samples % (RATE * 2u));
            ph += inc_of(tone_hz());
            lr = t < RATE * 8u / 10u ? 0 : t >= RATE && t < RATE * 18u / 10u ? 1 : 2;
            s = sinp(ph) * 0.7f;
            break;
        }
        case M_NOISE:
            noise = noise * 1664525u + 1013904223u;
            s = (float)(int32_t)noise * (0.5f / 2147483648.0f);
            break;
        case M_CLICK: {
            uint32_t beat = RATE * 60u / (uint32_t)bpm(), t = click_n % beat, bar = click_n / beat % 4u;
            if (t < RATE / 40u) {               /* 25 ms: a decaying sine, higher on the one */
                float e = 1.0f - (float)t / (float)(RATE / 40u);
                ph += inc_of(bar == 0 ? 1760.0f : 880.0f);
                s = sinp(ph) * e * e * 0.8f;
            }
            click_n++;
            break;
        }
        case M_TONE:
            ph += inc_of(tone_hz());
            s = sinp(ph) * 0.7f;
            break;
        default:
            break;
        }
        for (k = 0; k < nst; k++) {             /* the stress: sines nobody hears */
            stress_ph[k] += 12345u + k * 77u;
            acc_stress += sinp(stress_ph[k]) * sinp(stress_ph[k] >> 1);
        }
        s *= lvl;
        if (lr >= 0) { sl = lr == 0 ? s : 0.0f; sr = lr == 1 ? s : 0.0f; }
        else { sl = s * gl; sr = s * gr; }
        l[i] = sl;
        r[i] = sr;
        samples++;
    }
    sink = acc_stress;
}

/* ================================================================ the screen */
static uint16_t fb[FW_SCREEN * FW_SCREEN];
static uint32_t fb_seq, since_draw, frames;
#define C(r, g, b) fwg_rgb(r, g, b)

static char *put(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *putn(char *p, int32_t v)
{
    char t[12];
    int i = 0;
    uint32_t u = v < 0 ? (uint32_t)-v : (uint32_t)v;
    if (v < 0) *p++ = '-';
    do { t[i++] = (char)('0' + u % 10u); u /= 10u; } while (u);
    while (i) *p++ = t[--i];
    *p = 0;
    return p;
}
static void line(int y, const char *s, uint16_t c) { fwg_text(fb, 4, y, s, c); }

static const char *const BTN_SHORT[FW_BUTTONS] = {"-", "+", "F", "S", "E", "L", "D", "G", "H", "V", "A", "Q", "P", "R"};
static const char *const ENC_SHORT[FW_ENCODERS] = {"SEL", "ALG", "K1", "K2", "K3", "K4", "PRE"};

static void page_status(void)
{
    uint16_t bg = C(6, 8, 14), fg = C(220, 220, 214), dim = C(96, 100, 112), lit = C(244, 160, 60), ok = C(90, 210, 120);
    char s[40], *p;
    int i;
    fwg_fill(fb, 0, 0, FW_SCREEN, FW_SCREEN, bg);
    p = put(s, "DIAG  "); put(p, MODE_NAME[st.mode]);
    line(2, s, lit);
    for (i = 0; i < FW_KEYS; i++)               /* the keys, white and black as on the panel */
        fwg_fill(fb, 4 + i * 8, 22, 7, 10, keys_now >> i & 1u ? lit : ((0x54Au >> (i % 12)) & 1u ? C(50, 52, 60) : dim));
    for (i = 0; i < FW_BUTTONS; i++) {          /* the buttons: held lit, a letter each */
        uint16_t c = btns_now >> i & 1u ? lit : C(50, 52, 60);
        fwg_fill(fb, 4 + i * 16, 36, 15, 16, c);
        fwg_text(fb, 8 + i * 16, 36, BTN_SHORT[i], btns_now >> i & 1u ? bg : fg);
    }
    for (i = 0; i < FW_ENCODERS; i++) {         /* each encoder's detents, two columns */
        p = put(s, ENC_SHORT[i]); p = put(p, " "); putn(p, enc_total[i]);
        fwg_text(fb, 4 + (i % 2) * 118, 56 + (i / 2) * 16, s, enc_total[i] ? fg : dim);
    }
    p = put(s, "LVL "); p = putn(p, st.level); p = put(p, " PAN ");
    p = putn(p, st.pan - 50); p = put(p, " CNT "); putn(p, st.counter);
    line(122, s, fg);
    if (st.mode == M_SWEEP) { p = put(s, "SWEEP "); p = putn(p, (int32_t)sweep_s()); put(p, " s"); }
    else if (st.mode == M_CLICK) { p = put(s, "TEMPO "); p = putn(p, bpm()); put(p, " BPM"); }
    else if (st.mode == M_TONE || st.mode == M_LR) { p = put(s, "FREQ "); p = putn(p, (int32_t)tone_hz()); put(p, " Hz"); }
    else if (st.mode == M_KEYS) { p = put(s, "OCT "); putn(p, st.octave); }
    else put(s, "");
    line(138, s, fg);
    /* the audio thread's figures: load (avg, max), calls that came late */
    p = put(s, "LOAD "); p = putn(p, (int32_t)(load_avg / 10u)); p = put(p, "% MAX ");
    p = putn(p, (int32_t)(load_max / 10u)); p = put(p, "% STR "); putn(p, st.stress);
    line(158, s, load_max >= 900u ? C(250, 80, 60) : load_max >= 600u ? lit : ok);
    p = put(s, "LATE "); p = putn(p, (int32_t)late); p = put(p, " CALLS "); putn(p, (int32_t)calls);
    line(174, s, late ? lit : ok);
    p = put(s, "RUNS "); p = putn(p, (int32_t)st.runs); p = put(p, " SAVES "); p = putn(p, (int32_t)st.saves);
    p = put(p, " "); p = putn(p, (int32_t)(samples / RATE)); put(p, "s");
    line(194, s, fg);
    line(216, "ALG:page PLAY:LEDs REC:clr", dim);
}

static void page_colours(void)
{
    static const uint8_t BAR[8][3] = {{255, 255, 255}, {255, 255, 0}, {0, 255, 255}, {0, 255, 0},
                                      {255, 0, 255}, {255, 0, 0}, {0, 0, 255}, {0, 0, 0}};
    int i;
    for (i = 0; i < 8; i++) fwg_fill(fb, i * 30, 0, 30, 180, C(BAR[i][0], BAR[i][1], BAR[i][2]));
    fwg_fill(fb, 0, 180, 240, 60, C(16, 16, 16));
    fwg_text(fb, 8, 190, "COLOURS: W Y C G M R B K", C(220, 220, 220));
    fwg_text(fb, 8, 210, "order as SMPTE bars", C(120, 120, 120));
}

static void page_grad(void)
{
    int x, y;
    for (x = 0; x < 240; x++) {
        uint32_t v = (uint32_t)x * 255u / 239u;
        for (y = 0; y < 50; y++) {
            fb[y * 240 + x] = C(v, 0, 0);
            fb[(y + 50) * 240 + x] = C(0, v, 0);
            fb[(y + 100) * 240 + x] = C(0, 0, v);
            fb[(y + 150) * 240 + x] = C(v, v, v);
        }
    }
    fwg_fill(fb, 0, 200, 240, 40, C(0, 0, 0));
    fwg_text(fb, 8, 212, "R G B GREY: smooth, no bands", C(220, 220, 220));
}

static void page_grid(void)
{
    int x, y;
    uint16_t w = C(255, 255, 255), k = C(0, 0, 0), red = C(255, 0, 0);
    for (y = 0; y < 240; y++)
        for (x = 0; x < 240; x++)
            fb[y * 240 + x] = (x % 20 == 0 || y % 20 == 0) ? w : ((x ^ y) & 1) ? C(60, 60, 60) : k;
    for (x = 0; x < 240; x++) { fb[x] = red; fb[239 * 240 + x] = red; fb[x * 240] = red; fb[x * 240 + 239] = red; }
    fwg_fill(fb, 60, 104, 120, 32, k);
    fwg_text(fb, 64, 112, "240 x 240 GRID", w);
}

static void page_motion(void)
{
    char s[24], *p;
    int x = (int)(frames % 220u);
    fwg_fill(fb, 0, 0, 240, 240, C(8, 8, 12));
    fwg_fill(fb, x, 60, 20, 100, C(244, 160, 60));
    fwg_fill(fb, 0, 170, (int)(frames % 240u), 4, C(120, 200, 255));
    p = put(s, "FRAME "); putn(p, (int32_t)frames);
    fwg_text(fb, 8, 190, s, C(220, 220, 220));
    fwg_text(fb, 8, 210, "smooth = no jumps", C(120, 120, 120));
}

static void draw(void)
{
    switch (st.page) {
    case G_COLOURS: page_colours(); break;
    case G_GRAD: page_grad(); break;
    case G_GRID: page_grid(); break;
    case G_MOTION: page_motion(); break;
    default: page_status(); break;
    }
    frames++;
    fb_seq++;
}

/* ---- render: the controls, the audio, the LEDs, the screen, and the timing of it all */
static void d_render(float *l, float *r, uint32_t n)
{
    uint64_t t0 = fw_clock_us(), t1, budget = (uint64_t)n * 1000000u / RATE;
    uint32_t k, load;
    if (t_last && t0 - t_last > budget * 3u / 2u) late++;
    t_last = t0;
    calls++;

    controls();
    audio(l, r, n);

    leds = (uint64_t)btns_now;                  /* buttons: lit while held; keys: while held, or the chase */
    for (k = 0; k < FW_KEYS; k++) if (keys_now >> k & 1u) leds |= (uint64_t)1 << FW_LED_KEY(k);
    if (chase_on) {
        if ((uint32_t)(samples / (RATE / 10u)) != chase_t) { chase_t = (uint32_t)(samples / (RATE / 10u)); chase_i = (chase_i + 1u) % (FW_KEYS + FW_BUTTONS); }
        leds |= chase_i < FW_KEYS ? (uint64_t)1 << FW_LED_KEY(chase_i) : (uint64_t)1 << (chase_i - FW_KEYS);
        leds |= 1u << FW_BTN_PLAY;
    }

    since_draw += n;
    if (since_draw >= RATE / 30u) { since_draw = 0; draw(); }

    t1 = fw_clock_us();
    load = budget ? (uint32_t)((t1 - t0) * 1000u / budget) : 0;
    if (load > load_max && calls > 4) load_max = load;
    load_avg = (load_avg * 15u + load) / 16u;
}

static const uint16_t *d_screen(uint32_t *seq) { *seq = fb_seq; return fb; }
static uint64_t d_leds(void) { return leds; }
static const char *d_enc_name(uint32_t e)
{
    static const char *const N[FW_ENCODERS] = {"TEST", "PAGE", "LEVEL", "FREQ", "PAN", "STRESS", "COUNTER"};
    return e < FW_ENCODERS ? N[e] : "";
}
static const char *d_enc_text(uint32_t e)
{
    static char t[FW_ENCODERS][16];
    if (e == 0) return MODE_NAME[st.mode];
    if (e == 1) return PAGE_NAME[st.page];
    if (e >= FW_ENCODERS) return "";
    switch (e) {
    case 2: putn(t[e], st.level); break;
    case 3: if (st.mode == M_CLICK) { char *p = putn(t[e], bpm()); put(p, " BPM"); }
            else if (st.mode == M_SWEEP) { char *p = putn(t[e], (int32_t)sweep_s()); put(p, " s"); }
            else { char *p = putn(t[e], (int32_t)tone_hz()); put(p, " Hz"); }
            break;
    case 4: if (st.pan == 50) put(t[e], "C");
            else { char *p = put(t[e], st.pan < 50 ? "L" : "R"); putn(p, st.pan < 50 ? 50 - st.pan : st.pan - 50); }
            break;
    case 5: { char *p = putn(t[e], st.stress); put(p, "%"); } break;
    default: putn(t[e], st.counter); break;
    }
    return t[e];
}
static int32_t d_enc_level(uint32_t e, int *lock)
{
    *lock = 0;
    switch (e) {
    case 0: return st.mode * 32767 / (M_COUNT - 1);
    case 1: return st.page * 32767 / (G_COUNT - 1);
    case 2: return st.level * 32767 / 100;
    case 3: return st.freq * 32767 / 100;
    case 4: return st.pan * 32767 / 100;
    case 5: *lock = st.stress > 0; return st.stress * 32767 / 100;
    case 6: return (int32_t)(((uint32_t)st.counter & 31u) * 32767u / 31u);   /* (a dial that wraps) */
    default: return -1;
    }
}
static uint32_t d_state_get(void *buf, uint32_t cap)
{
    if (cap < sizeof st) return 0;
    memcpy(buf, &st, sizeof st);
    return sizeof st;
}
static int d_state_set(const void *buf, uint32_t n)
{
    uint32_t magic;
    if (n != sizeof st) return -1;
    memcpy(&magic, buf, 4);
    if (magic != MAGIC) return -1;
    memcpy(&st, buf, sizeof st);
    st.runs++;                                  /* (the host loads the state once a start: this counts them) */
    return 0;
}

const fw_core_t fw_core_diag = {
    "diag", "Diagnostics", "FM-1 Vita", "MIT",
    "Tests everything: keys, buttons, knobs, LEDs, screen, audio, CPU headroom.",
    RATE, sizeof st,
    {"OCT -", "OCT +", 0, 0, 0, 0, 0, 0, 0, "SAVE: counts", 0, 0, "PLAY: LED chase", "REC: clear timing"},
    d_init, d_render, d_button, d_key, d_enc, d_screen, d_leds, d_enc_name, d_enc_level, d_state_get, d_state_set,
    0, d_enc_text,
};
