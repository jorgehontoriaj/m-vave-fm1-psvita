/* SPDX-License-Identifier: MIT */
/* fe_hooks.h - force-included into a Felucca-family build: the knob-card hooks tools/fe_patch.py adds */
#ifndef FE_HOOKS_H
#define FE_HOOKS_H
#include <stdint.h>
void fe_card(int32_t slot, const char *label, const char *val, const char *unit, int32_t ratio);
void fe_card_clear(void);
#define FE_CARD(s, l, v, u, r) fe_card((int32_t)(s), (l), (v), (u), (int32_t)(r))
#define FE_CARD_CLEAR() fe_card_clear()
void fe_foot(const char *engine, const char *sound, const char *page);
#define FE_FOOT(e, s, p) fe_foot((e), (s), (p))
/* newlib (the Vita plugin) has no POSIX clocks: the emulator's timing helper gets one from newlib_glue.c */
#include <time.h>
#ifndef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 4
int clock_gettime(clockid_t id, struct timespec *ts);
#endif
#endif
