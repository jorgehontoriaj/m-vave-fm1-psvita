/* SPDX-License-Identifier: MIT */
/* FM-1 Vita: the panel (see ui.h), laid out as the M-VAVE FM-1 is.
 *
 *   +----------------------------------------------------------------------------------+
 *   | MASTER   SELECT     +-------------+    KNOB1  KNOB2  KNOB3  KNOB4                |
 *   |   (o)      (o)      |             |     (o)    (o)    (o)    (o)                 |
 *   | PRESETS  ALGORITHM  |  240 x 240  |    [FX ][SCL][ENV][LFO][EDIT][GLO]           |
 *   |   (o)      (o)      |   at 1.25x  |    [HOME][SAVE][ARP][SEQ][PLAY][REC]         |
 *   |  [OCT-]  [OCT+]     +-------------+                                              |
 *   |  ( ) ( ) ( )   ( ) ( )   ( ) ( ) ( )   ...  the black keys, a row of pills        |
 *   | ( )( )( )( )( )( )( )( )( )( )( )( )( )( )( )( )   the white keys, F3 .. G5          |
 *   +----------------------------------------------------------------------------------+
 *
 * MASTER is the FM-1's volume wheel: here the port's master volume. The rest is the firmware's.
 * Touch: press keys and buttons (several fingers; a finger glides along the keys); drag a knob up or right.
 * Pad: L/R OCT-/OCT+, START PLAY, SELECT HOME, triangle FX, square SEQ, circle REC, cross SCL;
 *      D-pad left/right picks a knob, up/down turns it a detent, the right stick turns it smoothly;
 *      the left stick steps PRESETS: a push, a step (up or right: the next). */
#include "ui.h"

typedef struct {
    uint8_t h, adv, first, last;
    const uint8_t *rows;
} qfont_t;
#include "quod_font.h"                          /* Terminus 8 x 16 (SIL OFL 1.1), from Quod's gen/ */

/* ---- the panel as printed */
static const char *const BTN_HW[FW_BUTTONS] = {"OCT-", "OCT+", "FX", "SCL", "ENV", "LFO", "EDIT", "GLO",
                                               "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC"};
static const char *const ENC_HW[FW_ENCODERS] = {"SELECT", "ALGORITHM", "KNOB1", "KNOB2", "KNOB3", "KNOB4", "PRESETS"};
#define MASTER 7                                /* (the volume wheel, after the seven encoders) */
static const uint8_t BLACK_KEY[12] = {0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0};   /* from F */

static const struct { uint32_t vita; uint8_t btn; } PAD_MAP[] = {
    {UI_LTRIGGER, FW_BTN_OCT_DOWN}, {UI_RTRIGGER, FW_BTN_OCT_UP}, {UI_START, FW_BTN_PLAY}, {UI_SELECT, FW_BTN_HOME},
    {UI_TRIANGLE, FW_BTN_FX}, {UI_SQUARE, FW_BTN_SEQ}, {UI_CIRCLE, FW_BTN_REC}, {UI_CROSS, FW_BTN_SEL},
};
#define PAD_N (int)(sizeof PAD_MAP / sizeof PAD_MAP[0])

/* ---- geometry (Vita pixels) */
#define SCR_X 330                               /* the screen: 240 at 1.25x */
#define SCR_Y 24
#define SCR_S 300
#define KNOB_R 27
#define TRAY_X 658                              /* the twelve buttons */
#define TRAY_Y 150
#define BTN_W 42
#define BTN_H 54
#define BTN_GAP 4
#define KB_X 14                                 /* the keyboard's well */
#define KB_Y 354
#define KB_W 932
#define KB_H 182
#define PILL_W 44
#define WROW_Y 444                              /* white pills */
#define WROW_H 84
#define BROW_Y 362                              /* black pills */
#define BROW_H 74
#define KEY_X0 24
#define KEY_PITCH 57                            /* 16 white keys: 24 .. 936 */

typedef struct { int x, y, w, h; } rect_t;

static const fw_core_t *S;

/* knob centres: 0..6 the encoders, 7 MASTER */
static void knob_xy(int e, int *x, int *y)
{
    static const int16_t XY[8][2] = {{236, 80}, {236, 204}, {695, 80}, {765, 80}, {835, 80}, {905, 80},
                                     {92, 204}, {92, 80}};
    *x = XY[e][0]; *y = XY[e][1];
}

static int btn_rect(int b, rect_t *r)
{
    if (b == FW_BTN_OCT_DOWN || b == FW_BTN_OCT_UP) {
        r->x = b == FW_BTN_OCT_DOWN ? 38 : 166; r->y = 276; r->w = 120; r->h = 38;
        return 1;
    }
    {
        int i = b - 2, row = i / 6, col = i % 6;   /* FX SCL ENV LFO EDIT GLO / HOME SAVE ARP SEQ PLAY REC */
        r->x = TRAY_X + 8 + col * (BTN_W + BTN_GAP);
        r->y = TRAY_Y + 8 + row * (BTN_H + 8);
        r->w = BTN_W; r->h = BTN_H;
    }
    return 1;
}

