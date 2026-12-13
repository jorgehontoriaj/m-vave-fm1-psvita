# Third-party code in FM-1 Vita

FM-1 Vita's own code (`src/`, `cores/`, `tests/`, `tools/`, `scripts/`) is MIT (`../LICENSE`). The firmwares and
libraries built into `fm1vita.vpk` keep their own licences:

| Part | Licence | Source (the commit built) |
| --- | --- | --- |
| **Lunar Modulator** (ip2k): the app (`sim/web/src`), its engines, sequencer, modulation, state code | MIT (`lunar-modulator/LICENSE-lunar-modulator.txt`) | https://github.com/ip2k/lunar-modulator @ `1552b4a53f1d3f22b54bbc5e60fa98eaaa524c6e`, built with `FM1_GPL_MODS=0`: none of its GPL modules (Acid Bass, Comet Kit, Crater Kit, Drawbar, Trio, Phase Bend) is in the VPK |
| ↳ msfa (Raph Levien, Google): FM6's DX7 core | Apache-2.0 (`lunar-modulator/LICENSE-msfa.txt`); unmodified, upstream has no NOTICE file | google/music-synthesizer-for-android, vendored in Lunar's `engines/third_party/msfa` |
| ↳ Mutable Instruments' Plaits, Braids, Rings, Clouds, stmlib (Émilie Gillet) | MIT (`lunar-modulator/LICENSE-mutable-instruments.txt`) | vendored in Lunar's `engines/third_party/mutable` |
| ↳ Airwindows (Chris Johnson), Schwung modules Sophie (Matt Estela) and PSX Verb (Charles Vestal), Movy | MIT (`lunar-modulator/LICENSE-*.txt`) | vendored in Lunar's `engines/third_party` |
| ↳ Spleen fonts (Frederic Cambus) | BSD-2-Clause (`lunar-modulator/LICENSE-spleen.txt`) | vendored in Lunar's `sim/web/third_party/spleen` |
| **Quod** (Kip DeCastro): `src/`, `engine/`, `gen/` only (nothing of its `fm1/`, which is GPL) | MIT (`Quod-MIT.txt`) | https://github.com/tulpasoftworks/quod @ `5ea36b56f278256a37427b5ed771ef1ebdf0ebc6` |
| **Haunted FM-1** (David Ryan): Half-Light, Midnight Route, Untrue Step, Voicemail, Worn Tape | MIT (`haunted-fm1/LICENSE.txt`) | https://github.com/davidpryan/haunted-fm1 @ `bd031d3722c5e3432392b6e60979379ad2bead1c` |
| **fm1-base** (Charles Vestal, Leo Kuroshita and others): `include/plat.h`, `include/plat_uid.h`, `include/fastmath.h`, `device/gfx.c`, `tools/gen_font.py` (the Haunted firmwares' platform and screen) | **MPL-2.0** (`fm1-base/LICENSE-MPL-2.0.txt`) | https://github.com/charlesvestal/fm1-base @ `f5e3afdd4fe2162fc8ec5f362ecf053d7add8fcc`; the files used are also in this repository, unchanged, under `third_party/fm1-base/` |
| Terminus (Dimitar Toshkov Zhekov), Barlow (The Barlow Project Authors) fonts | SIL OFL 1.1 (`Terminus-OFL.txt`, `fm1-base/Terminus-LICENSE.txt`, `fm1-base/Barlow-OFL.txt`) | via Quod's `gen/` and fm1-base's `assets/fonts` |
| newlib, libgcc, libstdc++ (the C/C++ runtime linked into the VPK) | newlib's BSD-style licences; libgcc and libstdc++ under the GPL with the GCC Runtime Library Exception (which allows them in a program under any licence) | the arm-none-eabi toolchain (Debian/Ubuntu `gcc-arm-none-eabi`, `libnewlib-arm-none-eabi`) |

"M-VAVE" and "FM-1" are their owners' names. None of these firmwares, nor FM-1 Vita, is made or endorsed by M-VAVE.
No M-VAVE firmware or code is in FM-1 Vita.

## Plugins (`.suprx`, distributed separately)

The plugins are **GPL-3.0** programs: each is a GPL firmware built with FM-1 Vita's (MIT) adapter. They are not part
of `fm1vita.vpk`. Each release ships them in `fm1vita-plugins-<version>.zip`, with the GPL-3.0 text, each
firmware's licences and attributions and `NOTICE-plugins.txt`, and their complete corresponding source in
`fm1vita-plugins-src-<version>.zip` (`scripts/package-release.sh`).

| Plugin | Firmware | Source (the commit built) |
| --- | --- | --- |
| `lunargpl.suprx` | Lunar Modulator with `FM1_GPL_MODS=1` (MIT + its GPL-3.0 modules) | https://github.com/ip2k/lunar-modulator @ `1552b4a53f1d3f22b54bbc5e60fa98eaaa524c6e` |
| `felucca.suprx` | Felucca | https://github.com/hugelton/Felucca @ `f5b8b5d84fa322ec662f8918d78701a7366345d9` |
| `x0x.suprx` | X0X | https://github.com/charlesvestal/fm1-x0x @ `7badd547e28feddd5b6b2890f08699213cf50bac` |
| `tribe.suprx` | TRIBE | https://github.com/apiel/fm1-tribe @ `29664b28c9d8b8eb043de0739bf9dd64869958c4` |
| `skiff.suprx` | Skiff | https://github.com/illuminus5/skiff @ `8df2d05dd7ded400a22a272ad514db3619814a8b` |
| `maku.suprx` | MAKU | https://github.com/okumurari2/maku @ `fa6d95aa4c28941d06c724385ed8bb96a880e8c9` |

The Felucca-family firmwares are GPL-3.0-only as a whole, with parts under MIT, MPL-2.0, Apache-2.0 and CC0 that
each firmware's `LICENSING.md` lists (shipped in the plugins package). FM-1 Vita changes nothing in those firmwares beyond the read-only knob hooks that `tools/fe_patch.py` adds to a
copy at build time (listed in each copy's `FE_PATCH.txt`). The GPL-3.0 text: `GPL-3.0.txt`.
