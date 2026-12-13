/* SPDX-License-Identifier: MIT */
/* FM-1 Vita: what a firmware ("a core") gives the host.
 *
 * Every FM-1 firmware drives the same panel: 27 keys (F3 .. G5), 14 buttons, 7 encoders, a 240 x 240 screen, LEDs
 * on the buttons and keys. A core is a firmware's sound engine and UI with that panel as its only hardware, so
 * the Vita's host (main_vita.c), the desktop test (tests/host_test.c) and any other host can run it unchanged.
 *
 * Rules for a core:
 *   - no files and no threads of its own; libc (newlib) is there, but the audio thread is the only one that may
 *     use it while the core runs (no malloc after init is best);
 *   - render() does all its work: the audio, and its share of the UI and the screen (call your 1 ms tick, your
 *     main loop and your blocks from it, as Quod's engine does). It is called from the audio thread;
 *   - button/key/enc are called from the UI thread: make them atomic or queue them (see cores/tone);
 *   - its state is its own statics; state_get/state_set give it to the host as bytes, which the host keeps in
 *     ux0:data/fm1vita/<id>.state (use your firmware's own backup format if it has one);
 *   - name the core's symbol fw_core_<id> and add a core_<id> function and its id to build.sh (CORES=...);
 *     build.sh writes the list of built-in cores (build/<target>/cores_gen.c). See docs/porting.md.
 *
 * Button ids (the FM-1's): */
#pragma once
#include <stdint.h>

enum { FW_BTN_OCT_DOWN = 0, FW_BTN_OCT_UP = 1, FW_BTN_FX = 2, FW_BTN_SEL = 3, FW_BTN_ENV = 4, FW_BTN_LFO = 5,
       FW_BTN_EDIT = 6, FW_BTN_GLO = 7, FW_BTN_HOME = 8, FW_BTN_SAVE = 9, FW_BTN_ARP = 10, FW_BTN_SEQ = 11,
       FW_BTN_PLAY = 12, FW_BTN_REC = 13, FW_BUTTONS = 14 };
#define FW_KEYS 27                              /* 0 = F3 .. 26 = G5 */
#define FW_ENCODERS 7
#define FW_SCREEN 240
#define FW_LED_KEY(k) (14u + (k))               /* leds(): bit 0..13 the buttons, 14..40 the keys */

typedef struct fw_core {
    const char *id;                             /* short, [a-z0-9_]: the state's file name */
    const char *name, *author, *license, *about;   /* shown in the firmware menu */
    uint32_t rate;                              /* output sample rate: 44100 or 48000 (48000 goes to the MAIN port) */
    uint32_t state_max;                         /* the most state_get() writes (0: the core keeps no state) */
    /* what each button does in this firmware, where it isn't what the panel prints ("" or 0: as printed). The
     * panel prints the FM-1's own legends (FX, SCL, EDIT ...); these show while the button is held. */
    const char *btn_name[FW_BUTTONS];

    void (*init)(void);                         /* also again when the core is chosen once more */
    void (*render)(float *l, float *r, uint32_t n);   /* n frames, -1 .. 1 */
    void (*button)(uint32_t b, int down);
    void (*key)(uint32_t k, int down);
    void (*enc)(uint32_t e, int32_t detents);   /* + clockwise */
    const uint16_t *(*screen)(uint32_t *seq);   /* 240 x 240 RGB565, byte-swapped (the FM-1's panel order); 0: none */
    uint64_t (*leds)(void);
    const char *(*enc_name)(uint32_t e);        /* what encoder e turns now; "": nothing on it */
    int32_t (*enc_level)(uint32_t e, int *lock);   /* where it stands, 0 .. 32767 (-1: no dial); lock: drawn lit.
                                                 * Read by the UI thread each frame: the firmware's live value. */
    uint32_t (*state_get)(void *buf, uint32_t cap);   /* bytes (0: none, or too small) */
    int (*state_set)(const void *buf, uint32_t n);    /* 0: taken */
    /* Optional (0: none). Files the user put in ux0:data/fm1vita/<id>/ (a DX7 .syx bank, say), each handed over
     * at start, after init and state_set, before the first render: 0 taken, -1 not for this core. */
    int (*import_file)(const char *name, const void *data, uint32_t n);
    /* Optional (0: none). The value encoder e shows now, as the firmware writes it ("27s", "Wavetable", "-3 st"),
     * "" for none. With enc_name and enc_level it makes the panel's knob the firmware's: what it turns and
     * where it stands, kept up to date as the firmware changes it (a preset, a page, the sequencer). */
    const char *(*enc_text)(uint32_t e);
} fw_core_t;

/* The host gives the cores a clock: microseconds, monotonic, any start. */
uint64_t fw_clock_us(void);

/* ---- plugins: a core in a module of its own (a .suprx), loaded when it is chosen.
 * The host loads the module with sceKernelLoadStartModule, its argp a fw_plugin_args_t; the module's start
 * (src/plugin_main.c) checks the magic and the version, takes the host's services and writes its core into *core.
 * The plugin imports nothing from the host or the system: everything it needs comes through here. */
#define FW_PLUGIN_MAGIC 0x50314D46u            /* "FM1P" */
#define FW_PLUGIN_VERSION 1u                   /* (fw_core_t's layout and the services below) */
typedef struct fw_plugin_args {
    uint32_t magic, version, size;              /* size: sizeof (fw_plugin_args_t) as the host has it */
    uint64_t (*clock_us)(void);
    const fw_core_t **core;                     /* out: the plugin's core (0: it refused) */
    uint32_t *plugin_version;                   /* out: the version the plugin was built for */
} fw_plugin_args_t;

/* build/<target>/cores_gen.c (written by build.sh): the cores built in */
extern const fw_core_t *const FW_CORES[];
extern const int FW_CORE_COUNT;
