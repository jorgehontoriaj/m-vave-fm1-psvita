#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Copy a Felucca-family firmware tree and add two read-only hooks to its knob drawing.

    fe_patch.py <repo> <out-tree>

FE_CARD(slot, label, value, unit, ratio)  is called where the firmware draws one of its four knob cards;
FE_CARD_CLEAR()                           where it starts drawing them (only for UIs that skip empty cards).
Both are declared in cores/felucca/fe_hooks.h (force-included); nothing else in the firmware changes.
The list of what was changed is written to <out-tree>/FE_PATCH.txt (GPL-3.0 s.5a: modified files are marked).
"""
import os, shutil, sys

src, out = sys.argv[1], sys.argv[2]
if os.path.exists(out):
    shutil.rmtree(out)
shutil.copytree(src, out, ignore=shutil.ignore_patterns('.git'), symlinks=True)
done = []


def patch(rel, after, insert, within=None, count=1):
    p = os.path.join(out, rel)
    if not os.path.exists(p):
        return False
    s = open(p, encoding='utf-8', errors='surrogateescape').read()
    start = s.index(within) if within else 0
    i = s.index(after, start)
    j = i + len(after)
    s = s[:j] + insert + s[j:]
    open(p, 'w', encoding='utf-8', errors='surrogateescape').write(s)
    done.append('%s: %s' % (rel, insert.strip()))
    return True


# Felucca, Skiff, MAKU: one draw_column() per card
dc = 'firmware/src/ui_draw.c'
if os.path.exists(os.path.join(out, dc)) and 'static void draw_column(' in open(os.path.join(out, dc)).read():
    patch(dc, 'card_mot_next = 0;', ' FE_CARD(c, label, val, unit, ratio);', within='static void draw_column(')

# Felucca, Skiff, MAKU: the footer's engine, sound and page names (SELECT / ALGORITHM / PRESETS on the panel)
if os.path.exists(os.path.join(out, dc)):
    t_ = open(os.path.join(out, dc)).read()
    for y in ('19', 'ly'):
        a = 'x = cv_text_fit(x, %s, &AF_S, ename, T_THEME, T_BG, 80);' % y
        if 'static void draw_foot(void)' in t_ and a in t_[t_.index('static void draw_foot(void)'):]:
            patch(dc, a, ' FE_FOOT(ename, pn, ti);', within='static void draw_foot(void)')
            break

# X0X: draw_knobs() in app/ui.c
x = 'firmware/src/app/ui.c'
if os.path.exists(os.path.join(out, 'firmware/src/seq/tb3po.c')):
    patch(x, 'cv_begin(240, KNOB_H, C_BLACK);', ' FE_CARD_CLEAR();', within='static void draw_knobs(void)')
    patch(x, 'text_c(cx, vc(&FONT_M, 30, 34), &FONT_M, v, C_WHITE);', ' FE_CARD(i, SN[i], v, "", -1);',
          within='static void draw_knobs(void)')
    patch(x, 'pref_value_of(r, val, num, unit);',
          ' FE_CARD(i, caps_of(pref_name(r)), num, unit, d->max ? val * 1000 / d->max : -1);',
          within='static void draw_knobs(void)')

# TRIBE: draw_knobs() in tribe/ui.c
t = 'firmware/src/tribe/ui.c'
if os.path.exists(os.path.join(out, t)):
    patch(t, 'cv_begin(240, KNOB_H, C_BLACK);', ' FE_CARD_CLEAR();', within='static void draw_knobs(void)')
    patch(t, 'draw_one:\n        {', ' FE_CARD(i, lab, val, "", (int32_t)(u * 1000.0f));', within='static void draw_knobs(void)')

open(os.path.join(out, 'FE_PATCH.txt'), 'w').write(
    'Modified for FM1 Vita (knob hooks for the host panel):\n' + '\n'.join(done) + '\n')
print('\n'.join(done) or 'no hooks')
