"""Finds port message ids across modules (docs/plan.md, layer 0, step 4): which functions use each id constant.

usage: python -I tools/msgids.py [-f 4|8] [module ...]    (default: both families, every module with an export)

Two families (docs/dwmapi.md section 4):
  0x400000xx  the DWMCMDs; dwm.exe handles a few itself and dispatches the rest to udwm (also 0xF0000000)
  0x800000xx  the DX redirection and presentation family (DwmpDx*, DwmFlush, frame durations, timing info)
Scans the pseudocode, where Hex-Rays writes ids as hex, as unsigned decimals or as negative decimals (0x80000011 is
-2147483631), and the disassembly for what Hex-Rays dropped (80000011h). The 0x8000 family is limited to
0x80000001..0x8000003F, but it still collides with NTSTATUS warnings (0x80000005 STATUS_BUFFER_OVERFLOW, 0x8000001A
STATUS_NO_MORE_ENTRIES, ...) and with bit masks; dwmapi's senders are the anchor, the other modules' hits are leads.
"""
import collections, glob, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pe as pelib

MODULES = ("dwmapi", "dwm", "uxsms", "dwmredir", "udwm", "dwmcore", "user32", "win32k")
HEX = re.compile(r"(?<![\w])0x(400000[0-9A-Fa-f]{2}|800000[0-3][0-9A-Fa-f]|F0000000)(?:u|i64|LL|uLL)?\b", re.I)
DEC = re.compile(r"(?<![\w.])(-?\d{9,10})(?:u|LL|uLL)?(?![\w.])")
ASM = re.compile(r"(?<![\w])0?(400000[0-9A-Fa-f]{2}|800000[0-3][0-9A-Fa-f]|F0000000)h\b", re.I)


def wanted(value, families):
    if value == 0xF0000000:
        return "4" in families
    if 0x40000000 <= value <= 0x400000FF:
        return "4" in families
    if 0x80000001 <= value <= 0x8000003F:
        return "8" in families
    return False


def scan(module, families):
    found = collections.defaultdict(set)
    export = os.path.join(pelib.SHARED, module, "export")
    for path in glob.glob(os.path.join(export, "classes", "*.c")):
        text = open(path, encoding="utf-8", errors="replace").read()
        for chunk in re.split(r"(?m)^// ==== ", text)[1:]:
            name = chunk.split("\n", 1)[0].split("  ", 1)[-1]
            hits = {int(m.group(1), 16) for m in HEX.finditer(chunk)}
            hits |= {int(m.group(1)) & 0xFFFFFFFF for m in DEC.finditer(chunk)}
            for h in hits:
                if wanted(h, families):
                    found[h].add(name)
    for path in glob.glob(os.path.join(export, "disasm", "*.asm")):
        text = open(path, encoding="utf-8", errors="replace").read()
        for chunk in re.split(r"(?m)^;; ==== ", text)[1:]:
            name = chunk.split("\n", 1)[0].split("  ", 1)[-1]
            for m in ASM.finditer(chunk):
                h = int(m.group(1), 16)
                if wanted(h, families):
                    found[h].add(name)
    return found


def main():
    args = sys.argv[1:]
    families = "48"
    if len(args) >= 2 and args[0] == "-f":
        families, args = args[1], args[2:]
    modules = args or [m for m in MODULES if os.path.isdir(os.path.join(pelib.SHARED, m, "export"))]
    table = collections.defaultdict(dict)
    for module in modules:
        for mid, names in scan(module, families).items():
            table[mid][module] = sorted(names)
    for mid in sorted(table):
        print("%08X" % mid)
        for module, names in table[mid].items():
            short = [re.sub(r"\(.*", "", n) for n in names]
            print("   %-9s %s" % (module, ", ".join(short[:6]) + (" +%d" % (len(short) - 6) if len(short) > 6 else "")))


if __name__ == "__main__":
    main()
