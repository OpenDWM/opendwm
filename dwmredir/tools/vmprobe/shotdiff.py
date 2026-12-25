"""Compares the screenshots of two sessions (tools/vmprobe/dwmredirsession.sh): python -I shotdiff.py <dir> <tag a> <tag b> [diff dir]
For each step, the share of pixels that differ outside the taskbar's clock, and their bounding box. With a diff dir, writes an image of
each difference. The clock and the cursor differ between any two runs; anything else is worth a look."""
import os, sys
from PIL import Image, ImageChops

def main():
    d, a, b = sys.argv[1:4]
    out = sys.argv[4] if len(sys.argv) > 4 else None
    shots = sorted(f[len(a) + 1:] for f in os.listdir(d) if f.startswith(a + "-") and f.endswith(".png"))
    worst = 0.0
    for s in shots:
        pa, pb = os.path.join(d, a + "-" + s), os.path.join(d, b + "-" + s)
        if not os.path.exists(pb):
            print("%-24s missing in %s" % (s, b))
            continue
        ia, ib = Image.open(pa).convert("RGB"), Image.open(pb).convert("RGB")
        if ia.size != ib.size:
            print("%-24s sizes %s and %s" % (s, ia.size, ib.size))
            continue
        w, h = ia.size
        diff = ImageChops.difference(ia, ib).convert("L").point(lambda v: 255 if v > 24 else 0)
        # The clock: the right end of the taskbar.
        diff.paste(0, (w - 140, h - 44, w, h))
        box = diff.getbbox()
        n = sum(1 for v in diff.getdata() if v)
        share = 100.0 * n / (w * h)
        worst = max(worst, share)
        print("%-24s %7.3f%%  %s" % (s, share, box or ""))
        if out and box:
            os.makedirs(out, exist_ok=True)
            diff.save(os.path.join(out, s))
    print("worst %.3f%%" % worst)

main()
