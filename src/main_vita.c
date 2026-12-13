/* SPDX-License-Identifier: MIT */
/* FM-1 Vita: the platform. Runs FM-1 firmwares ported as cores (fw.h) on a PS Vita.
 *   - the firmware menu at start (straight into the last one when there is just one core);
 *   - the chosen core renders on its own thread (CPU 1) into an audio port at the core's own rate (MAIN at 48 kHz,
 *     else BGM), through out_stage (ui.c): MASTER and a peak limiter;
 *     the panel (ui.c) draws at 30 frames a second on the main thread;
 *   - each core's state lives in ux0:data/fm1vita/<id>.state, read when it starts and written a few seconds after
 *     it changes, and when leaving it; MASTER (the volume) in ux0:data/fm1vita/<id>.volume;
 *   - plugins (.suprx, plugin_main.c) from ux0:data/fm1vita/plugins and app0:plugins, beside the built-in cores;
 *   - START + SELECT held for a second: back to the menu.
 * C library: newlib (newlib_glue.c: the heap and the system calls it wants). */
#include <psp2/display.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/audioout.h>
#include <psp2/power.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/io/dirent.h>
#include <psp2/kernel/modulemgr.h>
#include <string.h>
#include "ui.h"

uint64_t fw_clock_us(void) { return sceKernelGetProcessTimeWide(); }

static void trace_id(const char *what, const char *id);

/* ---- audio: renders whichever core is active (none: silence) */
#define GRAIN 512                               /* frames a buffer (~11.6 ms at 44.1 kHz) */
static const fw_core_t *volatile active;
static volatile uint32_t audio_bufs;            /* buffers out so far (the main thread waits on it to swap cores) */
static int16_t pcm[2][GRAIN * 2];

static int audio_thread(SceSize args, void *argp)
{
    static float l[GRAIN], r[GRAIN];
    int port = -1, rate = 0, cur = 0;
    int vols[2] = {SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB};
    (void)args; (void)argp;
    for (;;) {
        const fw_core_t *c = active;
        int want = c ? (int)c->rate : 44100, i;
        if (port < 0 || want != rate) {         /* (a core at another rate: the port again) */
            if (port >= 0) sceAudioOutReleasePort(port);
            port = want == 48000 ? sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, GRAIN, want, SCE_AUDIO_OUT_MODE_STEREO) : -1;
            if (port < 0)                       /* (MAIN: the games' port, 48 kHz only; BGM takes the other rates) */
                port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, GRAIN, want, SCE_AUDIO_OUT_MODE_STEREO);
            if (port < 0) { sceKernelDelayThread(100000); continue; }
            sceAudioOutSetVolume(port, SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH, vols);
            rate = want;
        }
        if (c) {
            static const fw_core_t *traced;
            static int traced_n;
            if (c != traced) { traced = c; traced_n = 0; }
            if (traced_n < 3) trace_id(traced_n == 0 ? "audio: first render of " : "audio: render of ", c->id);
            c->render(l, r, GRAIN);
            if (traced_n < 3) { trace_id("audio: rendered ", c->id); traced_n++; }
            out_stage(l, r, pcm[cur], GRAIN, ui_gain(), rate);   /* MASTER, the limiter (0: silence; the core runs) */
        } else memset(pcm[cur], 0, sizeof pcm[cur]);
        sceAudioOutOutput(port, pcm[cur]);      /* (blocks until the last buffer has gone out) */
        cur ^= 1;
        __atomic_fetch_add(&audio_bufs, 1u, __ATOMIC_ACQ_REL);
    }
    return 0;
}

/* ---- files */
#define DIR "ux0:data/fm1vita"

static int read_file(const char *path, void *buf, int cap)
{
    int fd = sceIoOpen(path, SCE_O_RDONLY, 0), n;
    if (fd < 0) return -1;
    n = sceIoRead(fd, buf, (SceSize)cap);
    sceIoClose(fd);
    return n;
}
static int write_file(const char *path, const void *buf, int n)
{
    int fd, w;
    sceIoMkdir(DIR, 0777);
    fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd < 0) return -1;
    w = sceIoWrite(fd, buf, (SceSize)n);
    sceIoClose(fd);
    return w == n ? 0 : -1;
}
static void path_of(char *out, const char *id, const char *ext)   /* DIR "/" id ext */
{
    const char *d = DIR "/";
    int n = 0;
    while (*d) out[n++] = *d++;
    while (*id && n < 100) out[n++] = *id++;
    while (*ext) out[n++] = *ext++;
    out[n] = 0;
}

