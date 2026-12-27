#!/usr/bin/env python3
"""The game's structs on the Vita against the 32-bit PC build (docs/vita.md, "Testing").

usage: vita_layouts.py ARM_CC FLAGS... -- X86_CC FLAGS...

port/tools/check_layouts.py proves that the PC build lays out every struct of the game as the GBA's
compiler does; this proves the same for the Vita's compiler, against the PC build (so it needs no
agbcc). Every struct of every module: its size and the offset of every named field. The ARM ABI
aligns 64-bit members to 8 bytes (i386: 4) and packs enums differently; neither may matter.
"""
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import tomllib

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "port/tools"))
import check_layouts as cl  # noqa: E402

DEFINES = ["-std=gnu17", "-DPLATFORM_PC", "-iquote", str(ROOT / "include"), "-iquote", str(ROOT / "src")]


def layout(cc, text, structs, extra):
    lines = [text, "\n"]
    for s, fields in sorted(structs.items()):
        offsets = "".join(f", __builtin_offsetof(struct {s}, {f})" for f in fields)
        lines.append(f"const int __lay_{s}[] = {{ sizeof(struct {s}){offsets} }};\n")
    with tempfile.TemporaryDirectory() as d:
        src = os.path.join(d, "t.c")
        pathlib.Path(src).write_text("".join(lines))
        asm = subprocess.run(cc + extra + ["-w", "-S", "-o", "-", src], check=True, capture_output=True, text=True).stdout
    out, cur = {}, None
    for line in asm.splitlines():
        m = re.match(r"(__lay_\w+):", line)
        if m:
            cur = out.setdefault(m.group(1), [])
        elif cur is not None and re.match(r"\s*\.(long|word|4byte)\s", line):
            cur.append(int(line.split()[1], 0))
        elif cur is not None and re.match(r"\s*\.(zero|space)\s", line):
            cur.extend([0] * (int(re.split(r"[\s,]+", line.strip())[1], 0) // 4))
        elif re.match(r"\S+:", line):
            cur = None
    return out


def main():
    args = sys.argv[1:]
    arm, x86 = args[:args.index("--")], args[args.index("--") + 1:]
    modules = [m["name"] for m in tomllib.load(open(ROOT / "kururin.toml", "rb"))["modules"] if m["kind"] == "c"]
    total, bad = set(), 0
    for name in modules:
        src = str(ROOT / "src" / f"{name}.c")
        text = cl.strip_lines(cl.preprocess(x86 + DEFINES + ["-E"], src))
        structs = cl.find_structs(text)
        a, b = layout(arm, text, structs, ["-std=gnu17"]), layout(x86, text, structs, ["-std=gnu17"])
        assert set(a) == set(b) == {f"__lay_{s}" for s in structs}, f"{name}: the compilers' lists differ"
        for s in structs:
            total.add((s, tuple(structs[s])))
            assert len(b[f"__lay_{s}"]) == 1 + len(structs[s]), f"{name}: struct {s}: could not read its layout"
            if a[f"__lay_{s}"] != b[f"__lay_{s}"]:
                print(f"{name}: struct {s}: Vita {a[f'__lay_{s}']}, PC {b[f'__lay_{s}']} ({structs[s]})")
                bad += 1
    print(f"{len(total)} structs of {len(modules)} modules: {'%d differ' % bad if bad else 'the same on the Vita'}")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
