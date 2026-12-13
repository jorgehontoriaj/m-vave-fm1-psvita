# SPDX-License-Identifier: MIT
"""Runs a Felucca-family firmware's header generators (the list in its tools/build.py, generate()) into a folder
of ours, so its browser build (web/emu/*_web.c) compiles: fonts, icons, tables, samples ... Each generator is the
firmware's own script, run as its build runs it: python3 <repo>/tools/gen_x.py <outputs and arguments>.

    python3 tools/fe_gen.py <firmware checkout> <output folder>

Only the lists' shapes are read from build.py ([tools / "gen_x.py", GEN / "out.h", SRC / "a" / "b", "--flag"]);
nothing of build.py itself runs. X0X-style builds that make a built-in break bank with tools/gen_builtin_break.sh
get it too."""
import re
import subprocess
import sys
from pathlib import Path


def args_of(src: Path, gen: Path, text: str):
    out = []
    for part in re.findall(r'(GEN\s*/\s*"[^"]+"|SRC(?:\s*/\s*"[^"]+")+|"[^"]*")', text):
        if part.startswith("GEN"):
            out.append(str(gen / re.search(r'"([^"]+)"', part).group(1)))
        elif part.startswith("SRC"):
            out.append(str(src.joinpath(*re.findall(r'"([^"]+)"', part))))
        else:
            out.append(part.strip('"'))
    return out


def main():
    src, gen = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    gen.mkdir(parents=True, exist_ok=True)
    text = (src / "tools" / "build.py").read_text()
    m = re.search(r"def generate\(\).*?\n(?=def |\Z)", text, re.S)
    body = m.group(0) if m else text
    failed = 0
    for script, rest in re.findall(r'\[tools\s*/\s*"(gen_[^"]+\.py)"\s*,(.*?)\]', body, re.S):
        cmd = [sys.executable, str(src / "tools" / script), *args_of(src, gen, rest)]
        r = subprocess.run(cmd, capture_output=True, text=True)
        print(("ok   " if r.returncode == 0 else "FAIL ") + script)
        if r.returncode:
            print(r.stdout[-400:], r.stderr[-600:])
            failed += 1
    sh = src / "tools" / "gen_builtin_break.sh"
    if sh.exists() and "gen_builtin_break" in body:
        r = subprocess.run(["sh", str(sh), str(gen)], capture_output=True, text=True, cwd=src)
        print(("ok   " if r.returncode == 0 else "FAIL ") + sh.name)
        failed += r.returncode != 0
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
