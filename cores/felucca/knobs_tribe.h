/* SPDX-License-Identifier: MIT */
/* knobs_tribe.h - TRIBE's master knobs (tribe/ui.c): SELECT, PRESETS and ALGORITHM do what GLO assigns them
 * (VOLUME, DJ FILTER, DJ RESO, FX1/FX2 AMOUNT, BPM: slots 1, 2, 3). KNOB 1..4: the cards it draws. */
static void fe_knobs_read(fe_knob_t *k)
{
    static const int ENC_OF_SLOT[4] = {-1, 0, 6, 1};   /* slot 1 SELECT, 2 PRESETS, 3 ALGORITHM (slot 0: MASTER) */
    char b[40];
    int i;
    for (i = 0; i < 7; i++) { k[i].name[0] = k[i].text[0] = 0; k[i].level = -1; }
    for (i = 0; i < 4; i++) k[2 + i] = fe_cap[i];
    for (i = 1; i < 4; i++) {
        fe_knob_t *e = &k[ENC_OF_SLOT[i]];
        int v = knob_value(i);
        b[0] = 0;
        assign_text(i, b);
        fe_copy(e->name, b, (int)sizeof e->name);
        b[0] = 0;
        knob_text(i, b);
        fe_copy(e->text, b, (int)sizeof e->text);
        e->level = (v < 0 ? 0 : v > 127 ? 127 : v) * 32767 / 127;
    }
}
