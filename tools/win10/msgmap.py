"""Side-by-side table of win32k's DWM port messages on two builds (docs/win10-plan.md, Q1; docs/win10-19041-plan.md).

usage: python -I tools/win10/msgmap.py [--md] [--from win7|<build>] [--to <build>]     (default: --from win7 --to 10240)

For every sender function named Dwm(Async|Sync)* in Win7's win32k.sys (shared/dll/win32k) or a later build's
win32kbase.sys/win32kfull.sys (shared/dll/win10_<build>/...), it reads from the Hex-Rays pseudocode:
  - the message id: the 0x400000xx constant the function stores (a function that stores several lists them all);
  - the PORT_MESSAGE length word: the first constant of the form (TotalLength << 16) | DataLength.
Senders are matched by name. Output columns: name, the first build's id and total/data, the second's, change.
Constants that Hex-Rays folded away are not seen; such rows show '?' and need the disassembly.
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SHARED = os.path.join(ROOT, "shared", "dll")
WIN7 = [os.path.join(SHARED, "win32k")]


def build_dirs(build):
    """The export folders of a build's senders: "win7", or a later build number."""
    if build == "win7":
        return WIN7
    return [os.path.join(SHARED, "win10_%s" % build, m) for m in ("win32kbase", "win32kfull")]


W10 = build_dirs("10240")

SENDER = re.compile(r"^(?:Dwm(?:Async|Sync)\w+?)(?:_\d+)?$")
NUM = re.compile(r"(?<![\w.])(0x[0-9A-Fa-f]+|-?\d+)(?:u|LL|uLL|i64)?(?![\w.])")


def functions(dirs):
    out = {}
    for d in dirs:
        for path in glob.glob(os.path.join(d, "export", "classes", "*.c")):
            text = open(path, encoding="utf-8", errors="replace").read()
            for chunk in re.split(r"(?m)^// ==== ", text)[1:]:
                head = chunk.split("\n", 1)[0]
                name = head.split("  ", 1)[-1].strip()
                base = re.sub(r"\(.*", "", name)
                if SENDER.match(base):
                    out.setdefault(re.sub(r"_\d+$", "", base), chunk)
    return out


def analyse(code):
    ids, lens = [], []
    for m in NUM.finditer(code):
        v = int(m.group(1), 0) & 0xFFFFFFFF
        if 0x40000000 <= v < 0x40000100 and v not in ids:
            ids.append(v)
        hi, lo = v >> 16, v & 0xFFFF
        # PORT_MESSAGE u1: TotalLength = DataLength + 0x28 (x64 header)
        if 0x28 < hi <= 0x200 and hi - lo == 0x28 and not lens:
            lens.append((hi, lo))
    return ids, (lens[0] if lens else None)


def fmt_ids(ids):
    return ",".join("%02X" % (i & 0xFF) for i in ids) if ids else "?"


def fmt_len(l):
    return "%3X/%3X" % l if l else "    ?  "


def names(build):
    """{message id: sender name(s)} for a build's kernel senders (used by tape10/tape10.py)."""
    out = {}
    for n, code in functions(build_dirs(build)).items():
        for i in analyse(code)[0]:
            out[i] = (out[i] + "," + n) if i in out else n
    return out


def arg(flag, default):
    if flag in sys.argv:
        return sys.argv[sys.argv.index(flag) + 1]
    return default


def main():
    md = "--md" in sys.argv
    old, new = arg("--from", "win7"), arg("--to", "10240")
    w7, w10 = functions(build_dirs(old)), functions(build_dirs(new))
    if not w7 or not w10:
        sys.exit("no senders for %s: its export/ folders are missing" % (old if not w7 else new))
    rows = []
    for n in sorted(set(w7) | set(w10)):
        a = analyse(w7[n]) if n in w7 else None
        b = analyse(w10[n]) if n in w10 else None
        if a is None:
            change = "new in %s" % new
        elif b is None:
            change = "gone in %s" % new
        else:
            parts = []
            if a[0] != b[0]:
                parts.append("id")
            if a[1] != b[1]:
                parts.append("size")
            change = "+".join(parts) or "same"
        rows.append((n,
                     fmt_ids(a[0]) if a else "-", fmt_len(a[1]) if a else "   -   ",
                     fmt_ids(b[0]) if b else "-", fmt_len(b[1]) if b else "   -   ",
                     change))
    if md:
        print("| Sender | %s id | %s total/data | %s id | %s total/data | Change |" % (old, old, new, new))
        print("|---|---|---|---|---|---|")
        for r in rows:
            print("| `%s` | %s | %s | %s | %s | %s |" % r)
    else:
        print("%-46s %-8s %-8s %-8s %-8s %s" % ("sender", old + " id", old[:4] + " len", new + " id", new[:4] + " len",
                                                 "change"))
        for r in rows:
            print("%-46s %-8s %-8s %-8s %-8s %s" % r)
    counts = {}
    for r in rows:
        counts[r[5]] = counts.get(r[5], 0) + 1
    print("\n" + ", ".join("%s: %d" % kv for kv in sorted(counts.items())), file=sys.stderr)


if __name__ == "__main__":
    main()
