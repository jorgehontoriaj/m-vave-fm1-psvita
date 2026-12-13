/* SPDX-License-Identifier: MIT */
/* FM-1 Vita: the FM-1's panel on the Vita's 960 x 544 screen, and the firmware menu.
 * Platform-neutral: draws into a 32-bit buffer (A8B8G8R8, as the Vita's display takes it) and turns touches and
 * buttons into the core's panel events. main_vita.c gives it the screen and the input; tests/host_test.c files. */
#pragma once
#include <stdint.h>
#include "fw.h"

#define UI_W 960
#define UI_H 544

/* Vita buttons, as SceCtrlButtons has them (the UI only needs the bits). */
enum {
    UI_SELECT = 0x00000001, UI_START = 0x00000008, UI_UP = 0x00000010, UI_RIGHT = 0x00000020,
    UI_DOWN = 0x00000040, UI_LEFT = 0x00000080, UI_LTRIGGER = 0x00000100, UI_RTRIGGER = 0x00000200,
    UI_TRIANGLE = 0x00001000, UI_CIRCLE = 0x00002000, UI_CROSS = 0x00004000, UI_SQUARE = 0x00008000
};

typedef struct {
    int n;                                      /* touches on the front panel now */
    struct { int id, x, y; } t[8];              /* in screen pixels (0..959, 0..543) */
} ui_touches_t;

/* The core the panel drives (0: none). Lets go of everything the old one was holding first. */
void ui_set_core(const fw_core_t *core);
/* Once a frame: the buttons held, the left and right sticks (0..255, 128 centre), the touches, the time (ms). */
void ui_input(uint32_t buttons, int lx, int ly, int rx, int ry, const ui_touches_t *touch, uint32_t now_ms);
void ui_draw(uint32_t *px, int pitch);
/* A short line under the screen (saved, loaded...), shown for a few seconds. */
void ui_message(const char *s, uint32_t now_ms);

/* MASTER: the FM-1's volume wheel, the port's master volume, 0..100. ui_gain(): what to multiply the core's
 * output by (0 at 0: silence; the core keeps running). */
int ui_volume(void);
void ui_set_volume(int v);
float ui_gain(void);
void out_stage(const float *l, const float *r, int16_t *pcm, int n, float g, int rate);

/* The firmware menu: the host's list (built-in cores, then plugins). menu_input returns the index chosen, or -1.
 * ui_menu_set: the list (kept by the host; its strings must stay); a non-empty `note` is shown in place of the
 * description (a plugin that would not load, say). */
typedef struct {
    const char *name, *author, *license, *about, *note;
    int plugin;
} ui_menu_item_t;
void ui_menu_set(const ui_menu_item_t *items, int n);
void ui_menu_open(int selected);
int ui_menu_input(uint32_t buttons, const ui_touches_t *touch, uint32_t now_ms);
void ui_menu_draw(uint32_t *px, int pitch);
