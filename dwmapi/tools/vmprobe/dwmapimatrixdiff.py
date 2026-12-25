"""Compares two stages of tools/vmprobe/dwmapimatrix.sh (Windows' own dwmapi.dll and ours on our stack):
    python -I tools/vmprobe/dwmapimatrixdiff.py <matrix dir> <stack>
Prints, per output, "same" or the differing lines after masking what differs between any two runs by nature: process and thread ids,
window handles and addresses (hex numbers of 6 digits or more), times, frame and present counts, handle counts, memory sizes. The dwm.exe
session traces go through ../dwm/tools/vmprobe/dwmsessiondiff.py and the screenshots through ../dwmredir/tools/vmprobe/shotdiff.py (it
reports the share of differing pixels, which a clock, a cursor or a frame number always makes non-zero: look at the larger ones)."""
import os
import re
import subprocess
import sys

MASKS = [
    (re.compile(r"\b(pid|tid|process id|ProcessId)\s*[=:]?\s*\d+", re.I), r"\1 #"),
    (re.compile(r"\b0x[0-9A-Fa-f]{6,}\b|\b[0-9A-Fa-f]{8,16}\b"), "H"),
    (re.compile(r"\b\d{1,2}:\d{2}:\d{2}(\.\d+)?\b"), "T"),
    (re.compile(r"\b(frame|frames|presents|handles|private|gdi|user|working set|ws)\s*[=:]?\s*\d+", re.I), r"\1 #"),
    (re.compile(r"\b\d+ ?KB\b"), "# KB"),
    (re.compile(r"pid \d+"), "pid #"),
    # dwm.exe's handles, pid and working set from wmic, and dates of event log entries.
    (re.compile(r"^[^,\s]+,\d+,\d+,\S+$"), "wmic dwm.exe"),
    (re.compile(r"\bDate: \S+"), "Date: D"),
]


def norm(line):
    for rx, rep in MASKS:
        line = rx.sub(rep, line)
    return line.rstrip()


def lines(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:2] in (b"\xff\xfe", b"\xfe\xff"):
        text = data.decode("utf-16", "replace")
    else:
        text = data.decode("utf-8", "replace")
    return [norm(l) for l in text.replace("\r", "").replace("\0", "").split("\n") if l.strip()]


def compare(name, a, b):
    if not os.path.exists(a) or not os.path.exists(b):
        print("%-28s missing: %s" % (name, a if not os.path.exists(a) else b))
        return
    la, lb = lines(a), lines(b)
    if la == lb:
        print("%-28s same (%d lines)" % (name, len(la)))
        return
    import difflib
    diff = [d for d in difflib.unified_diff(la, lb, lineterm="", n=0) if not d.startswith(("---", "+++", "@@"))]
    print("%-28s %d differing lines of %d/%d" % (name, len(diff), len(la), len(lb)))
    for d in diff[:12]:
        print("    " + d[:160])


def main():
    root, stack = sys.argv[1:3]
    a, b = stack + "-orig", stack + "-ours"
    da, db = os.path.join(root, a), os.path.join(root, b)
    here = os.path.dirname(os.path.abspath(__file__))
    for suffix in (".client.txt", ".probe.txt", ".udwm.txt", ".dx.txt", ".ghost.txt", "-ui.txt", ".redir.txt", ".dxsession.txt"):
        compare(suffix.lstrip(".-"), os.path.join(da, a + suffix), os.path.join(db, b + suffix))
    csva, csvb = os.path.join(da, a + ".session.csv"), os.path.join(db, b + ".session.csv")
    print("== dwm.exe session (dwmsessiondiff.py)")
    subprocess.call([sys.executable, "-I", os.path.join(here, "../../../dwm/tools/vmprobe/dwmsessiondiff.py"), csva, csvb])
    print("== screenshots (shotdiff.py), the 8 largest")
    tmp = os.path.join(root, stack + "-shots")
    os.makedirs(tmp, exist_ok=True)
    for f in os.listdir(da):
        if f.endswith(".png"):
            src = os.path.join(da, f)
            dst = os.path.join(tmp, f)
            if not os.path.exists(dst):
                os.link(src, dst) if hasattr(os, "link") else None
    for f in os.listdir(db):
        if f.endswith(".png"):
            dst = os.path.join(tmp, f)
            if not os.path.exists(dst):
                os.link(os.path.join(db, f), dst)
    out = subprocess.run([sys.executable, "-I", os.path.join(here, "../../../dwmredir/tools/vmprobe/shotdiff.py"), tmp, a, b],
                         capture_output=True, text=True).stdout.splitlines()
    rows = []
    for l in out:
        m = re.search(r"([\d.]+)\s*%", l)
        rows.append((float(m.group(1)) if m else -1, l))
    for _, l in sorted(rows, reverse=True)[:8]:
        print("    " + l)
    print("    (%d screenshots compared)" % len(rows))


if __name__ == "__main__":
    main()
