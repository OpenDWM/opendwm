"""Compares two heapwatch dumps: which stacks hold more live memory in the second.

  python -I tools/vmprobe/heapdiff.py <first dump> <second dump> [symbolised frames file] [count]

The third argument is a text file of `<hex address> <name>` lines (see heapwatch in docs/Plan.md), used in place of module+offset.
"""
import sys
from bisect import bisect_right


def load(path):
    head, modules, stacks = '', [], {}
    for line in open(path, errors='replace'):
        parts = line.split()
        if not parts:
            continue
        if parts[0] == 'tick':
            head = line.strip()
        elif parts[0] == 'module':
            modules.append((int(parts[1], 16), int(parts[2]), parts[3]))
        elif parts[0] == 'stack':
            stacks[(parts[1], tuple(parts[5:]))] = (int(parts[2]), int(parts[3]), int(parts[4]))
    return head, sorted(modules), stacks


def main():
    head1, _, first = load(sys.argv[1])
    head2, modules, second = load(sys.argv[2])
    names = {}
    if len(sys.argv) > 3 and sys.argv[3] != '-':
        for line in open(sys.argv[3], errors='replace'):
            parts = line.split(None, 1)
            if len(parts) == 2:
                names[int(parts[0], 16)] = parts[1].strip()
    count = int(sys.argv[4]) if len(sys.argv) > 4 else 15
    bases = [m[0] for m in modules]

    def name(address):
        a = int(address, 16)
        if a in names:
            return names[a]
        i = bisect_right(bases, a) - 1
        if i >= 0 and a < modules[i][0] + modules[i][1]:
            return '%s+0x%X' % (modules[i][2], a - modules[i][0])
        return address

    print(head1)
    print(head2)
    rows = []
    for key, (live, blocks, total) in second.items():
        live0, blocks0, total0 = first.get(key, (0, 0, 0))
        if live != live0 or blocks != blocks0:
            rows.append((live - live0, blocks - blocks0, total - total0, key))
    rows.sort(key=lambda r: -r[0])
    print('net change in live bytes over tracked stacks: %d' % sum(r[0] for r in rows))
    print('live bytes in the second dump: %d' % sum(v[0] for v in second.values()))
    for delta, deltaBlocks, deltaTotal, key in rows[:count]:
        print('\n%+d bytes, %+d blocks, %d allocations, kind %s' % (delta, deltaBlocks, deltaTotal, key[0]))
        for frame in key[1]:
            print('   ', name(frame))
    if len(rows) > count:
        print('\n... shrinking most:')
        for delta, deltaBlocks, deltaTotal, key in rows[-3:]:
            print('%+d bytes, %+d blocks: %s' % (delta, deltaBlocks, ' < '.join(name(f) for f in key[1][:5])))


main()
