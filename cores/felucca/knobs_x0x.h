/* SPDX-License-Identifier: MIT */
/* knobs_x0x.h - X0X's master knobs (app/ui.c ui_knobs): SELECT the page (with HOME held the tempo), ALGORITHM the
 * part, PRESETS the pattern (of the part on a part's screen, else of all five). KNOB 1..4: the cards it draws. */
static void fe_put_num(char *b, int v)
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
    int i, part, c, p, cp = cur_page();
    for (i = 0; i < 7; i++) { k[i].name[0] = k[i].text[0] = 0; k[i].level = -1; }
    for (i = 0; i < 4; i++) k[2 + i] = fe_cap[i];
    if (ui.btn & (1u << B_HOME)) {
        fe_copy(k[0].name, "BPM", (int)sizeof k[0].name);
        fe_put_num(k[0].text, (int)(seq.bpm + 0.5f));
        k[0].level = (int)((seq.bpm - 20.0f) * 32767.0f / 255.0f);
    } else {
        fe_copy(k[0].name, "PAGE", (int)sizeof k[0].name);
        if (pg.n > 0 && cp >= 0 && cp < pg.n) {
            fe_copy(k[0].text, pg.title[cp], (int)sizeof k[0].text);
            k[0].level = pg.n > 1 ? cp * 32767 / (pg.n - 1) : -1;
        }
    }
    fe_copy(k[1].name, "PART", (int)sizeof k[1].name);
    fe_copy(k[1].text, PART_N[ui.part % NPARTS], (int)sizeof k[1].text);
    k[1].level = ui.part * 32767 / (NPARTS - 1);
    part = part_view() ? ui.part : PART_909;
    c = seq_cue_of(&seq, part);
    p = c >= 0 ? c : seq.ppat[part];
    fe_copy(k[6].name, part_view() ? "PATTERN" : "PATTERN ALL", (int)sizeof k[6].name);
    fe_put_num(k[6].text, p + 1);
    if (c >= 0 && c != seq.ppat[part]) {                /* cued: it starts at the bar */
        int n = 0;
        while (k[6].text[n]) n++;
        fe_copy(k[6].text + n, " NEXT", (int)sizeof k[6].text - n);
    }
    k[6].level = p * 32767 / (NPAT - 1);
}
