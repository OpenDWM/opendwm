"""List the calls of one function (or of every function of a class) with the immediate arguments set before them.

usage: python -I tools/calls.py [-m module (default dwmapi)] <ea | class name> [callee substring]
  Hex-Rays drops arguments that LTCG passes in registers it does not expect (for example the type argument of
  CMilSlaveHandleTable::GetResource, or the line of DoStackCapture on a shared error path). This prints, for each call,
  the constants moved into ecx/edx/r8d/r9d (and the 64-bit forms) since the previous call or label.
"""
import json, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHARED = os.environ.get("UDWM_SHARED_DLL", os.path.join(os.path.dirname(ROOT), "shared", "dll"))
MODULE = "dwmapi"
if len(sys.argv) > 2 and sys.argv[1] == "-m":
    MODULE = sys.argv[2]
    del sys.argv[1:3]
EXPORT = os.path.join(SHARED, MODULE, "export")

REGS = {"ecx": "a1", "rcx": "a1", "edx": "a2", "rdx": "a2", "r8d": "a3", "r8": "a3", "r9d": "a4", "r9": "a4"}
MOV = re.compile(r"^\s*([0-9A-F]+)\s+(mov|lea|xor|or)\s+(\w+),\s*(.+?)\s*(;.*)?$")
CALL = re.compile(r"^\s*([0-9A-F]+)\s+call\s+(.+?)\s*$")


def safe(cls):
    return re.sub(r"[^A-Za-z0-9_.-]", "_", cls.replace("::", "__"))


def functions(text):
    for m in re.finditer(r"^;; ==== ([0-9A-F]+)  (.*)$", text, re.M):
        end = text.find("\n;; ==== ", m.end())
        yield m.group(1), m.group(2), text[m.end():end if end >= 0 else len(text)]


def show(ea, name, body, callee):
    out, args = [], {}
    for line in body.splitlines():
        if line.startswith("loc_") or line.startswith("def_"):
            args = {}
            continue
        m = MOV.match(line)
        if m:
            op, reg, src = m.group(2), m.group(3), m.group(4)
            if reg in REGS:
                if op == "xor" and src == reg:
                    args[REGS[reg]] = "0"
                elif op == "mov" and re.match(r"^-?[0-9A-F]+h?$", src):
                    args[REGS[reg]] = src
                else:
                    args.pop(REGS[reg], None)
            continue
        m = CALL.match(line)
        if m:
            target = m.group(2)
            if not callee or callee.lower() in target.lower():
                a = " ".join("%s=%s" % (k, args[k]) for k in sorted(args))
                out.append("  %s  %s  %s" % (m.group(1), re.sub(r";.*", "", target).strip()[:90], a))
            args = {}
    if out:
        print("%s  %s" % (ea, name))
        print("\n".join(out))


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    key = sys.argv[1]
    callee = sys.argv[2] if len(sys.argv) > 2 else None
    funcs = json.load(open(os.path.join(EXPORT, "functions.json"), encoding="utf-8"))
    k = key.upper().removeprefix("0X")
    hit = [f for f in funcs if f["ea"] == k]
    classes = {hit[0]["class"]} if hit else {f["class"] for f in funcs if f["class"] == key}
    if not classes:
        raise SystemExit("no match for %r" % key)
    for cls in classes:
        text = open(os.path.join(EXPORT, "disasm", safe(cls) + ".asm"), encoding="utf-8").read()
        for ea, name, body in functions(text):
            if not hit or ea == k:
                show(ea, name, body, callee)


main()
