"""Compares the clipboard bitmaps of two dwmsnap runs (layer 9): snapdiff.py <dir> <tagA> <tagB>.

For each of the five cases: the header of both, and the pixels that differ, with their bounding box. 32 bpp bottom-up or top-down,
BI_RGB or BI_BITFIELDS, as user32 converts the CF_BITMAP dwmredir put on the clipboard. Reads only; no third-party modules.
"""
import os
import struct
import sys


def load(path):
    data = open(path, 'rb').read()
    off_bits = struct.unpack_from('<I', data, 10)[0]
    size, width, height, planes, bpp, compression = struct.unpack_from('<IiiHHI', data, 14)
    if bpp != 32:
        raise SystemExit('%s: %d bpp' % (path, bpp))
    top_down = height < 0
    height = abs(height)
    rows = []
    stride = width * 4
    for y in range(height):
        src = y if top_down else height - 1 - y
        start = off_bits + src * stride
        row = data[start:start + stride]
        # The alpha byte is undefined in a device bitmap: compare colour only.
        rows.append(bytes(b for i, b in enumerate(row) if i % 4 != 3))
    return width, height, compression, rows


def main():
    folder, tag_a, tag_b = sys.argv[1:4]
    total = 0
    for case in range(5):
        pa = os.path.join(folder, '%s_%d.bmp' % (tag_a, case))
        pb = os.path.join(folder, '%s_%d.bmp' % (tag_b, case))
        if not (os.path.exists(pa) and os.path.exists(pb)):
            print('case %d: missing' % case)
            continue
        wa, ha, ca, ra = load(pa)
        wb, hb, cb, rb = load(pb)
        if (wa, ha) != (wb, hb):
            print('case %d: size %dx%d against %dx%d' % (case, wa, ha, wb, hb))
            total += 1
            continue
        diff = 0
        box = [wa, ha, -1, -1]
        for y in range(ha):
            if ra[y] == rb[y]:
                continue
            for x in range(wa):
                if ra[y][x * 3:x * 3 + 3] != rb[y][x * 3:x * 3 + 3]:
                    diff += 1
                    box = [min(box[0], x), min(box[1], y), max(box[2], x), max(box[3], y)]
        where = ' in %d,%d..%d,%d' % tuple(box) if diff else ''
        print('case %d: %dx%d, compression %d/%d, %d of %d pixels differ%s' % (case, wa, ha, ca, cb, diff, wa * ha, where))
        total += diff != 0
    print('%d case(s) differ' % total)


if __name__ == '__main__':
    main()
