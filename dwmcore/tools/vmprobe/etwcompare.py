"""Compares the event rates of two etwcap.cmd runs: python -I tools/vmprobe/etwcompare.py <first.csv> <second.csv> [header.h]

tracerpt's CSV has one line per event: provider, type, event id and so on. Events are counted by id and shown per thousand frames
(event 1, SCHEDULE_FRAMEINFO), since two runs never last the same number of frames. Names come from src/EtwEvents.h.
"""
import collections
import csv
import os
import re
import sys


def load(path):
    counts = collections.Counter()
    with open(path, encoding='latin-1', newline='') as f:
        for row in csv.reader(f, skipinitialspace=True):
            if len(row) > 2 and row[0].strip().startswith('Microsoft-Windows-Dwm-Core'):
                counts[int(row[2])] += 1
    return counts


def names():
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'src', 'EtwEvents.h')
    out = {}
    for line in open(path):
        m = re.match(r'constexpr EVENT_DESCRIPTOR EVTDESC_(\w+) = \{(\d+),', line)
        if m:
            out[int(m.group(2))] = m.group(1)
    return out


def main():
    a, b = load(sys.argv[1]), load(sys.argv[2])
    labels = names()
    fa, fb = a[1] or 1, b[1] or 1
    print('events %d, %d; frames %d, %d' % (sum(a.values()), sum(b.values()), fa, fb))
    print('%-4s %-52s %8s %8s %10s %10s' % ('id', 'event', 'first', 'second', 'per kf', 'per kf'))
    for key in sorted(set(a) | set(b)):
        ra, rb = a[key] * 1000.0 / fa, b[key] * 1000.0 / fb
        mark = '  <-- only one' if (a[key] == 0) != (b[key] == 0) else ('  <-- differs' if min(ra, rb) * 1.25 + 5 < max(ra, rb) else '')
        print('%-4d %-52s %8d %8d %10.1f %10.1f%s' % (key, labels.get(key, '?')[:52], a[key], b[key], ra, rb, mark))


main()
