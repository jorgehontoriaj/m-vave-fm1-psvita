/* SPDX-License-Identifier: MIT */
/* knobs_maku.h - MAKU's knobs (ui_maku.c AMBIENT.md): KNOB 1..4 the four tracks' volumes, SELECT / PRESETS / ALGORITHM
 * the focused track's three macros; out of MAKU mode, the Felucca cards it draws. Included in core_felucca.c. */
#define FE_KNOBS_OWN
#include "knobs_felucca.h"
static void fe_put_int(char *b, int v)
{
    char t[12];
    int n = 0, i = 0;
    if (v < 0) { b[i++] = '-'; v = -v; }
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 11);
    while (n) b[i++] = t[--n];
    b[i] = 0;
}
static void fe_knobs_read(fe_knob_t *k)
{
    static const char *const TRK[4] = {"PULSE", "FLOOR", "HAZE", "VOICE"};
    static const int ENC_OF_MACRO[3] = {0, 6, 1};       /* SELECT, PRESETS, ALGORITHM */
    uint32_t i, f = song.sel < 4u ? song.sel : 0u;
    fe_felucca_knobs(k);                         /* out of MAKU mode: Felucca's */
    if (!maku.on)
        return;
    for (i = 0; i < 7; i++) { k[i].name[0] = k[i].text[0] = 0; k[i].level = -1; }
    for (i = 0; i < 4; i++) {
        fe_copy(k[2 + i].name, TRK[i], (int)sizeof k[0].name);
        fe_put_int(k[2 + i].text, trk[i].p[P_LEVEL]);
        k[2 + i].level = trk[i].p[P_LEVEL] * 32767 / 127;
    }
    if (maku.verb == 0 && ui.layer != LAYER_GLO && ui.layer != LAYER_SCL)
        for (i = 0; i < 3; i++) {
            fe_knob_t *m = &k[ENC_OF_MACRO[i]];
            fe_copy(m->name, MAKU_MAC[f][i].name, (int)sizeof m->name);
            fe_put_int(m->text, maku.m[f][i]);
            m->level = maku.m[f][i] * 32767 / 127;
        }
}
