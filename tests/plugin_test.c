/* SPDX-License-Identifier: MIT */
/* A plugin's objects as the Vita loads them, run under qemu-arm: the host's side of the contract (fw.h,
 * "plugins": the args, module_start, the core it gives back, module_stop), then the core through a few seconds
 * of keys and knobs. Linked with the plugin's own objects (build.sh plugintest). */
#include <stdint.h>
#include <string.h>
#include "fw.h"

long sys3(long n, long a, long b, long c);
__asm__(".text\n.thumb\n.syntax unified\n.global sys3\n.type sys3,%function\n.thumb_func\nsys3:\n"
        "  push {r7, lr}\n  mov r7, r0\n  mov r0, r1\n  mov r1, r2\n  mov r2, r3\n  svc 0\n  pop {r7, pc}\n");
static void out(const char *s) { long n = 0; while (s[n]) n++; sys3(4, 1, (long)s, n); }
static void num(long v) { char b[24]; int i = 23; unsigned long u = v < 0 ? -v : v; b[i] = 0;
    do b[--i] = (char)('0' + u % 10); while (u /= 10); if (v < 0) b[--i] = '-'; out(b + i); }
static uint64_t t;
static uint64_t host_clock(void) { return t; }
int module_start(uint32_t args, void *argp);
int module_stop(uint32_t args, void *argp);
static float L[512], R[512];
static uint8_t st[300000] __attribute__((section(".data"))) = {1};   /* (.data: module_start zeroes .bss, ours too) */

void _start(void) __attribute__((noreturn, used));
void _start(void)
{
    const fw_core_t *c = 0;
    uint32_t pv = 0, n;
    fw_plugin_args_t a = {FW_PLUGIN_MAGIC, FW_PLUGIN_VERSION, sizeof a, host_clock, &c, &pv};
    fw_plugin_args_t bad = a;
    int rc, b, k, fails = 0, lock;
    float peak = 0;
    bad.version = 99;
    rc = module_start(sizeof bad, &bad);
    out(rc == 1 && !c && pv == FW_PLUGIN_VERSION ? "  ok   refuses another version\n" : "  FAIL refuses another version\n");
    rc = module_start(sizeof a, &a);
    if (rc != 0 || !c) { out("  FAIL module_start\n"); sys3(1, 1, 0, 0); }
    out("  ok   module_start: "); out(c->id); out(" ("); out(c->name); out(")\n");
    c->init();
    for (b = 0; b < 400; b++) {
        if (b == 150) for (k = 0; k < 3; k++) c->key((uint32_t)k * 4, 1);   /* (after any boot screen) */
        if (b == 200) c->enc(2, 5);
        if (b == 350) for (k = 0; k < 3; k++) c->key((uint32_t)k * 4, 0);
        c->render(L, R, 512);
        t += 512u * 1000000u / c->rate;
        for (k = 0; k < 512; k++) { float v = L[k] < 0 ? -L[k] : L[k]; if (v > peak) peak = v; if (v != v) fails++; }
    }
    if (!(peak > 0.01f)) fails++;
    out(peak > 0.01f && !fails ? "  ok   it sounds, peak x1000 " : "  FAIL sound, peak x1000 "); num((long)(peak * 1000)); out("\n");
    out("  ok   KNOB1: "); out(c->enc_name(2)); out(" = "); out(c->enc_text ? c->enc_text(2) : ""); out(" ("); num(c->enc_level(2, &lock)); out(")\n");
    n = c->state_get(st, sizeof st);
    if (n && c->state_set(st, n) == 0) {       /* a core that takes its state while running */
        out("  ok   state out and back, bytes "); num((long)n); out("\n");
        out(module_stop(0, 0) == 0 ? "  ok   module_stop\n" : "  FAIL module_stop\n");
    } else {   /* one that takes it only before it plays (Felucca family): as the host does on the next launch.
                * (Here .data is not reloaded as the Vita does: fine for those cores, whose state lives in .bss.) */
        uint32_t n2;
        const fw_core_t *c2 = 0;
        fw_plugin_args_t a2 = {FW_PLUGIN_MAGIC, FW_PLUGIN_VERSION, sizeof a2, host_clock, &c2, &pv};
        out(module_stop(0, 0) == 0 ? "  ok   module_stop\n" : "  FAIL module_stop\n");
        if (module_start(sizeof a2, &a2) != 0 || !c2) { out("  FAIL module_start again\n"); sys3(1, 1, 0, 0); }
        c2->init();
        rc = n ? c2->state_set(st, n) : -1;
        for (b = 0; b < 200; b++) { c2->render(L, R, 512); t += 512u * 1000000u / c2->rate; }
        n2 = c2->state_get(st + 150000, 150000);
        out(n && rc == 0 && n2 ? "  ok   state out, a new start, back in: bytes " : "  FAIL state, bytes "); num((long)n);
        out(" -> "); num((long)n2); out("\n");
        if (!(n && rc == 0 && n2)) fails++;
        out(module_stop(0, 0) == 0 ? "  ok   module_stop\n" : "  FAIL module_stop\n");
    }
    sys3(1, fails, 0, 0);
    for (;;) {}
}