static int white_index(int k)
{
    int i, n = 0;
    for (i = 0; i < k; i++) n += !BLACK_KEY[i % 12];
    return n;
}
static int key_cx(int k)                        /* a pill's centre */
{
    if (!BLACK_KEY[k % 12]) return KEY_X0 + white_index(k) * KEY_PITCH + KEY_PITCH / 2;
    return KEY_X0 + (white_index(k - 1) + 1) * KEY_PITCH;
}

static int in_rect(const rect_t *r, int x, int y) { return x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h; }

/* what is under a point: 0 nothing, 1 + key, 100 + button, 200 + knob (207 MASTER) */
static int hit(int x, int y)
{
    rect_t r;
    int k, b, e;
    if (y >= KB_Y) {
        int black = y < (BROW_Y + BROW_H + WROW_Y) / 2;
        for (k = 0; k < FW_KEYS; k++) {
            int dx = x - key_cx(k);
            if (BLACK_KEY[k % 12] != black) continue;
            if (dx >= -KEY_PITCH / 2 && dx < KEY_PITCH / 2) return 1 + k;
        }
        return 0;
    }
    for (b = 0; b < FW_BUTTONS; b++)
        if (btn_rect(b, &r) && in_rect(&r, x, y)) return 100 + b;
    for (e = 0; e < 8; e++) {
        int cx, cy, dx, dy, rr = KNOB_R + 16;
        knob_xy(e, &cx, &cy);
        dx = x - cx; dy = y - cy;
        if (dx * dx + dy * dy <= rr * rr) return 200 + e;
    }
    return 0;
}

/* ---- MASTER */
static volatile int volume = 60;
int ui_volume(void) { return volume; }
void ui_set_volume(int v) { volume = v < 0 ? 0 : v > 100 ? 100 : v; }
/* MASTER: a square law up to +18 dB (x8) at 100, 0 dB near 35. The firmwares leave the FM-1's headroom (its codec
 * drives a headphone amp; their peaks sit at -10..-25 dBFS), quiet on the Vita's speakers: out_stage's limiter keeps
 * the boost from clipping */
float ui_gain(void) { float g = (float)volume * 0.01f; return g * g * 8.0f; }
static volatile int limiting;                   /* out_stage's gain reduction, dB (the MASTER label shows it) */

/* gain, then a peak limiter at -1 dBFS (instant attack, ~120 ms release), then 16 bits: the audio thread's last step */
void out_stage(const float *l, const float *r, int16_t *pcm, int n, float g, int rate)
{
    static float gr = 1.0f;
    const float ceil = 0.891f, rel = 1.0f / (0.12f * (float)(rate > 0 ? rate : 48000));
    float least = 1.0f;
    int i;
    for (i = 0; i < n; i++) {
        float a = l[i] * g, b = r[i] * g, m, need;
        if (a != a || b != b) a = b = 0.0f;     /* (a NaN from a firmware: silence, not a click) */
        m = (a < 0 ? -a : a) > (b < 0 ? -b : b) ? (a < 0 ? -a : a) : (b < 0 ? -b : b);
        need = m > ceil ? ceil / m : 1.0f;
        if (need < gr) gr = need;
        else gr += (1.0f - gr) * rel;
        if (gr < least) least = gr;
        a *= gr * 32767.0f;
        b *= gr * 32767.0f;
        pcm[2 * i] = (int16_t)(a > 32767.0f ? 32767 : a < -32767.0f ? -32767 : (int)a);
        pcm[2 * i + 1] = (int16_t)(b > 32767.0f ? 32767 : b < -32767.0f ? -32767 : (int)b);
    }
    {   /* dB of the reduction, roughly (20*log10): enough for a label */
        int db = 0;
        float x = least;
        while (x < 0.891f && db < 40) { x *= 1.122f; db++; }
        limiting = db;
    }
}

/* ---- holding: a key or a button can be held by several sources (fingers, the pad) */
static uint8_t key_hold[FW_KEYS], btn_hold[FW_BUTTONS];
static int last_btn = -1;                       /* (its function shows under the screen while held) */

