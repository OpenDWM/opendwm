"""Finds port message ids across modules (docs/plan.md, layer 0, step 5): which functions use each 0x4000xxxx constant.

usage: python -I tools/msgids.py [module ...]    (default: every module with an export)
Scans the pseudocode, and the disassembly for what Hex-Rays dropped, for constants in 0x40000000..0x400000FF, 0x80000000..0x8000003F and 0xF0000000.
"""
import collections, glob, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pe as pelib

MODULES = ("dwm", "dwmapi", "uxsms", "dwmredir", "udwm", "dwmcore", "user32", "win32k")
DEC = re.compile(r"(?<![\w.])(10737418[2-9][0-9]|107374(?:17|18|19|20)[0-9]{2}|-268435456|-21474836[0-4][0-9])(?![\w.])")
HEX = re.compile(r"(?<![\w])0x(400000[0-9A-Fa-f]{2}|800000[0-9A-Fa-f]{2}|F0000000)(?:u|LL|uLL)?\b", re.I)
ASM = re.compile(r"(?<![\w])(400000[0-9A-Fa-f]{2}|0?800000[0-9A-Fa-f]{2}|0F0000000)h\b", re.I)


def ids_in(text, pattern_hex):
    out = set()
    for m in pattern_hex.finditer(text):
        out.add(int(m.group(1), 16) & 0xFFFFFFFF)
    return out


def scan(module):
    found = collections.defaultdict(set)
    export = os.path.join(pelib.SHARED, module, "export")
    for path in glob.glob(os.path.join(export, "classes", "*.c")):
        text = open(path, encoding="utf-8", errors="replace").read()
        for chunk in re.split(r"(?m)^// ==== ", text)[1:]:
            name = chunk.split("\n", 1)[0].split("  ", 1)[-1]
            hits = ids_in(chunk, HEX)
            for m in DEC.finditer(chunk):
                hits.add(int(m.group(1)) & 0xFFFFFFFF)
            for h in hits:
                if h == 0xF0000000 or 0x40000000 <= h < 0x40000100 or 0x80000000 <= h < 0x80000040:
                    found[h].add(name)
    for path in glob.glob(os.path.join(export, "disasm", "*.asm")):
        text = open(path, encoding="utf-8", errors="replace").read()
        for chunk in re.split(r"(?m)^;; ==== ", text)[1:]:
            name = chunk.split("\n", 1)[0].split("  ", 1)[-1]
            for h in ids_in(chunk, ASM):
                found[h].add(name)
    return found


def main():
    modules = sys.argv[1:] or [m for m in MODULES if os.path.isdir(os.path.join(pelib.SHARED, m, "export"))]
    table = collections.defaultdict(dict)
    for module in modules:
        for mid, names in scan(module).items():
            table[mid][module] = sorted(names)
    for mid in sorted(table):
        print("%08X" % mid)
        for module, names in table[mid].items():
            short = [re.sub(r"\(.*", "", n) for n in names]
            print("   %-9s %s" % (module, ", ".join(short[:6]) + (" +%d" % (len(short) - 6) if len(short) > 6 else "")))


if __name__ == "__main__":
    main()
