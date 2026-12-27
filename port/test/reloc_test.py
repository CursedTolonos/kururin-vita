#!/usr/bin/env python3
"""The relocated build against the PC port (docs/vita.md, "Testing").

usage: reloc_test.py BUILD_DIR ROM [--only NAME]... [--watch FILE]

Runs kururin_fixed (the PC port: the GBA's memory at its own addresses, which the port's own tests
compare with the original in mGBA) and kururin_reloc (the memory as arrays of the program, as on the
Vita) on every input of tests/gameplay/inputs, and compares after every frame the watched RAM
(tests/gameplay/watch.txt, and m4a's: port/test/audio_watch.txt), with pointers turned back into
GBA addresses, and a hash of the screen. In the relocated build nothing is mapped at the GBA's
addresses, so a pointer that was missed is a crash.

A word that differs is the same when (class Moved):
- it is a plain number that lies in the relocated program (an angle and a speed: 0x81220180), which
  the relocated build's dump took for a pointer and wrote as its GBA address (or a function's address
  in the fixed program, which that one's dump took for a pointer);
- it is a pointer that a wild offset took out of its region (Helirin.demoKeys of a level without a
  demo), and so differs by exactly what that region moved by, as in make test (scripts/rom_map.py).
"""
import argparse
import concurrent.futures
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests" / "gameplay"))
sys.path.insert(0, str(ROOT / "tools"))
import run as gameplay  # noqa: E402  (tests/gameplay/run.py: the .inp converters)


REGIONS = {"gPortEwram": (0x02000000, 0x40000), "gPortIwram": (0x03000000, 0x8000), "gPortIo": (0x04000000, 0x1000),
           "gPortPltt": (0x05000000, 0x400), "gPortVram": (0x06000000, 0x18000), "gPortOam": (0x07000000, 0x400),
           "gPortRom": (0x08000000, 0x400000), "gPortSram": (0x0E000000, 0x10000)}


class Moved:
    """Where the relocated build has the GBA's memory and functions."""

    def __init__(self, build):
        host, fixed_host = ({f[2]: int(f[0], 16) for f in map(str.split, subprocess.run(
            ["nm", str(build / f"kururin_{kind}")], capture_output=True, text=True, check=True).stdout.splitlines())
            if len(f) == 3} for kind in ("reloc", "fixed"))
        self.regions = [(gba, host[name], size) for name, (gba, size) in REGIONS.items()]
        self.deltas = {(h - gba) & 0xFFFFFFFF for gba, h, _ in self.regions}
        self.functions, self.fixed_functions = {}, {}
        for gba, name in re.findall(r"\{ (0x[0-9A-Fa-f]+), (\w+),", (build / "reloc/port_tables.c").read_text()):
            if name in host:
                self.functions[host[name]] = int(gba, 16)
                self.fixed_functions[fixed_host[name]] = int(gba, 16)
        assert len(self.functions) > 300, "no functions in port_tables.c"

    def same(self, fixed, reloc):
        if (reloc - fixed) & 0xFFFFFFFF in self.deltas or self.functions.get(fixed) == reloc or \
                self.fixed_functions.get(reloc) == fixed:
            return True
        return any(fixed - h == reloc - gba and 0 <= fixed - h < size for gba, h, size in self.regions)


def word(text):
    return int.from_bytes(bytes.fromhex(text.decode()), "little")