static void key_press(int k, int down)
{
    if (!S) return;
    if (down) { if (key_hold[k]++ == 0) S->key((uint32_t)k, 1); }
    else if (key_hold[k] && --key_hold[k] == 0) S->key((uint32_t)k, 0);
}
static void btn_press(int b, int down)
{
    if (!S) return;
    if (down) { if (btn_hold[b]++ == 0) S->button((uint32_t)b, 1); last_btn = b; }
    else if (btn_hold[b] && --btn_hold[b] == 0) S->button((uint32_t)b, 0);
}
static void turn(int e, int d)
{
    if (e == MASTER) ui_set_volume(volume + d * 2);
    else if (S) S->enc((uint32_t)e, d);
}

/* ---- touches: each finger holds what it first touched (a key follows the finger along the keyboard) */
#define DRAG_PX 16                              /* pixels of drag a detent (a choice wants a sure step) */
static struct { int used, id, what, lx, ly, acc; } fing[8];

static void touch_begin(int i, int id, int x, int y)
{
    int w = hit(x, y);
    fing[i].used = 1; fing[i].id = id; fing[i].what = w; fing[i].lx = x; fing[i].ly = y; fing[i].acc = 0;
    if (w >= 1 && w < 100) key_press(w - 1, 1);
    else if (w >= 100 && w < 200) btn_press(w - 100, 1);
}
static void touch_move(int i, int x, int y)
{
    int w = fing[i].what;
    if (w >= 1 && w < 100) {                    /* (a glide along the keys: the new key first, then let go) */
        int n = hit(x, y);
        if (n >= 1 && n < 100 && n != w) { key_press(n - 1, 1); key_press(w - 1, 0); fing[i].what = n; }
    } else if (w >= 200) {
        int d;
        fing[i].acc += (x - fing[i].lx) - (y - fing[i].ly);
        d = fing[i].acc / DRAG_PX;
        if (d) { turn(w - 200, d); fing[i].acc -= d * DRAG_PX; }
    }
    fing[i].lx = x; fing[i].ly = y;
}
static void touch_end(int i)
{
    int w = fing[i].what;
    if (w >= 1 && w < 100) key_press(w - 1, 0);
    else if (w >= 100 && w < 200) btn_press(w - 100, 0);
    fing[i].used = 0;
}

static void release_all(void)
{
    int i;
    for (i = 0; i < 8; i++) if (fing[i].used) touch_end(i);
    for (i = 0; i < FW_KEYS; i++) while (key_hold[i]) key_press(i, 0);
    for (i = 0; i < FW_BUTTONS; i++) while (btn_hold[i]) btn_press(i, 0);
}

/* ---- the pad */
static uint32_t pad_last, rep_at, rep_n;
static int sel_enc = 2, stick_acc;              /* (KNOB1 first) */
static uint32_t last_ms;
static char msg[64];
static uint32_t msg_until;

void ui_message(const char *s, uint32_t now_ms)
{
    int i;
    for (i = 0; s[i] && i < (int)sizeof msg - 1; i++) msg[i] = s[i];
    msg[i] = 0;
    msg_until = now_ms + 3000u;
}

void ui_set_core(const fw_core_t *core)
{
    release_all();
    S = core;
    pad_last = 0xFFFFFFFFu;                     /* (buttons still held from the menu don't press anything) */
    last_btn = -1;
}

/* a stick as a stepper: pushed past the edge, a step; held there, more after a pause, slowly; back to the
 * middle, ready again. v: -128 .. 127 (up or right +). */
typedef struct { int dir; uint32_t next, n; } stepper_t;
static int stepper(stepper_t *s, int v, uint32_t now)
{
    int dir = v > 80 ? 1 : v < -80 ? -1 : 0;
    if (!dir) { if (v < 40 && v > -40) s->dir = 0; return 0; }   /* (hysteresis: re-armed near the middle) */
    if (dir != s->dir) { s->dir = dir; s->n = 0; s->next = now + 450u; return dir; }
    if ((int32_t)(now - s->next) >= 0) { s->n++; s->next = now + (s->n > 6 ? 120u : 220u); return dir; }
    return 0;
}

