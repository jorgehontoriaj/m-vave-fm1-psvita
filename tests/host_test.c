/* SPDX-License-Identifier: MIT */
/* FM-1 Vita, run on a desktop: every core built in, through the same panel (ui.c), driven by a script of touches
 * and buttons; the audio to a WAV per core, the Vita's screen to PPM frames. Checks the port without a Vita.
 *   ./build.sh host && build/host/host_test out [volume] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "ui.h"

uint64_t fw_clock_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
}

static uint32_t fbuf[UI_W * UI_H];

static void save_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    int i;
    fprintf(f, "P6 %d %d 255\n", UI_W, UI_H);
    for (i = 0; i < UI_W * UI_H; i++) {
        unsigned char c[3] = {(unsigned char)fbuf[i], (unsigned char)(fbuf[i] >> 8), (unsigned char)(fbuf[i] >> 16)};
        fwrite(c, 1, 3, f);
    }
    fclose(f);
}
static void put16(FILE *f, int v) { fputc(v & 255, f); fputc(v >> 8 & 255, f); }
static void put32(FILE *f, unsigned v) { put16(f, (int)(v & 0xFFFF)); put16(f, (int)(v >> 16)); }

/* the panel's white keys: pitch 57 from x = 24, the row from y = 444 */
static int white_x(int w) { return 24 + w * 57 + 28; }
#define WHITE_Y 490
#define KNOB1_X 695
#define KNOB_Y 80

static int core_fails;
static void run_core(int ci, const char *dir, int vol)
{
    const fw_core_t *c = FW_CORES[ci];
    const int SECS = 12;
    uint32_t rate = c->rate, block = rate / 60u, seq0 = 0, seq1 = 0;
    float *l = malloc(sizeof(float) * block), *r = malloc(sizeof(float) * block);
    short *pcm = malloc(sizeof(short) * 2 * rate * SECS);
    double peak = 0, raw_peak = 0, sum = 0;
    int frame, n = 0;
    uint32_t i;
    char path[512];
    ui_touches_t t;

    c->init();
    ui_set_core(c);
    ui_set_volume(vol);
    c->screen(&seq0);
    for (frame = 0; frame < SECS * 60; frame++) {
        uint32_t ms = (uint32_t)frame * 1000u / 60u, buttons = 0;
        memset(&t, 0, sizeof t);
        /* hold F3; turn KNOB1 up by touch; glide to C4; then G4 with a black key, and a two-finger chord */
        if (frame >= 30 && frame < 240) { t.n = 1; t.t[0].id = 1; t.t[0].x = white_x(0); t.t[0].y = WHITE_Y; }
        if (frame >= 240 && frame < 260) { t.n = 1; t.t[0].id = 1; t.t[0].x = white_x(0) + (frame - 240) * 57 * 4 / 20; t.t[0].y = WHITE_Y; }
        if (frame >= 260 && frame < 450) { t.n = 1; t.t[0].id = 1; t.t[0].x = white_x(4); t.t[0].y = WHITE_Y; }
        if (frame >= 90 && frame < 150) { int k = t.n++; t.t[k].id = 2; t.t[k].x = KNOB1_X; t.t[k].y = KNOB_Y - (frame - 90) * 2; }
        if (frame >= 450 && frame < 700) {
            t.n = 2; t.t[0].id = 3; t.t[0].x = white_x(6); t.t[0].y = WHITE_Y;
            t.t[1].id = 4; t.t[1].x = 24 + 5 * 57; t.t[1].y = 400;   /* (a black key: between whites 4 and 5) */
        }
        if (frame >= 500 && frame < 520) buttons |= UI_CROSS;      /* SCL held: its function shows */
        ui_input(buttons, frame >= 600 && frame < 640 ? 255 : 128, 128, 128, 128, &t, ms);   /* (the left stick: PRESETS) */
        c->render(l, r, block);
        for (i = 0; i < block; i++)
            if (fabsf(l[i]) > raw_peak) raw_peak = fabsf(l[i]);
        out_stage(l, r, (int16_t *)pcm + n, block, ui_gain(), (int)c->rate);   /* MASTER and the limiter, as main_vita.c */
        for (i = 0; i < block; i++) {
            float a = (float)pcm[n] / 32767.0f;
            if (fabsf(a) > peak) peak = fabsf(a);
            sum += (double)a * a;
            n += 2;
        }
        if (frame == 200 || frame == 510 || frame == SECS * 60 - 1) {
            ui_draw(fbuf, UI_W);
            snprintf(path, sizeof path, "%s/%s_v%d_%04d.ppm", dir, c->id, vol, frame);
            save_ppm(path);
        }
    }
    {
        FILE *f;
        snprintf(path, sizeof path, "%s/%s_vol%d.wav", dir, c->id, vol);
        f = fopen(path, "wb");
        fwrite("RIFF", 1, 4, f); put32(f, 36u + (unsigned)n * 2u); fwrite("WAVEfmt ", 1, 8, f);
        put32(f, 16); put16(f, 1); put16(f, 2); put32(f, rate); put32(f, rate * 4); put16(f, 4); put16(f, 16);
        fwrite("data", 1, 4, f); put32(f, (unsigned)n * 2u); fwrite(pcm, 2, (size_t)n, f); fclose(f);
    }
    {
        static uint8_t st[4096];
        uint32_t sn = c->state_get(st, sizeof st);
        int back = sn ? c->state_set(st, sn) : -99;
        c->screen(&seq1);
        /* restore -1: a core that takes its state only before it plays (the Felucca family), as the host does */
        printf("%-6s vol %3d: out peak %.4f rms %.5f | core peak %.3f | screen updates %u | state %u B, restore %d\n",
               c->id, vol, peak, sqrt(sum / (n / 2)), raw_peak, seq1 - seq0, sn, back);
        if (vol > 0 && !(raw_peak > 0.001f)) { printf("  FAIL %s: silent\n", c->id); core_fails++; }
        if (seq1 == seq0) { printf("  FAIL %s: never drew its screen\n", c->id); core_fails++; }
    }
    free(l); free(r); free(pcm);
}

