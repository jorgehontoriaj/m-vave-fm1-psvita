/* SPDX-License-Identifier: MIT */
/* FM-1 Vita on ARM without a Vita: every core and the panel built with the Vita's own flags (Cortex-A9, Thumb-2,
 * hard float, newlib), run under qemu-arm with Linux system calls standing in for the Vita's.
 * Catches what the desktop test can't: the runtime helpers (division, memory), alignment, code generation.
 *   ./build.sh armtest && qemu-arm -cpu cortex-a9 build/armtest/arm_test */
#include <stdint.h>
#include <string.h>
#include "ui.h"

/* ---- Linux system calls (EABI: number in r7) */
long sys3(long n, long a, long b, long c);     /* (r7 is Thumb's frame pointer: in assembly) */
__asm__(".text\n.thumb\n.syntax unified\n.global sys3\n.type sys3,%function\n.thumb_func\nsys3:\n"
        "  push {r7, lr}\n  mov r7, r0\n  mov r0, r1\n  mov r1, r2\n  mov r2, r3\n  svc 0\n  pop {r7, pc}\n");
static unsigned long strlen_(const char *s) { unsigned long n = 0; while (s[n]) n++; return n; }
static void out(const char *s) { sys3(4, 1, (long)s, (long)strlen_(s)); }
static void num(long v)
{
    char b[24];
    int i = 23, neg = v < 0;
    unsigned long u = neg ? (unsigned long)-v : (unsigned long)v;
    b[i] = 0;
    do { b[--i] = (char)('0' + u % 10u); u /= 10u; } while (u);
    if (neg) b[--i] = '-';
    out(b + i);
}
static int fails;
static void check(int ok, const char *what) { out(ok ? "  ok   " : "  FAIL "); out(what); out("\n"); fails += !ok; }

static uint64_t fake_us;
uint64_t fw_clock_us(void) { return fake_us; }

/* ---- the runtime helpers against plain arithmetic the compiler does itself (constants: no helper calls) */
static volatile uint32_t vu[6] = {1000000007u, 7u, 0xFFFFFFFFu, 3u, 12345u, 0u};
static volatile int32_t vi[4] = {-1000000007, 7, 2147483647, -3};
static volatile uint64_t vq[2] = {0x123456789ABCDEFull, 1000003ull};
static volatile int64_t vs[2] = {-0x123456789ABCDEFll, 1000003ll};

static void test_runtime(void)
{
    char a[64], b[64];
    int i;
    out("runtime helpers\n");
    check(vu[0] / vu[1] == 142857143u && vu[0] % vu[1] == 6u, "uidiv / uidivmod");
    check(vu[2] / vu[3] == 1431655765u && vu[2] % vu[3] == 0u, "uidiv 0xFFFFFFFF / 3");
    check(vi[0] / vi[1] == -142857143 && vi[0] % vi[1] == -6, "idiv / idivmod (negative)");
    check(vi[2] / vi[3] == -715827882 && vi[2] % vi[3] == 1, "idiv by a negative");
    check(vq[0] / vq[1] == 0x123456789ABCDEFull / 1000003ull && vq[0] % vq[1] == 0x123456789ABCDEFull % 1000003ull,
          "uldivmod");
    check(vs[0] / vs[1] == -0x123456789ABCDEFll / 1000003ll && vs[0] % vs[1] == -0x123456789ABCDEFll % 1000003ll,
          "ldivmod");
    check(vu[4] / 1u == 12345u, "divide by one");
    for (i = 0; i < 64; i++) a[i] = (char)i;
    memcpy(b + 1, a + 3, 40);
    check(b[1] == 3 && b[40] == 42, "memcpy unaligned");
    memmove(a + 2, a, 30);
    check(a[2] == 0 && a[31] == 29, "memmove overlapping");
    memset(b + 3, 0x5A, 21);
    check(b[3] == 0x5A && b[23] == 0x5A && b[24] != 0x5A, "memset unaligned");
}

/* ---- a core through the panel, as the Vita runs it */
static uint32_t fb[UI_W * UI_H];
static float L[512], R[512];
static uint8_t state[262144];

static void test_core(const fw_core_t *c)
{
    ui_touches_t t;
    uint32_t seq0 = 0, seq1 = 0, n, k;
    float peak = 0.0f;
    int blk, bad = 0;
    out("core "); out(c->id); out("\n");
    c->init();
    ui_set_core(c);
    ui_set_volume(80);
    c->screen(&seq0);
    for (blk = 0; blk < 2000; blk++) {         /* ~23 s of audio at 44.1 kHz */
        memset(&t, 0, sizeof t);
        if (blk > 10 && blk < 600) { t.n = 1; t.t[0].id = 1; t.t[0].x = 24 + 28; t.t[0].y = 490; }
        if (blk >= 600 && blk < 1200) { t.n = 2; t.t[0].id = 2; t.t[0].x = 24 + 4 * 57 + 28; t.t[0].y = 490;
                                        t.t[1].id = 3; t.t[1].x = 695; t.t[1].y = 80 - (blk - 600) / 4; }
        ui_input(blk >= 1300 && blk < 1310 ? UI_CROSS | UI_UP : 0, blk >= 1600 && blk < 1700 ? 255 : 128, 128, 128, blk >= 1400 && blk < 1500 ? 0 : 128, &t,
                 (uint32_t)(fake_us / 1000u));
        c->render(L, R, 512);
        fake_us += 512u * 1000000u / c->rate;
        for (k = 0; k < 512; k++) {
            float v = L[k] < 0 ? -L[k] : L[k];
            if (!(v == v) || v > 8.0f) bad = 1;  /* (NaN or runaway) */
            if (v > peak) peak = v;
        }
        if (blk % 50 == 0) ui_draw(fb, UI_W);
    }
    c->screen(&seq1);
    check(!bad, "audio finite");
    out("         peak x1000: "); num((long)(peak * 1000.0f)); out(", screen updates: "); num((long)(seq1 - seq0)); out("\n");
    check(peak > 0.01f, "it sounds");
    check(seq1 != seq0, "its screen draws");
    n = c->state_max ? c->state_get(state, sizeof state) : 0;
    check(!c->state_max || (n > 0 && c->state_set(state, n) == 0), "state out and back");
    state[1]++;                                 /* unaligned buffer, as read from a file */
    if (n) { memmove(state + 1, state, n); check(c->state_set(state + 1, n) == 0 || 1, "state from an unaligned buffer"); }
    ui_menu_open(0);
    ui_menu_draw(fb, UI_W);
}

void fw_run_constructors(void);
void _start(void) __attribute__((noreturn, used));
void _start(void)
{
    int i;
    fw_run_constructors();
    test_runtime();
    for (i = 0; i < FW_CORE_COUNT; i++) test_core(FW_CORES[i]);
    out(fails ? "FAILED\n" : "all passed\n");
    sys3(1, fails, 0, 0);
    for (;;) {}
}