void ui_input(uint32_t buttons, int lx, int ly, int rx, int ry, const ui_touches_t *t, uint32_t now)
{
    uint32_t pressed = buttons & ~pad_last, released = pad_last & ~buttons;
    uint32_t dt = last_ms ? now - last_ms : 0;
    int i, j, v, d;
    static const uint8_t SEL_ORDER[8] = {7, 0, 2, 3, 4, 5, 6, 1};   /* D-pad: left block, then the right */
    static stepper_t presets;
    last_ms = now;

    for (i = 0; i < PAD_N; i++) {
        if (pressed & PAD_MAP[i].vita) btn_press(PAD_MAP[i].btn, 1);
        if (released & PAD_MAP[i].vita && btn_hold[PAD_MAP[i].btn]) btn_press(PAD_MAP[i].btn, 0);
    }
    if (pressed & (UI_LEFT | UI_RIGHT)) {
        for (i = 0; i < 8 && SEL_ORDER[i] != sel_enc; i++) {}
        i = (i + (pressed & UI_RIGHT ? 1 : 7)) % 8;
        sel_enc = SEL_ORDER[i];
    }
    /* D-pad up/down: a detent a press; held, it repeats after a pause, slowly at first, then faster */
    if (pressed & (UI_UP | UI_DOWN)) {
        turn(sel_enc, pressed & UI_UP ? 1 : -1);
        rep_at = now + 450u;
        rep_n = 0;
    } else if (buttons & (UI_UP | UI_DOWN) && (int32_t)(now - rep_at) >= 0) {
        turn(sel_enc, buttons & UI_UP ? 1 : -1);
        rep_n++;
        rep_at = now + (rep_n < 8 ? 160u : rep_n < 24 ? 80u : 40u);
    }
    pad_last = buttons;

    /* the left stick: PRESETS, a step at a time (up or right: the next) */
    {
        int sy = 128 - ly, sx = lx - 128;       /* (the axis pushed further counts) */
        d = stepper(&presets, (sy < 0 ? -sy : sy) >= (sx < 0 ? -sx : sx) ? sy : sx, now);
        if (d && S) S->enc(6, d);
    }

    /* the right stick: the knob picked, from a crawl near the middle to ~25 detents a second at the edge */
    v = (128 - ry) + (rx - 128) / 2;
    if (v > 30 || v < -30) {
        int m = v > 0 ? v - 30 : v + 30;        /* 0 .. ~98 */
        stick_acc += m * (m > 0 ? m : -m) * (int)dt / 380;
        if (stick_acc >= 1000 || stick_acc <= -1000) {
            turn(sel_enc, stick_acc / 1000);
            stick_acc %= 1000;
        }
    } else stick_acc = 0;

    for (j = 0; j < 8; j++) {                   /* touches: ended or moved, then begun */
        int found = 0;
        if (!fing[j].used) continue;
        for (i = 0; i < t->n; i++)
            if (t->t[i].id == fing[j].id) { found = 1; touch_move(j, t->t[i].x, t->t[i].y); break; }
        if (!found) touch_end(j);
    }
    for (i = 0; i < t->n; i++) {
        int known = 0;
        for (j = 0; j < 8; j++) if (fing[j].used && fing[j].id == t->t[i].id) { known = 1; break; }
        if (known) continue;
        for (j = 0; j < 8; j++) if (!fing[j].used) { touch_begin(j, t->t[i].id, t->t[i].x, t->t[i].y); break; }
    }
}

/* ================================================================ drawing */
static uint32_t *P;
static int PITCH;

#define RGB(r, g, b) (0xFF000000u | (uint32_t)(b) << 16 | (uint32_t)(g) << 8 | (uint32_t)(r))
#define C_BG RGB(30, 31, 34)                    /* around the synth */
#define C_BODY RGB(92, 95, 101)                 /* the FM-1's grey */
#define C_BODY_HI RGB(104, 107, 113)
#define C_TRAY RGB(64, 66, 71)
#define C_WELL RGB(60, 61, 66)
#define C_BEZEL RGB(10, 10, 12)
#define C_LABEL RGB(226, 227, 230)
#define C_DIM RGB(160, 162, 168)
#define C_LIT RGB(244, 160, 60)                 /* the LEDs (amber) */
#define C_KNOB RGB(38, 39, 42)
#define C_KNOB_RIM RGB(24, 24, 26)
#define C_BTN RGB(84, 86, 92)
#define C_BTN_HI RGB(118, 120, 127)
#define C_PILL RGB(110, 90, 91)
#define C_PILL_EDGE RGB(74, 60, 61)
#define C_PILL_LINE RGB(140, 118, 119)
#define C_PILL_HELD RGB(150, 126, 127)

static uint32_t mix(uint32_t a, uint32_t b, int t)  /* t/256 of b */
{
    uint32_t r = ((a & 255u) * (256u - (uint32_t)t) + (b & 255u) * (uint32_t)t) >> 8;
    uint32_t g = ((a >> 8 & 255u) * (256u - (uint32_t)t) + (b >> 8 & 255u) * (uint32_t)t) >> 8;
    uint32_t bl = ((a >> 16 & 255u) * (256u - (uint32_t)t) + (b >> 16 & 255u) * (uint32_t)t) >> 8;
    return RGB(r, g, bl);
}