/* ---- a trace of the steps, for a crash: ux0:data/fm1vita/trace.txt (the last line is the last step reached) */
static int trace_fd = -1;
static void trace(const char *s)
{
    int n = 0;
    if (trace_fd < 0) {
        sceIoMkdir(DIR, 0777);
        trace_fd = sceIoOpen(DIR "/trace.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
        if (trace_fd < 0) return;
    }
    while (s[n]) n++;
    sceIoWrite(trace_fd, s, (SceSize)n);
    sceIoWrite(trace_fd, "\n", 1);
}
static void trace_id(const char *what, const char *id)
{
    char b[96];
    int n = 0;
    while (*what && n < 60) b[n++] = *what++;
    while (*id && n < 94) b[n++] = *id++;
    b[n] = 0;
    trace(b);
}

/* ---- the state of the core that's running */
#define STATE_MAX 0x110000                      /* (a Felucca-family flash image: 1 MiB + 4 KiB, sent packed) */
static uint8_t saved_state[STATE_MAX], scratch[STATE_MAX];
static uint32_t saved_n;
static int saved_vol = -1;

static void state_load(const fw_core_t *c, uint32_t now)
{
    char path[128];
    int n, rc;
    saved_n = 0;
    if (!c->state_max || c->state_max > STATE_MAX) return;
    path_of(path, c->id, ".state");
    n = read_file(path, scratch, (int)c->state_max);
    if (n <= 0) return;
    rc = c->state_set(scratch, (uint32_t)n);
    if (rc == 0) { memcpy(saved_state, scratch, (size_t)n); saved_n = (uint32_t)n; ui_message("state loaded", now); }
    else ui_message("saved state not readable: defaults", now);
}

static void state_save_if_changed(const fw_core_t *c)
{
    char path[128];
    uint32_t n = 0;
    if (c && c->state_max && c->state_max <= STATE_MAX) n = c->state_get(scratch, c->state_max);
    if (n && (n != saved_n || memcmp(scratch, saved_state, n))) {
        path_of(path, c->id, ".state");
        if (write_file(path, scratch, (int)n) == 0) { memcpy(saved_state, scratch, n); saved_n = n; }
    }
    if (ui_volume() != saved_vol) {             /* MASTER: one per firmware (their levels differ), and the last */
        uint8_t v = (uint8_t)ui_volume();
        if (c) { path_of(path, c->id, ".volume"); write_file(path, &v, 1); }
        if (write_file(DIR "/volume", &v, 1) == 0) saved_vol = v;
    }
}

/* the files the user put in ux0:data/fm1vita/<id>/ (DX7 banks, say), each to the core's import_file */
static uint8_t import_buf[256 * 1024];
static void import_files(const fw_core_t *c, uint32_t now)
{
    char dir[128], path[400];
    SceIoDirent ent;
    int d, taken = 0, n, i, j;
    path_of(dir, c->id, "");
    d = sceIoDopen(dir);
    if (d < 0) return;
    while (sceIoDread(d, &ent) > 0) {
        if (SCE_S_ISDIR(ent.d_stat.st_mode)) continue;
        for (i = 0; dir[i] && i < 200; i++) path[i] = dir[i];
        path[i++] = '/';
        for (j = 0; ent.d_name[j] && i < 398; j++) path[i++] = ent.d_name[j];
        path[i] = 0;
        n = read_file(path, import_buf, (int)sizeof import_buf);
        if (n > 0 && c->import_file(ent.d_name, import_buf, (uint32_t)n) == 0) taken++;
    }
    sceIoDclose(d);
    if (taken) ui_message(taken == 1 ? "1 file loaded" : "files loaded", now);
}

/* the audio thread lets go of the old core before the main thread touches either */
static void wait_audio(void)
{
    uint32_t b = __atomic_load_n(&audio_bufs, __ATOMIC_ACQUIRE);
    int tries = 0;
    while (__atomic_load_n(&audio_bufs, __ATOMIC_ACQUIRE) - b < 2u && tries++ < 50) sceKernelDelayThread(5000);
}

/* ---- the firmwares: the built-in cores (FW_CORES), then the plugins found on the card (fw.h, "plugins").
 * A plugin is loaded once at start to read its name (then unloaded), and again when chosen. */
#define MAX_ENTRIES 48
typedef struct {
    const fw_core_t *core;                      /* built in; for a plugin, while it is loaded */
    int plugin;
    char path[160];
    char id[32], name[48], author[48], license[64], about[128], note[96];
    SceUID uid;
} entry_t;
static entry_t entries[MAX_ENTRIES];
static ui_menu_item_t items[MAX_ENTRIES];
static int n_entries, cur_entry = -1;

static void copy(char *d, const char *s, int cap)
{
    int i;
    for (i = 0; s && s[i] && i < cap - 1; i++) d[i] = s[i];
    d[i] = 0;
}
static void hex(char *d, const char *pre, uint32_t v)
{
    static const char H[] = "0123456789ABCDEF";
    int i = 0, k;
    while (*pre) d[i++] = *pre++;
    d[i++] = '0'; d[i++] = 'x';
    for (k = 28; k >= 0; k -= 4) d[i++] = H[v >> k & 15u];
    d[i] = 0;
}

/* load a plugin's module; its core into *core (0 and the reason in e->note when it can't) */
static SceUID plugin_load(entry_t *e, const fw_core_t **core)
{
    fw_plugin_args_t a;
    uint32_t pv = 0;
    int status = 0;
    SceUID uid;
    *core = 0;
    a.magic = FW_PLUGIN_MAGIC; a.version = FW_PLUGIN_VERSION; a.size = sizeof a;
    a.clock_us = fw_clock_us; a.core = core; a.plugin_version = &pv;
    trace_id("plugin: load ", e->path);
    uid = sceKernelLoadStartModule(e->path, sizeof a, &a, 0, NULL, &status);
    if (uid < 0) { hex(e->note, "can't load this plugin: ", (uint32_t)uid); trace(e->note); return uid; }
    if (!*core) {
        if (pv && pv != FW_PLUGIN_VERSION) copy(e->note, "built for another version of FM-1 Vita", sizeof e->note);
        else hex(e->note, "the plugin refused to start: ", (uint32_t)status);
        trace(e->note);
        sceKernelStopUnloadModule(uid, 0, NULL, 0, NULL, &status);
        return -1;
    }
    return uid;
}
static void plugin_unload(entry_t *e)
{
    int status = 0;
    if (e->uid > 0) { sceKernelStopUnloadModule(e->uid, 0, NULL, 0, NULL, &status); trace_id("plugin: unloaded ", e->id); }
    e->uid = 0;
    e->core = 0;
}

static void scan_plugins(const char *dir)
{
    SceIoDirent ent;
    int d = sceIoDopen(dir), i, j, k;
    if (d < 0) return;
    while (n_entries < MAX_ENTRIES && sceIoDread(d, &ent) > 0) {
        entry_t *e = &entries[n_entries];
        const fw_core_t *c;
        int n;
        for (n = 0; ent.d_name[n]; n++) {}
        if (SCE_S_ISDIR(ent.d_stat.st_mode) || n < 7 || (ent.d_name[n - 1] | 32) != 'x' || (ent.d_name[n - 6] != '.')) continue;
        for (i = 0; dir[i] && i < 100; i++) e->path[i] = dir[i];
        e->path[i++] = '/';
        for (j = 0; ent.d_name[j] && i < 158; j++) e->path[i++] = ent.d_name[j];
        e->path[i] = 0;
        for (k = 0; k < n_entries; k++) {       /* (the same file name in both places: the first) */
            const char *a = entries[k].path, *b = e->path;
            int la = 0, lb = 0;
            while (a[la]) la++;
            while (b[lb]) lb++;
            while (la > 0 && a[la - 1] != '/') la--;
            while (lb > 0 && b[lb - 1] != '/') lb--;
            for (j = 0; a[la + j] && a[la + j] == b[lb + j]; j++) {}
            if (!a[la + j] && !b[lb + j]) break;
        }
        if (k < n_entries) continue;
        e->plugin = 1;
        e->note[0] = 0;
        copy(e->name, ent.d_name, (int)sizeof e->name);
        e->uid = plugin_load(e, &c);
        if (e->uid > 0 && c) {
            copy(e->id, c->id, sizeof e->id); copy(e->name, c->name, sizeof e->name);
            copy(e->author, c->author, sizeof e->author); copy(e->license, c->license, sizeof e->license);
            copy(e->about, c->about, sizeof e->about);
        }
        if (e->uid > 0) plugin_unload(e);
        n_entries++;
    }
    sceIoDclose(d);
}

static void build_entries(void)
{
    int i;
    n_entries = 0;
    for (i = 0; i < FW_CORE_COUNT && n_entries < MAX_ENTRIES; i++, n_entries++) {
        entry_t *e = &entries[n_entries];
        const fw_core_t *c = FW_CORES[i];
        e->core = c; e->plugin = 0; e->uid = 0; e->note[0] = 0;
        copy(e->id, c->id, sizeof e->id); copy(e->name, c->name, sizeof e->name);
        copy(e->author, c->author, sizeof e->author); copy(e->license, c->license, sizeof e->license);
        copy(e->about, c->about, sizeof e->about);
    }
    scan_plugins(DIR "/plugins");               /* ux0:data/fm1vita/plugins: the user's */
    scan_plugins("app0:plugins");               /* (and any the VPK carries) */
    for (i = 0; i < n_entries; i++) {
        entry_t *e = &entries[i];
        items[i].name = e->name; items[i].author = e->author; items[i].license = e->license;
        items[i].about = e->about; items[i].note = e->note; items[i].plugin = e->plugin;
    }
    ui_menu_set(items, n_entries);
}

static int core_start(int i, uint32_t now)     /* 0: running; -1: a plugin that would not load (see its note) */
{
    entry_t *en = &entries[i];
    const fw_core_t *c = en->core;
    char id[32];
    int n;
    active = 0;
    wait_audio();
    if (en->plugin) {
        en->note[0] = 0;
        en->uid = plugin_load(en, &c);
        if (en->uid <= 0 || !c) { en->uid = 0; ui_message("that plugin would not load", now); return -1; }
        en->core = c;
        copy(en->id, c->id, sizeof en->id);
    }
    trace_id("start: ", c->id);
    trace("start: init");
    c->init();
    trace("start: state");
    state_load(c, now);
    {   /* this firmware's MASTER, if it has one (else it keeps the last) */
        char path[128];
        uint8_t v;
        path_of(path, c->id, ".volume");
        if (read_file(path, &v, 1) == 1) { ui_set_volume(v); saved_vol = v; }
    }
    if (c->import_file) { trace("start: files"); import_files(c, now); }
    ui_set_core(c);
    trace("start: running");
    for (n = 0; c->id[n] && n < 31; n++) id[n] = c->id[n];
    write_file(DIR "/last", id, n);
    cur_entry = i;
    active = c;
    return 0;
}

static void core_stop(void)
{
    const fw_core_t *c = active;
    active = 0;
    wait_audio();
    state_save_if_changed(c);
    if (cur_entry >= 0 && entries[cur_entry].plugin) plugin_unload(&entries[cur_entry]);
}

static int last_core(void)
{
    char id[32];
    int n = read_file(DIR "/last", id, 31), i, j;
    if (n <= 0) return -1;
    id[n] = 0;
    for (i = 0; i < n_entries; i++) {
        for (j = 0; entries[i].id[j] && entries[i].id[j] == id[j]; j++) {}
        if (!entries[i].id[j] && !id[j]) return i;
    }
    return -1;
}

/* ---- the screen: two buffers in CDRAM, flipped at vblank */
#define FB_SIZE (((UI_W * UI_H * 4) + 0x3FFFF) & ~0x3FFFF)

static uint32_t now_ms(void) { return (uint32_t)(sceKernelGetProcessTimeWide() / 1000u); }

static int app_thread(SceSize args, void *argp)
{
    SceUID blk[2], th;
    uint32_t *fb[2];
    SceDisplayFrameBuf dfb;
    int cur = 0, i, in_menu, last;
    uint32_t combo_since = 0, last_save = 0;
    int frames_traced = 0;
    uint8_t v;
    (void)args; (void)argp;

    scePowerSetArmClockFrequency(444);         /* (the firmware and the panel share the CPU: give it all) */
    for (i = 0; i < 2; i++) {
        void *base = 0;
        blk[i] = sceKernelAllocMemBlock("fm1vita_fb", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, FB_SIZE, 0);
        if (blk[i] < 0) sceKernelExitProcess(0);
        sceKernelGetMemBlockBase(blk[i], &base);
        fb[i] = base;
    }
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
    if (read_file(DIR "/volume", &v, 1) == 1) ui_set_volume(v);
    saved_vol = ui_volume();

    trace("app: up");
    th = sceKernelCreateThread("fm1vita_audio", audio_thread, 64 + 8, 0x40000, 0, SCE_KERNEL_CPU_MASK_USER_1, 0);
    if (th >= 0) sceKernelStartThread(th, 0, 0);

    trace("app: plugins");
    build_entries();
    last = last_core();
    in_menu = 1;
    if (n_entries == 1 && core_start(0, now_ms()) == 0) in_menu = 0;
    else ui_menu_open(last);

    for (;;) {
        SceCtrlData pad;
        SceTouchData td;
        ui_touches_t t;
        uint32_t now = now_ms(), buttons;

        sceCtrlPeekBufferPositive(0, &pad, 1);
        buttons = pad.buttons;
        t.n = 0;
        if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &td, 1) > 0)
            for (i = 0; i < (int)td.reportNum && i < 8; i++) {   /* (the panel: 1920 x 1088 -> 960 x 544) */
                t.t[t.n].id = td.report[i].id;
                t.t[t.n].x = td.report[i].x / 2;
                t.t[t.n].y = td.report[i].y / 2;
                t.n++;
            }

        if (in_menu) {
            int pick = ui_menu_input(buttons, &t, now);
            if (pick >= 0 && core_start(pick, now) == 0) in_menu = 0;
            ui_menu_draw(fb[cur], UI_W);
        } else {
            if ((buttons & (SCE_CTRL_START | SCE_CTRL_SELECT)) == (SCE_CTRL_START | SCE_CTRL_SELECT)) {
                if (!combo_since) combo_since = now;
                buttons &= ~(unsigned)(SCE_CTRL_START | SCE_CTRL_SELECT);   /* (not PLAY and HOME as well) */
            } else combo_since = 0;
            if (combo_since && now - combo_since > 1000u && n_entries > 1) {
                int was = cur_entry;
                core_stop();
                ui_menu_open(was);
                in_menu = 1;
                combo_since = 0;
            } else {
                ui_input(buttons, pad.lx, pad.ly, pad.rx, pad.ry, &t, now);
                if (now - last_save > 3000u) { state_save_if_changed(active); last_save = now; }
                ui_draw(fb[cur], UI_W);
            }
        }

        dfb.size = sizeof dfb;
        dfb.base = fb[cur];
        dfb.pitch = UI_W;
        dfb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
        dfb.width = UI_W;
        dfb.height = UI_H;
        sceDisplaySetFrameBuf(&dfb, SCE_DISPLAY_SETBUF_NEXTFRAME);
        sceDisplayWaitVblankStartMulti(2);      /* 30 frames a second */
        cur ^= 1;
        if (!in_menu && frames_traced < 2) { trace("app: frame drawn"); frames_traced++; }
        if (in_menu) frames_traced = 0;
    }
    return 0;
}

/* The process's entry. Zeroes .bss itself (the firmwares count on their statics starting at 0, and there is no
 * libc start-up here to do it), then runs the app on a thread of its own with a stack that's ample. */
extern char __bss_start[], __bss_end[];
void fw_run_constructors(void);
int _start(SceSize args, void *argp) __attribute__((used));
int _start(SceSize args, void *argp)
{
    SceUID th;
    char *p;
    for (p = __bss_start; p < __bss_end; p++) *p = 0;
    fw_run_constructors();                      /* (C++ globals in the cores) */
    th = sceKernelCreateThread("fm1vita_main", app_thread, 64 + 32, 0x100000, 0, SCE_KERNEL_CPU_MASK_USER_0, 0);
    if (th < 0) sceKernelExitProcess(0);
    sceKernelStartThread(th, args, argp);
    sceKernelWaitThreadEnd(th, 0, 0);
    sceKernelExitProcess(0);
    return 0;
}
