#!/usr/bin/env python
# Compares the images of two scenebench runs: scenecompare.py <dir A> <dir B>. Prints, per image, how many pixels differ and the
# largest channel difference, and writes <dir B>/diff_<name>.bmp (differences amplified) for the ones that differ.

import os
import struct
import sys


def read_bmp(path):
    data = open(path, 'rb').read()
    off, = struct.unpack_from('<I', data, 10)
    w, h = struct.unpack_from('<ii', data, 18)
    return abs(w), abs(h), data[off:], data[:off]


def main():
    a, b = sys.argv[1], sys.argv[2]
    names = sorted(n for n in os.listdir(a) if n.endswith('.bmp') and not n.startswith('diff_'))
    total_bad = 0
    for name in names:
        pb = os.path.join(b, name)
        if not os.path.exists(pb):
            print('%-28s missing in %s' % (name, b))
            total_bad += 1
            continue
        w, h, pa, head = read_bmp(os.path.join(a, name))
        w2, h2, pb2, _ = read_bmp(pb)
        if (w, h) != (w2, h2):
            print('%-28s different sizes' % name)
            total_bad += 1
            continue
        count = 0
        worst = 0
        first = None
        out = bytearray(len(pa))
        for y in range(h):
            for x in range(w):
                i = (y * w + x) * 4
                d = max(abs(pa[i] - pb2[i]), abs(pa[i + 1] - pb2[i + 1]), abs(pa[i + 2] - pb2[i + 2]))
                if d:
                    count += 1
                    worst = max(worst, d)
                    if first is None:
                        first = (x, y, tuple(pa[i:i + 3]), tuple(pb2[i:i + 3]))
                    v = min(255, d * 16 + 32)
                    out[i] = out[i + 1] = out[i + 2] = v
                out[i + 3] = 255
        if count:
            open(os.path.join(b, 'diff_' + name), 'wb').write(head + bytes(out))
            total_bad += 1
        print('%-28s %6d pixels differ, worst %3d %s' % (name, count, worst, first if first else ''))
    print('%d of %d images differ' % (total_bad, len(names)))


if __name__ == '__main__':
    main()