static void fill(int x, int y, int w, int h, uint32_t c)
{
    int i, j;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > UI_W) w = UI_W - x;
    if (y + h > UI_H) h = UI_H - y;
    for (j = 0; j < h; j++) {
        uint32_t *row = P + (y + j) * PITCH + x;
        for (i = 0; i < w; i++) row[i] = c;
    }
}
static void pset(int x, int y, uint32_t c)
{
    if ((unsigned)x < UI_W && (unsigned)y < UI_H) P[y * PITCH + x] = c;
}
static void rrect(int x, int y, int w, int h, int r, uint32_t c)   /* a rounded rectangle */
{
    int j;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    for (j = 0; j < h; j++) {
        int inset = 0, dy = j < r ? r - j : j >= h - r ? j - (h - r - 1) : 0;
        if (dy) {                               /* how far in the corner's arc is on this row */
            int dx = r;
            while (dx > 0 && (dx - 1) * (dx - 1) + dy * dy > r * r) dx--;
            inset = r - dx;
        }
        fill(x + inset, y + j, w - 2 * inset, 1, c);
    }
}
static void disk(int cx, int cy, int r, uint32_t c)
{
    int x, y;
    for (y = -r; y <= r; y++)
        for (x = -r; x <= r; x++)
            if (x * x + y * y <= r * r + r) pset(cx + x, cy + y, c);
}
static void ring(int cx, int cy, int r0, int r1, uint32_t c)
{
    int x, y;
    for (y = -r1; y <= r1; y++)
        for (x = -r1; x <= r1; x++) {
            int d = x * x + y * y;
            if (d <= r1 * r1 + r1 && d >= r0 * r0) pset(cx + x, cy + y, c);
        }
}
static void line(int x0, int y0, int x1, int y1, uint32_t c)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = -(y1 > y0 ? y1 - y0 : y0 - y1), sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (;;) {
        int e2;
        pset(x0, y0, c); pset(x0 + 1, y0, c); pset(x0, y0 + 1, c); pset(x0 + 1, y0 + 1, c);
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}
static int text(int x, int y, const char *s, uint32_t c)
{
    for (; *s; s++, x += 8) {
        int ch = (uint8_t)*s, r, b;
        const uint8_t *g;
        if (ch < 32 || ch > 126) ch = '?';
        g = QFONT_S_ROWS[ch - 32];
        for (r = 0; r < 16; r++)
            if (g[r])
                for (b = 0; b < 8; b++)
                    if (g[r] & 0x80 >> b) pset(x + b, y + r, c);
    }
    return x;
}
/* the panel's printed legends: the font at 3/4 height, as small print */
static void small(int x, int y, const char *s, uint32_t c)
{
    for (; *s; s++, x += 7) {
        int ch = (uint8_t)*s, r, b;
        const uint8_t *g;
        if (ch < 32 || ch > 126) ch = '?';
        g = QFONT_S_ROWS[ch - 32];
        for (r = 0; r < 12; r++) {
            uint8_t row = g[r * 4 / 3 + 1];
            for (b = 0; b < 8; b++)
                if (row & 0x80 >> b) pset(x + b * 7 / 8, y + r, c);
        }
    }
}
static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void text_c(int cx, int y, const char *s, uint32_t c) { text(cx - slen(s) * 4, y, s, c); }
static void small_c(int cx, int y, const char *s, uint32_t c) { small(cx - slen(s) * 7 / 2, y, s, c); }

/* sine of a in 1/4096 of a turn, Q14 (Bhaskara: plenty for a dial) */
static int isin(int a)
{
    int neg = 0, x;
    a &= 4095;
    if (a >= 2048) { a -= 2048; neg = 1; }
    x = a * (2048 - a);
    x = (int)((int64_t)4 * x * 16384 / (5 * 2048 * 2048 / 4 - x));
    return neg ? -x : x;
}
static int icos(int a) { return isin(a + 1024); }

/* "HEAVEN / HELL" -> "Heaven/Hell" */
static void title(const char *s, char *out, int cap)
{
    int i, n = 0, start = 1;
    for (i = 0; s[i] && n < cap - 1; i++) {
        char ch = s[i];
        if (ch == ' ' && (s[i + 1] == '/' || (i > 0 && s[i - 1] == '/'))) continue;
        if (!start && ch >= 'A' && ch <= 'Z') ch = (char)(ch + 32);
        out[n++] = ch;
        start = ch == ' ' || ch == '/';
    }
    out[n] = 0;
}

static void draw_screen(void)
{
    uint32_t seq;
    const uint16_t *fb = S ? S->screen(&seq) : 0;
    int x, y;
    rrect(SCR_X - 14, SCR_Y - 14, SCR_S + 28, SCR_S + 28, 12, C_BEZEL);
    if (!fb) return;
    for (y = 0; y < SCR_S; y++) {
        const uint16_t *src = fb + (y * 4 / 5) * FW_SCREEN;
        uint32_t *dst = P + (SCR_Y + y) * PITCH + SCR_X;
        for (x = 0; x < SCR_S; x++) {
            uint32_t v = src[x * 4 / 5], r, g, b;
            v = (v >> 8 | v << 8) & 0xFFFFu;   /* (byte-swapped, as the FM-1's panel takes it) */
            r = v >> 11; g = v >> 5 & 63u; b = v & 31u;
            dst[x] = RGB(r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2);
        }
    }
}

