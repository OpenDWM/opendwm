"""Compares scripted sessions from dwmsession.sh (docs/plan.md, layer 0 step 8): python -I tools/vmprobe/dwmsessiondiff.py <a.csv> [<b.csv> ...]

One csv prints its sequence; several are compared with the first. Kept: every Dwm-Dwm event, the Dwm-Udwm events dwm.exe writes, with their payloads, and from
the LPC stream only the messages dwm.exe handles itself. udwm's own 5000-range events and window traffic depend on what is on screen, so they are dropped. Timestamps,
pids and tids are dropped too.
"""
import csv, difflib, sys

UDWM_KEEP = {5: "ModeChange", 6: "Transport+", 7: "Transport-", 10: "Composition+", 11: "Composition-", 12: "Kernel+", 13: "Kernel-", 14: "Refresh"}
DWM = {1: "StateAndInput", 2: "StateOutput", 3: "Capabilities", 4: "Overridden", 5: "EnabledByPolicy", 6: "RemotingCaps"}
LPC_KEEP = {0x4000000A, 0x4000000B, 0x4000000D, 0x4000001B, 0x4000001C, 0x40000022, 0x40000023, 0x40000024, 0x4000002A, 0x4000002D, 0x4000002E, 0x4000002F,
            0x40000030, 0x40000032, 0x40000033, 0x40000039, 0x4000003A, 0x4000003B, 0xF0000000}


def payload(row):
    """The user data columns, after the clock, kernel and user time at 16 to 18. tracerpt has already decoded the value maps."""
    values = []
    for field in row[19:]:
        field = field.strip().strip('"').strip()
        if field:
            try:
                values.append(int(field, 0))
            except ValueError:
                values.append(field.replace("Redirection_State_", "").replace("Redirection_Input_", "").replace("Capabilities_", ""))
    return values


def sequence(path):
    out = []
    with open(path, encoding="latin-1", newline="") as f:
        for row in csv.reader(f, skipinitialspace=True):
            if len(row) < 3 or not row[2].strip().isdigit():
                continue
            provider, event = row[0].strip(), int(row[2])
            values = payload(row)
            if provider == "Microsoft-Windows-Dwm-Dwm" and event in DWM:
                if event == 1:
                    out.append("state %s input %s" % tuple(values[:2]))
                elif event == 2:
                    out.append("  -> %s" % values[0])
                elif event == 3:
                    out.append("  capabilities %s %s" % tuple(values[:2]))
                else:
                    out.append("  %s %s" % (DWM[event], values))
            elif provider == "Microsoft-Windows-Dwm-Udwm":
                if event in UDWM_KEEP:
                    out.append("  udwm %s%s" % (UDWM_KEEP[event], " %s" % values if event == 5 else ""))
                elif event == 3 and values and isinstance(values[0], int) and values[0] & 0xFFFFFFFF in LPC_KEEP:
                    out.append("lpc %08X" % (values[0] & 0xFFFFFFFF))
    return out


def collapse(seq):
    """Repeats of a line in a row are one line: their number depends on timing."""
    return [line for i, line in enumerate(seq) if i == 0 or line != seq[i - 1]]


def main():
    seqs = [collapse(sequence(p)) for p in sys.argv[1:]]
    if len(seqs) == 1:
        print("\n".join(seqs[0]))
        return
    print("%s: %d events" % (sys.argv[1], len(seqs[0])))
    for path, seq in zip(sys.argv[2:], seqs[1:]):
        diff = [l for l in difflib.unified_diff(seqs[0], seq, lineterm="", n=1) if not l.startswith(("---", "+++"))]
        print("%s: %d events, %s" % (path, len(seq), "identical" if not diff else "%d diff lines" % len(diff)))
        print("\n".join(diff))


if __name__ == "__main__":
    main()
