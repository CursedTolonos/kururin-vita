#!/usr/bin/env python3
"""Write relocated copies of the game's C (docs/vita.md, "The GBA's memory").

usage: relocate_src.py OUT_DIR SRC.c...
       relocate_src.py --check-headers HEADER.h...

Every literal GBA address in the code (a RAM, palette, VRAM, OAM, ROM or SRAM address cast to a
pointer, or the destination of a DmaCopy/DmaFill) becomes GBA_xxx(offset) (port/reloc/port_reloc.h).
Comments and strings are left alone and lines keep their numbers.

Every other constant that looks like a GBA address must be one of the known uses that are not
(flags, CpuSet control words): anything else stops the build, so that a new literal address in
src/ cannot slip through as a wild pointer.
"""
import os
import re
import sys

REGIONS = [("EWRAM", 0x02000000, 0x40000), ("IWRAM", 0x03000000, 0x8000), ("IO", 0x04000000, 0x1000),
           ("PLTT", 0x05000000, 0x400), ("VRAM", 0x06000000, 0x18000), ("OAM", 0x07000000, 0x400),
           ("ROM", 0x08000000, 0x400000), ("SRAM", 0x0E000000, 0x10000)]
CONST = r"0x0?[2-9A-Ea-e][0-9A-Fa-f]{6}\b"
# what comes before a literal that is an address
CAST = re.compile(r"(?:\*\s*(?:volatile\s*)?\)|\(void \(\*\)\(void\)\))\s*\(?\s*$")
DMA_DEST = re.compile(r"\bDma(?:Copy|Fill)(?:16|32)\(\s*[0-3]\s*,[^;]*,\s*$")
# the uses that are not addresses: (what comes before, what comes after)
NOT_ADDRESS = [
    (re.compile(r"flags\s*(?:\|=|&=\s*~?|&|\|)\s*$"), None),       # Helirin flags
    (re.compile(r"\.unkA\s*\|\s*$"), None),                         # the same, received
    (re.compile(r"\bCpuSet\([^;]*,\s*$"), re.compile(r"^\s*(?:\||\))")),  # CpuSet's control word
]
TOKEN = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|' + CONST, re.S)


def relocate(path, text):
    errors = []

    def sub(m):
        tok = m.group(0)
        if not tok.startswith("0x"):
            return tok
        value = int(tok, 16)
        line_start = text.rfind(";", 0, m.start()) + 1  # the statement so far
        before, after = text[line_start:m.start()], text[m.end():m.end() + 40]
        if CAST.search(before) or DMA_DEST.search(before):
            for name, start, size in REGIONS:
                if start <= value < start + size:
                    return f"GBA_{name}(0x{value - start:X})"
        elif any(b.search(before) and (not a or a.search(after)) for b, a in NOT_ADDRESS):
            return tok
        if any(start <= value < start + size for _, start, size in REGIONS):
            errors.append(f"{path}:{text.count(chr(10), 0, m.start()) + 1}: {tok}: an address or a number? "
                          "(see port/tools/relocate_src.py)")
        return tok

    out = TOKEN.sub(sub, text)
    return out, errors


def check_headers(paths):
    """The headers are not rewritten: a literal address in one needs an #ifdef PORT_RELOC form."""
    errors = []
    for path in paths:
        with open(path, encoding="utf-8") as f:
            text = re.sub(r"#ifdef PORT_RELOC.*?#endif", lambda m: "\n" * m.group(0).count("\n"), f.read(), flags=re.S)
        out, bad = relocate(path, text)
        if out != text:
            errors.append(f"{path}: a literal GBA address without an #ifdef PORT_RELOC form")
    return errors


def main():
    if sys.argv[1] == "--check-headers":
        sys.exit("\n".join(check_headers(sys.argv[2:])) or 0)
    out_dir, sources = sys.argv[1], sys.argv[2:]
    os.makedirs(out_dir, exist_ok=True)
    failed = []
    for path in sources:
        with open(path, encoding="utf-8") as f:
            out, errors = relocate(path, f.read())
        failed += errors
        out = f'#line 1 "{path}"\n{out}'
        dest = os.path.join(out_dir, os.path.basename(path))
        if not os.path.exists(dest) or open(dest, encoding="utf-8").read() != out:
            with open(dest, "w", encoding="utf-8", newline="\n") as f:
                f.write(out)
        else:
            os.utime(dest)
    if failed:
        sys.exit("\n".join(failed))


if __name__ == "__main__":
    main()