static void draw_knob(int e)
{
    int cx, cy, lock = 0, lvl, a, k;
    char t[24];
    const char *name = "";
    knob_xy(e, &cx, &cy);
    if (e == MASTER) lvl = volume * 32767 / 100;
    else if (S) { lvl = S->enc_level((uint32_t)e, &lock); name = S->enc_name((uint32_t)e); }
    else lvl = -1;

    small_c(cx, cy - KNOB_R - 26, e == MASTER ? "MASTER" : ENC_HW[e], C_LABEL);
    if (e == sel_enc) ring(cx, cy, KNOB_R + 9, KNOB_R + 11, C_LIT);
    if (lvl >= 0)                               /* where it stands: a row of dots around it */
        for (k = -1536, a = -1536 + (int)((int64_t)lvl * 3072 / 32767); k <= 1536; k += 128) {
            int ax = cx + isin(k) * (KNOB_R + 6) / 16384, ay = cy - icos(k) * (KNOB_R + 6) / 16384;
            disk(ax, ay, 1, k <= a ? (lock ? C_LIT : C_LABEL) : C_TRAY);
        }
    disk(cx + 2, cy + 3, KNOB_R, mix(C_BODY, RGB(0, 0, 0), 90));   /* its shadow */
    disk(cx, cy, KNOB_R, C_KNOB_RIM);
    disk(cx, cy, KNOB_R - 3, C_KNOB);
    disk(cx - 4, cy - 5, KNOB_R - 12, mix(C_KNOB, RGB(255, 255, 255), 14));   /* a little light on top */
    a = lvl >= 0 ? -1536 + (int)((int64_t)lvl * 3072 / 32767) : 0;
    line(cx + isin(a) * 6 / 16384, cy - icos(a) * 6 / 16384, cx + isin(a) * (KNOB_R - 5) / 16384,
         cy - icos(a) * (KNOB_R - 5) / 16384, RGB(240, 240, 240));

    if (e == MASTER) {                          /* what it turns: the volume, or the firmware's parameter */
        char v[16] = "VOL ";
        int n = volume;
        if (!n) { small_c(cx, cy + KNOB_R + 10, "MUTE", C_LIT); return; }
        if (n >= 100) { v[4] = '1'; v[5] = '0'; v[6] = '0'; v[7] = 0; }
        else if (n >= 10) { v[4] = (char)('0' + n / 10); v[5] = (char)('0' + n % 10); v[6] = 0; }
        else { v[4] = (char)('0' + n); v[5] = 0; }
        if (limiting >= 3) {                    /* the limiter is working hard: say so (turn it down) */
            int j = 0;
            while (v[j]) j++;
            v[j++] = ' '; v[j++] = 'L'; v[j++] = 'I'; v[j++] = 'M'; v[j] = 0;
            small_c(cx, cy + KNOB_R + 10, v, C_LIT);
        } else
            small_c(cx, cy + KNOB_R + 10, v, C_DIM);
        return;
    }
    {
        int narrow = e >= 2 && e <= 5, maxc = narrow ? 9 : 17, k;
        const char *val = S && S->enc_text ? S->enc_text((uint32_t)e) : "";
        char vb[24];
        title(name, t, (int)sizeof t);
        if (slen(t) > maxc) t[maxc] = 0;
        text_c(cx, cy + KNOB_R + 8, t, lock ? C_LIT : RGB(196, 198, 204));
        for (k = 0; val && val[k] && k < (narrow ? 10 : 20); k++) vb[k] = val[k];
        vb[k] = 0;
        if (vb[0]) small_c(cx, cy + KNOB_R + 24, vb, C_LIT);   /* the firmware's value, as it writes it */
    }
}

static void draw_buttons(uint64_t leds)
{
    int b;
    rect_t r;
    rrect(TRAY_X, TRAY_Y, 6 * BTN_W + 5 * BTN_GAP + 16, 2 * BTN_H + 8 + 16, 8, C_TRAY);
    rrect(30, 268, 264, 54, 8, C_TRAY);         /* OCT- OCT+ */
    for (b = 0; b < FW_BUTTONS; b++) {
        int lit, held;
        btn_rect(b, &r);
        lit = (int)(leds >> b & 1u);
        held = btn_hold[b] != 0;
        rrect(r.x, r.y + 2, r.w, r.h, 4, RGB(40, 41, 45));
        rrect(r.x, r.y, r.w, r.h - 1, 4, held ? C_BTN_HI : C_BTN);
        if (lit) { rrect(r.x + 1, r.y + 1, r.w - 2, r.h - 3, 4, mix(C_BTN, C_LIT, 70)); fill(r.x + 6, r.y + 4, r.w - 12, 3, C_LIT); }
        small_c(r.x + r.w / 2, r.y + (r.h - 12) / 2, BTN_HW[b], lit ? RGB(255, 236, 210) : C_LABEL);
    }
}