/* The panel's knobs, both ways. Panel -> firmware: each encoder turned three detents should move what it shows.
 * Firmware -> panel: PRESETS changes the sound (a preset, an engine, a kit) and the other knobs follow it. */
static void show_knobs(const fw_core_t *c, const char *when)
{
    int e, lock;
    printf("    %-9s", when);
    for (e = 0; e < FW_ENCODERS; e++) {
        const char *n = c->enc_name((uint32_t)e), *t = c->enc_text ? c->enc_text((uint32_t)e) : "";
        int32_t l = c->enc_level((uint32_t)e, &lock);
        if (n[0] || l >= 0) printf(" | %.10s=%.10s(%d)", n, t, l < 0 ? -1 : (int)(l * 100 / 32767));
        else printf(" | -");
    }
    printf("\n");
}
static void run_blocks(const fw_core_t *c, int n)
{
    float l[512], r[512];
    while (n--) c->render(l, r, 512);
}
static int knob_tests, knob_fails;
static void test_knobs(const fw_core_t *c)
{
    static const char *const ENC[FW_ENCODERS] = {"SELECT", "ALGORITHM", "KNOB1", "KNOB2", "KNOB3", "KNOB4", "PRESETS"};
    int e, lock, moved = 0, mapped = 0, dir_e[FW_ENCODERS] = {0};
    char before[FW_ENCODERS][64];
    c->init();
    run_blocks(c, 20);
    printf("  %s\n", c->id);
    show_knobs(c, "start");
    for (e = 0; e < FW_ENCODERS; e++) {        /* panel -> firmware, one encoder at a time */
        int32_t l0 = c->enc_level((uint32_t)e, &lock), l1;
        char t0[32];
        snprintf(t0, sizeof t0, "%s", c->enc_text ? c->enc_text((uint32_t)e) : "");
        if (l0 < 0 && !c->enc_name((uint32_t)e)[0]) continue;
        mapped++;
        {                                       /* (toward the side with room: a knob at its top turns down) */
            int step = e == 6 || e <= 1 ? 1 : 3;
            dir_e[e] = l0 > 32767 * 9 / 10 ? -1 : 1;
            c->enc((uint32_t)e, step * dir_e[e]);
        }
        run_blocks(c, 8);
        l1 = c->enc_level((uint32_t)e, &lock);
        if (l1 != l0 || strcmp(t0, c->enc_text ? c->enc_text((uint32_t)e) : "")) moved++;
        else printf("    (%s: shows no change after turning)\n", ENC[e]);
        c->enc((uint32_t)e, (e == 6 || e <= 1 ? -1 : -3) * dir_e[e]);   /* (back) */
        run_blocks(c, 8);
    }
    printf("    panel->firmware: %d of %d mapped encoders follow a turn\n", moved, mapped);
    knob_tests++;
    if (moved < mapped) knob_fails++;
    for (e = 0; e < FW_ENCODERS; e++)
        snprintf(before[e], sizeof before[e], "%s|%s|%d", c->enc_name((uint32_t)e),
                 c->enc_text ? c->enc_text((uint32_t)e) : "", (int)c->enc_level((uint32_t)e, &lock));
    c->enc(6, 1);                               /* firmware -> panel: PRESETS one step */
    run_blocks(c, 30);
    {
        int changed = 0;
        for (e = 0; e < FW_ENCODERS; e++) {
            char now[64];
            if (e == 6) continue;
            snprintf(now, sizeof now, "%s|%s|%d", c->enc_name((uint32_t)e), c->enc_text ? c->enc_text((uint32_t)e) : "",
                     (int)c->enc_level((uint32_t)e, &lock));
            if (strcmp(now, before[e])) changed++;
        }
        show_knobs(c, "PRESETS+1");
        printf("    firmware->panel: %d other knobs changed with the firmware's PRESETS\n", changed);
    }
}

