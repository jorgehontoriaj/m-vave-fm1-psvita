/* SPDX-License-Identifier: MIT */
/* knobs_felucca.h - Felucca and its forks (Skiff, MAKU out of MAKU mode): what SELECT, ALGORITHM and PRESETS do there
 * (ui_input.c), KNOB 1..4 the cards the firmware draws. Included in core_felucca.c, after the firmware.
 *   SELECT     the tempo (Felucca: or what MENU > SELECT sets; Skiff with BPM LOCK: the pages)
 *   ALGORITHM  the selected track
 *   PRESETS    the selected track's sound (the footer's engine and sound) */
static void fe_put_num(char *b, int v)
{
    char t[12];
    int n = 0, i = 0;
    if (v < 0) { b[i++] = '-'; v = -v; }
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 11);
    while (n) b[i++] = t[--n];
    b[i] = 0;
}
static void fe_bpm(fe_knob_t *k)
{
    int v = song.g[G_BPM], lo = GP[G_BPM].min, hi = GP[G_BPM].max;
    fe_copy(k->name, "BPM", (int)sizeof k->name);
    fe_put_num(k->text, v);
    k->level = hi > lo ? (v - lo) * 32767 / (hi - lo) : -1;
}
static void fe_felucca_knobs(fe_knob_t *k)
{
    int i;
    for (i = 0; i < 7; i++) { k[i].name[0] = k[i].text[0] = 0; k[i].level = -1; }
    for (i = 0; i < 4; i++) k[2 + i] = fe_cap[i];
#if defined(FE_SELMODE)                         /* Felucca: MENU > SELECT BPM / PAGE / MODW / VEL */
    if (sel_mode() == SEL_PAGE) {
        fe_copy(k[0].name, "PAGE", (int)sizeof k[0].name);
        fe_copy(k[0].text, ui.home ? "HOME" : fe_page, (int)sizeof k[0].text);
    } else if (sel_mode() == SEL_MODW) {
        fe_copy(k[0].name, "MOD WHEEL", (int)sizeof k[0].name);
    } else if (sel_mode() == SEL_VEL) {
        fe_copy(k[0].name, "VELOCITY", (int)sizeof k[0].name);
        fe_put_num(k[0].text, kb_vel);
        k[0].level = kb_vel * 32767 / 127;
    } else {
        fe_bpm(&k[0]);
    }
#elif defined(FE_SKIFF)                         /* Skiff: the pages, unless BPM LOCK is off (then the tempo) */
    if ((ui_prefs & PREF_BPM_LOCK) && !ui.home) {
        fe_copy(k[0].name, "PAGE", (int)sizeof k[0].name);
        fe_copy(k[0].text, fe_page, (int)sizeof k[0].text);
    } else {
        fe_bpm(&k[0]);
    }
#else
    fe_bpm(&k[0]);
#endif
    fe_copy(k[1].name, "TRACK", (int)sizeof k[1].name);
    fe_put_num(k[1].text, (int)song.sel + 1);
    k[1].level = NTRK > 1 ? (int)song.sel * 32767 / (NTRK - 1) : -1;
    fe_copy(k[6].name, fe_eng[0] ? fe_eng : "SOUND", (int)sizeof k[6].name);
    fe_copy(k[6].text, fe_snd, (int)sizeof k[6].text);
}
#ifndef FE_KNOBS_OWN
static void fe_knobs_read(fe_knob_t *k) { fe_felucca_knobs(k); }
#endif