static void draw_keys(uint64_t leds)
{
    int k;
    rrect(KB_X, KB_Y, KB_W, KB_H, 12, C_WELL);
    for (k = 0; k < FW_KEYS; k++) {
        int black = BLACK_KEY[k % 12], lit = (int)(leds >> (14 + k) & 1u), held = key_hold[k] != 0;
        int cx = key_cx(k), y = black ? BROW_Y : WROW_Y, h = black ? BROW_H : WROW_H;
        uint32_t c = held ? C_PILL_HELD : C_PILL;
        if (lit) c = mix(c, C_LIT, 120);
        rrect(cx - PILL_W / 2 + 1, y + 3, PILL_W, h, PILL_W / 2, C_PILL_EDGE);   /* its shadow */
        rrect(cx - PILL_W / 2, y, PILL_W, h, PILL_W / 2, c);
        fill(cx - 1, y + 14, 3, h - 28, lit ? mix(C_PILL_LINE, C_LIT, 160) : C_PILL_LINE);   /* the ridge */
    }
}

void ui_draw(uint32_t *px, int pitch)
{
    uint64_t leds = S ? S->leds() : 0;
    int e;
    P = px;
    PITCH = pitch;
    fill(0, 0, UI_W, UI_H, C_BG);
    rrect(4, 4, UI_W - 8, UI_H - 8, 20, C_BODY);
    fill(24, 6, UI_W - 48, 1, C_BODY_HI);       /* the top edge catching the light */
    draw_screen();
    for (e = 0; e < 8; e++) draw_knob(e);
    draw_buttons(leds);
    draw_keys(leds);
    {                                           /* under the screen: the maker's line, or a message */
        char t[48] = "FM-1  ";
        int i, n = 6;
        const char *nm = S ? S->name : "";
        for (i = 0; nm[i] && n < 46; i++) t[n++] = (char)(nm[i] >= 'a' && nm[i] <= 'z' ? nm[i] - 32 : nm[i]);
        t[n] = 0;
        if (msg[0] && (int32_t)(last_ms - msg_until) < 0) small_c(SCR_X + SCR_S / 2, SCR_Y + SCR_S + 16, msg, C_LIT);
        else small_c(SCR_X + SCR_S / 2, SCR_Y + SCR_S + 16, t, C_DIM);
    }
    if (last_btn >= 0 && btn_hold[last_btn] && S && S->btn_name[last_btn] && S->btn_name[last_btn][0]) {
        char t[40];
        int i, n = 0;
        for (i = 0; BTN_HW[last_btn][i]; i++) t[n++] = BTN_HW[last_btn][i];
        t[n++] = ':'; t[n++] = ' ';
        for (i = 0; S->btn_name[last_btn][i] && n < 39; i++) t[n++] = S->btn_name[last_btn][i];
        t[n] = 0;
        small(TRAY_X + 8, TRAY_Y + 2 * BTN_H + 8 + 24, t, C_LIT);
    }
}

/* ================================================================ the firmware menu */
static int menu_sel, menu_top;
static uint32_t menu_pad = 0xFFFFFFFFu;
static int menu_touch_id = -1, menu_touch_item = -1;
static uint32_t menu_rep_at;

#define MENU_Y0 72
#define MENU_ROW 54
#define MENU_ROWS 8                             /* (72 + 8 x 54 = 504: the hint below) */

static void menu_follow(void)
{
    if (menu_sel < menu_top) menu_top = menu_sel;
    if (menu_sel >= menu_top + MENU_ROWS) menu_top = menu_sel - MENU_ROWS + 1;
}

static const ui_menu_item_t *menu_items;
static int menu_n;
void ui_menu_set(const ui_menu_item_t *items, int n) { menu_items = items; menu_n = n; }
#define MENU_COUNT (menu_n > 0 ? menu_n : 1)

void ui_menu_open(int selected)
{
    release_all();
    S = 0;
    menu_sel = selected < 0 || selected >= MENU_COUNT ? 0 : selected;
    menu_top = 0;
    menu_follow();
    menu_pad = 0xFFFFFFFFu;
    menu_touch_id = -1;
}

