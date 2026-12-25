"""Decodes the frame number dwmdx draws (tools/vmprobe/dwmdx.cpp) from screenshots: python -I dxshots.py <x> <y> <png> [<png> ...]
x, y: the client area's screen origin, from dwmdx.txt. For each screenshot, the frame number, or why there is none:
  torn   the second row is not the complement of the first: two frames in one image
  none   no barcode there: the cells are neither clearly white nor clearly dark
Then whether the numbers advance from one screenshot to the next: a number that does not is a stale frame."""
import sys
from PIL import Image

CELL, X0, Y0 = 8, 8, 8


def decode(img, x, y):
    rows = []
    for row in range(2):
        bits = 0
        for i in range(16):
            px = img.getpixel((x + X0 + i * CELL + CELL // 2, y + Y0 + row * CELL + CELL // 2))
            r, g, b = px[:3]
            if r > 230 and g > 230 and b > 230:
                bits |= 1 << i
            elif max(r, g, b) > 220:
                return None, 'none'
        rows.append(bits)
    if rows[0] ^ rows[1] != 0xFFFF:
        return None, 'torn'
    return rows[0], 'ok'


def main():
    x, y = int(sys.argv[1]), int(sys.argv[2])
    last = None
    bad = 0
    for path in sys.argv[3:]:
        img = Image.open(path).convert('RGB')
        n, why = decode(img, x, y)
        note = ''
        if n is not None and last is not None and n == last:
            note = 'STALE'
            bad += 1
        if n is None:
            bad += 1
        print('%-40s %s %s' % (path, n if n is not None else why.upper(), note))
        if n is not None:
            last = n
    print('bad %d of %d' % (bad, len(sys.argv) - 3))
    return 1 if bad else 0


sys.exit(main())