int main(int argc, char **argv)   /* exit status: 0 when every core sounds, draws and shows its knobs both ways */
{
    const char *dir = argc > 1 ? argv[1] : ".";
    int vol = argc > 2 ? atoi(argv[2]) : 80, i;
    char path[512];
    if (ui_volume() != 80) {
        printf("  FAIL: default MASTER is %d, expected 80\n", ui_volume());
        core_fails++;
    }
    ui_set_volume(35);
    if (fabsf(ui_gain() - 0.98f) > 0.02f) {
        printf("  FAIL: MASTER 35 gain is %.4f, expected 0.98\n", ui_gain());
        core_fails++;
    }
    ui_set_volume(60);
    if (fabsf(ui_gain() - 2.88f) > 0.02f) {
        printf("  FAIL: MASTER 60 gain is %.4f, expected 2.88\n", ui_gain());
        core_fails++;
    }
    ui_set_volume(80);
    if (fabsf(ui_gain() - 5.12f) > 0.02f) {
        printf("  FAIL: MASTER 80 gain is %.4f, expected 5.12\n", ui_gain());
        core_fails++;
    }
    ui_set_volume(vol);
    {                                           /* the menu, as the host fills it (built-in cores here) */
        static ui_menu_item_t it[64];
        for (i = 0; i < FW_CORE_COUNT && i < 64; i++) {
            it[i].name = FW_CORES[i]->name; it[i].author = FW_CORES[i]->author; it[i].license = FW_CORES[i]->license;
            it[i].about = FW_CORES[i]->about; it[i].note = ""; it[i].plugin = 0;
        }
        ui_menu_set(it, FW_CORE_COUNT);
    }
    ui_menu_open(0);
    ui_menu_draw(fbuf, UI_W);
    snprintf(path, sizeof path, "%s/menu.ppm", dir);
    save_ppm(path);
    for (i = 0; i < FW_CORE_COUNT; i++) run_core(i, dir, vol);
    printf("knobs, both ways\n");
    for (i = 0; i < FW_CORE_COUNT; i++) test_knobs(FW_CORES[i]);
    printf("knob test: %d cores, %d with an encoder that shows no change\n", knob_tests, knob_fails);
    printf(core_fails || knob_fails ? "FAILED\n" : "all passed\n");
    return core_fails || knob_fails;
}