int ui_menu_input(uint32_t buttons, const ui_touches_t *t, uint32_t now)
{
    uint32_t pressed = menu_pad == 0xFFFFFFFFu ? 0 : buttons & ~menu_pad;
    int i;
    menu_pad = buttons;
    if (pressed & (UI_UP | UI_DOWN)) {          /* a step a press; held, it repeats */
        menu_sel = (menu_sel + (pressed & UI_DOWN ? 1 : MENU_COUNT - 1)) % MENU_COUNT;
        menu_rep_at = now + 400u;
    } else if (buttons & (UI_UP | UI_DOWN) && (int32_t)(now - menu_rep_at) >= 0) {
        if (buttons & UI_DOWN && menu_sel < MENU_COUNT - 1) menu_sel++;
        if (buttons & UI_UP && menu_sel > 0) menu_sel--;
        menu_rep_at = now + 120u;
    }
    menu_follow();
    if (pressed & (UI_CROSS | UI_START)) return menu_sel;
    /* touch: lift the finger on the firmware you put it down on (a drag up or down scrolls instead) */
    if (menu_touch_id >= 0) {
        int found = -1;
        for (i = 0; i < t->n; i++) if (t->t[i].id == menu_touch_id) found = i;
        if (found < 0) {
            int it = menu_touch_item;
            menu_touch_id = -1;
            if (it >= 0) return it;
        } else {
            int row = (t->t[found].y - MENU_Y0) / MENU_ROW, it = menu_top + row;
            if (t->t[found].y < MENU_Y0 - 10 && menu_top > 0) { menu_top--; menu_touch_item = -1; }
            else if (t->t[found].y > MENU_Y0 + MENU_ROWS * MENU_ROW + 10 && menu_top + MENU_ROWS < MENU_COUNT) { menu_top++; menu_touch_item = -1; }
            else if (it != menu_touch_item) menu_touch_item = -1;   /* (moved off it: no choice) */
        }
    } else if (t->n > 0) {
        int y = t->t[0].y - MENU_Y0, it = y >= 0 ? menu_top + y / MENU_ROW : -1;
        menu_touch_id = t->t[0].id;
        menu_touch_item = y >= 0 && y < MENU_ROWS * MENU_ROW && it < MENU_COUNT && t->t[0].x > 40 && t->t[0].x < UI_W - 40 ? it : -1;
        if (menu_touch_item >= 0) menu_sel = menu_touch_item;
    }
    return -1;
}

void ui_menu_draw(uint32_t *px, int pitch)
{
    int i;
    P = px;
    PITCH = pitch;
    fill(0, 0, UI_W, UI_H, C_BG);
    rrect(4, 4, UI_W - 8, UI_H - 8, 20, C_BODY);
    text(48, 30, "FM-1 VITA", C_LABEL);
    text(136, 30, "choose a firmware", C_DIM);
    {
        char n[16] = {0};
        int k = 0, v = MENU_COUNT;
        if (v >= 10) n[k++] = (char)('0' + v / 10);
        n[k++] = (char)('0' + v % 10);
        text(UI_W - 64 - 8 * (k + 10), 30, n, C_DIM);
        text(UI_W - 64 - 8 * 10 + 8, 30, "firmwares", C_DIM);
    }
    for (i = menu_top; i < menu_n && i < menu_top + MENU_ROWS; i++) {
        const ui_menu_item_t *c = &menu_items[i];
        int y = MENU_Y0 + (i - menu_top) * MENU_ROW, x;
        rrect(40, y, UI_W - 80, MENU_ROW - 6, 8, i == menu_sel ? C_BTN_HI : C_TRAY);
        if (i == menu_sel) fill(40, y + 8, 4, MENU_ROW - 22, C_LIT);
        x = text(60, y + 5, c->name, i == menu_sel ? C_LIT : C_LABEL);
        text(x + 16, y + 5, c->author, C_DIM);
        text(UI_W - 60 - slen(c->license) * 8, y + 5, c->license, C_DIM);
        if (c->plugin) small(UI_W - 60 - slen(c->license) * 8 - 64, y + 7, "PLUGIN", C_LIT);
        {
            char a[100];
            int k;
            const char *ab = c->note && c->note[0] ? c->note : c->about;
            for (k = 0; ab[k] && k < 99; k++) a[k] = ab[k];
            a[k] = 0;
            if (k > 102) a[102] = 0;
            text(60, y + 25, a, c->note && c->note[0] ? RGB(250, 110, 90) : i == menu_sel ? C_LABEL : C_DIM);
        }
    }
    if (menu_top > 0) text(UI_W / 2 - 4, MENU_Y0 - 18, "^", C_LIT);
    if (menu_top + MENU_ROWS < MENU_COUNT) text(UI_W / 2 - 4, MENU_Y0 + MENU_ROWS * MENU_ROW - 4, "v", C_LIT);
    small(48, UI_H - 28, "D-pad + X, or touch: play it.   In a firmware, hold START + SELECT: back here.", C_DIM);
}