def first_difference(a, b, moved=None, watch=()):
    """(the number of lines, the words that Moved explains), or (line, field, offset, words)"""
    n = explained = 0
    with open(a, "rb") as fa, open(b, "rb") as fb:
        while True:
            la, lb = fa.readline(), fb.readline()
            if la != lb:
                wa, wb = la.split(), lb.split()
                if len(wa) != len(wb):
                    return n, 0, 0, f"{len(wa)} fields", f"{len(wb)} fields"
                for field, (va, vb) in enumerate(zip(wa, wb)):
                    if va == vb:
                        continue
                    lead = -watch[field - 2][0] % 4 * 2 if moved and field >= 2 else 0
                    for at in ([0] if lead else []) + list(range(lead, max(len(va), len(vb)), 8)):
                        xa, xb = va[at:at + 8], vb[at:at + 8]
                        if xa == xb:
                            continue
                        if moved and field >= 2 and at >= lead and len(xa) == 8 and moved.same(word(xa), word(xb)):
                            explained += 1
                            continue
                        return n, field, at // 2, xa.decode(), xb.decode()
            if not la:
                return n, explained
            n += 1


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("build", type=pathlib.Path)
    ap.add_argument("rom", type=pathlib.Path)
    ap.add_argument("--only", action="append", default=[])
    ap.add_argument("--jobs", type=int, default=10)
    args = ap.parse_args()
    work = args.build / "reloc_test"
    work.mkdir(parents=True, exist_ok=True)
    watch = work / "watch.txt"
    watch.write_text((ROOT / "tests/gameplay/watch.txt").read_text() + "\n" +
                     (ROOT / "port/test/audio_watch.txt").read_text())
    entries = [l.split() for l in watch.read_text().splitlines() if l.strip() and not l.lstrip().startswith("#")]
    entries = [(int(e[0], 16), e[2]) for e in entries]
    moved = Moved(args.build)
    inputs = sorted(p for p in (ROOT / "tests/gameplay/inputs").iterdir()
                    if p.suffix in (".txt", ".bk2") and not p.name.startswith("_"))
    inputs = [p for p in inputs if not args.only or p.stem in args.only]
    inputs.sort(key=lambda p: (p.suffix != ".bk2", -p.stat().st_size))  # the longest first

    def one(src):
        lines = gameplay.convert_bk2(src) if src.suffix == ".bk2" else gameplay.convert_script(src)
        inp = work / f"{src.stem}.inp"
        inp.write_text("\n".join(lines) + "\n")
        files, runs = {}, {}
        for kind in ("fixed", "reloc"):  # side by side
            dump, video = work / f"{src.stem}.{kind}.dump", work / f"{src.stem}.{kind}.video"
            files[kind] = dump, video
            runs[kind] = subprocess.Popen([str(args.build / f"kururin_{kind}"), "--rom", str(args.rom), "--headless",
                                           "--inputs", str(inp), "--watch", str(watch), "--dump", str(dump), "--video",
                                           str(video)], stdout=subprocess.DEVNULL,
                                          stderr=subprocess.PIPE, text=True, cwd=ROOT)
        errors = {kind: r.communicate()[1].strip()[-300:] for kind, r in runs.items()}
        for kind, r in runs.items():
            if r.returncode:
                return src.stem, False, f"kururin_{kind} ended with {r.returncode}: {errors[kind]}"
        ram = first_difference(files["fixed"][0], files["reloc"][0], moved, entries)
        screen = first_difference(files["fixed"][1], files["reloc"][1])
        for f in files["fixed"] + files["reloc"]:
            f.unlink()
        if len(ram) > 2:
            return src.stem, False, (f"RAM differs at frame {ram[0]}, {entries[ram[1] - 2][1]} + 0x{ram[2]:X}: "
                                     f"{ram[3]} / {ram[4]} (bytes in memory order)")
        if len(screen) > 2:
            return src.stem, False, f"the screen differs at frame {screen[0]}"
        return src.stem, True, (f"{ram[0]} frames: RAM, sound RAM and screen the same"
                                f" ({ram[1]} words by the rules of Moved)")

    failed, frames = 0, 0
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        for name, ok, text in pool.map(one, inputs):
            print(f"{'ok  ' if ok else 'FAIL'} {name}: {text}", flush=True)
            failed += not ok
            frames += int(text.split()[0]) if ok else 0
    print(f"{len(inputs) - failed} of {len(inputs)} inputs the same ({frames} frames)")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
