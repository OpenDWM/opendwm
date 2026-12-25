"""Print one function's disassembly and/or pseudocode from <module>/export.

usage: python -I tools/fn.py [-m module] <ea-or-name-substring> [asm|c|both]   (default: both)
  module one of udwm (default), dwm, dwmcore, dwmredir (folders under ../shared/dll)
Matches on the address (hex) or on a substring of the demangled name; lists candidates if ambiguous.
"""
import json, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHARED = os.environ.get("UDWM_SHARED_DLL", os.path.join(os.path.dirname(ROOT), "shared", "dll"))
MODULE = "udwm"
if len(sys.argv) > 2 and sys.argv[1] == "-m":
    MODULE = sys.argv[2]
    del sys.argv[1:3]
EXPORT = os.path.join(SHARED, MODULE, "export")


def safe(cls):
    return re.sub(r"[^A-Za-z0-9_.-]", "_", cls.replace("::", "__"))


def section(path, ea, marker):
    text = open(path, encoding="utf-8").read()
    start = text.find("%s %X " % (marker, ea))
    if start < 0:
        return "(not found in %s)" % path
    end = text.find("\n" + marker + " ", start + 1)
    return text[start:end if end >= 0 else len(text)].rstrip()


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    key, mode = sys.argv[1], (sys.argv[2] if len(sys.argv) > 2 else "both")
    funcs = json.load(open(os.path.join(EXPORT, "functions.json"), encoding="utf-8"))
    k = key.upper().removeprefix("0X")
    hits = [f for f in funcs if f["ea"] == k] or [f for f in funcs if key in f["demangled"]]
    if not hits:
        raise SystemExit("no match for %r" % key)
    if len(hits) > 1:
        for f in hits:
            print("%s  %s" % (f["ea"], f["demangled"]))
        return
    f = hits[0]
    ea, cls = int(f["ea"], 16), safe(f["class"])
    if mode in ("asm", "both"):
        print(section(os.path.join(EXPORT, "disasm", cls + ".asm"), ea, ";; ===="))
    if mode in ("c", "both"):
        print(section(os.path.join(EXPORT, "classes", cls + ".c"), ea, "// ===="))


main()
