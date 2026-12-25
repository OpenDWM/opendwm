"""Dump initialized data from a module binary under ../shared/dll at IDA addresses (read-only).

usage: python -I tools/peek.py [-m module] <ea> [count] [fmt]
  module one of dwmredir (default), dwm, udwm, dwmcore, dwmapi, uxsms, win32k, user32 (folders under ../shared/dll)
  ea     hex address as shown in IDA / the export (e.g. 7FF72FE2888)
  count  number of elements (default 4)
  fmt    f=float d=double i=int32 u=uint32 q=qword/pointer s=ascii w=utf-16 x=hex bytes (default: all of f/i/q)

Pointers are annotated with the symbol at the target when <module>/export/{functions.json,globals.txt}
know it. Addresses past a section's raw data are zero-initialized (.bss-like): their value is set at
runtime, not in the file.
"""
import json, os, struct, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHARED = os.environ.get("UDWM_SHARED_DLL", os.path.join(os.path.dirname(ROOT), "shared", "dll"))
BINARIES = {"udwm": "uDWM.dll", "dwm": "dwm.exe", "dwmcore": "dwmcore.dll", "dwmredir": "dwmredir.dll",
            "dwmapi": "dwmapi.dll", "uxsms": "uxsms.dll", "win32k": "win32k.sys", "user32": "user32.dll"}
MODULE = "dwmredir"
if len(sys.argv) > 2 and sys.argv[1] == "-m":
    MODULE = sys.argv[2]
    del sys.argv[1:3]
DLL = os.path.join(SHARED, MODULE, BINARIES[MODULE])
EXPORT = os.path.join(SHARED, MODULE, "export")

data = open(DLL, "rb").read()
pe = struct.unpack_from("<I", data, 0x3C)[0]
nsec = struct.unpack_from("<H", data, pe + 6)[0]
optsz = struct.unpack_from("<H", data, pe + 20)[0]
opt = pe + 24
BASE = struct.unpack_from("<Q", data, opt + 24)[0]
SECTIONS = []
for i in range(nsec):
    o = opt + optsz + i * 40
    name = data[o:o + 8].rstrip(b"\0").decode()
    vsize, va, rsize, raw = struct.unpack_from("<IIII", data, o + 8)
    SECTIONS.append((name, va, vsize, raw, rsize))


def symbols():
    syms = {}
    try:
        for f in json.load(open(os.path.join(EXPORT, "functions.json"), encoding="utf-8")):
            syms[int(f["ea"], 16)] = f["demangled"]
        for line in open(os.path.join(EXPORT, "globals.txt"), encoding="utf-8"):
            ea, _seg, name = line.rstrip("\n").split(" ", 2)
            syms[int(ea, 16)] = name
    except FileNotFoundError:
        pass
    return syms


def read(ea, n):
    rva = ea - BASE
    for name, va, vsize, raw, rsize in SECTIONS:
        if va <= rva < va + max(vsize, rsize):
            off = rva - va
            chunk = data[raw + off:raw + min(off + n, rsize)] if off < rsize else b""
            bss = len(chunk) < n
            return name, chunk + b"\0" * (n - len(chunk)), bss
    raise SystemExit("%X is not inside the image" % ea)


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    ea = int(sys.argv[1], 16)
    count = int(sys.argv[2]) if len(sys.argv) > 2 else 4
    fmt = sys.argv[3] if len(sys.argv) > 3 else None
    syms = symbols()
    if fmt in ("s", "w"):
        width = 1 if fmt == "s" else 2
        sec, b, _ = read(ea, 512 * width)
        end = next((i for i in range(0, len(b), width) if b[i:i + width] == b"\0" * width), len(b))
        print("%X [%s] %r" % (ea, sec, b[:end].decode("ascii" if fmt == "s" else "utf-16-le", "replace")))
        return
    size = {"f": 4, "i": 4, "u": 4, "d": 8, "q": 8, "x": 1}.get(fmt, 8)
    sec, b, bss = read(ea, count * size)
    print("%X [%s]%s %s" % (ea, sec, " (zero-init: runtime value)" if bss else "", syms.get(ea, "")))
    for k in range(count):
        a, v = ea + k * size, b[k * size:(k + 1) * size]
        if fmt == "x":
            print("  %X  %02X" % (a, v[0]))
        elif fmt in ("f", "i", "u"):
            print("  %X  %r" % (a, struct.unpack("<" + {"f": "f", "i": "i", "u": "I"}[fmt], v)[0]))
        elif fmt == "d":
            print("  %X  %r" % (a, struct.unpack("<d", v)[0]))
        else:
            q = struct.unpack("<Q", v)[0]
            lo, hi = struct.unpack("<ii", v)
            fl, fh = struct.unpack("<ff", v)
            extra = ("  -> " + syms[q]) if q in syms else ""
            print("  %X  q=%016X i=(%d, %d) f=(%g, %g) d=%g%s" % (a, q, lo, hi, fl, fh, struct.unpack("<d", v)[0], extra))


main()
