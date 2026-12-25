"""Compares the Microsoft-Windows-Dwm-Api event sequences of dwmapiprobe runs (docs/plan.md, layer 0 step 5; the ETW oracle).

usage: python -I tools/vmprobe/dwmapietwdiff.py [--raw] <run1.txt> <run1.csv> <run2.txt> <run2.csv> [...]
  runN.txt  the probe's output: its first line names the pid ("..., pid 2752")
  runN.csv  tracerpt's dump of the dwmapietw.cmd trace taken around that run (every process's events)

Keeps only the probe's events, as (event id, payload fields), and diffs every run against the first. Window handles and other
values that differ between runs by nature are renamed by first appearance: every hex field above 0xFFFF that is not an
HRESULT (0x8xxxxxxx) becomes v1, v2, ... in the order it first occurs in that run, so a handle that changes where it should
not still shows. Small values (flags, modes, counts) and HRESULTs are compared as they are. --raw turns the renaming off.
Prints the event count per run and each difference; exits 1 if any run differs from the first.
"""
import csv, re, sys

HEX = re.compile(r"^0x[0-9A-Fa-f]+$")


def varies(v):
    if not HEX.match(v):
        return False
    n = int(v, 16)
    return n > 0xFFFF and not 0x80000000 <= n <= 0xFFFFFFFF


def pid_of(txt):
    first = open(txt, encoding="utf-8", errors="replace").readline()
    m = re.search(r"pid (\d+)", first)
    if not m:
        raise SystemExit("%s: no pid on the first line" % txt)
    return int(m.group(1))


def events(path, pid, raw):
    out, names = [], {}
    with open(path, encoding="utf-8", errors="replace", newline="") as f:
        rows = list(csv.reader(f))
    header = [h.strip() for h in rows[0]]
    i_name, i_id, i_pid = header.index("Event Name"), header.index("Event ID"), header.index("PID")
    i_data = header.index("User Data")
    for row in rows[1:]:
        if len(row) <= i_data or row[i_name].strip() != "Microsoft-Windows-Dwm-Api":
            continue
        if int(row[i_pid].strip(), 16) != pid:
            continue
        fields = [c.strip() for c in row[i_data:]]
        if fields == ["DataSize=0"]:
            fields = []
        if not raw:
            fields = [names.setdefault(v, "v%d" % (len(names) + 1)) if varies(v) else v for v in fields]
        out.append((int(row[i_id].strip()), tuple(fields)))
    return out


def main():
    args = sys.argv[1:]
    raw = "--raw" in args
    args = [a for a in args if a != "--raw"]
    if len(args) < 4 or len(args) % 2:
        raise SystemExit(__doc__)
    runs = [(args[k + 1], events(args[k + 1], pid_of(args[k]), raw)) for k in range(0, len(args), 2)]
    base_name, base = runs[0]
    bad = 0
    for name, seq in runs:
        print("%s: %d events" % (name, len(seq)))
    for name, seq in runs[1:]:
        n = max(len(base), len(seq))
        diffs = [k for k in range(n) if (base[k] if k < len(base) else None) != (seq[k] if k < len(seq) else None)]
        for k in diffs[:40]:
            print("  #%d: %s | %s" % (k, base[k] if k < len(base) else "-", seq[k] if k < len(seq) else "-"))
        print("%s vs %s: %d differences" % (base_name, name, len(diffs)))
        bad += bool(diffs)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
