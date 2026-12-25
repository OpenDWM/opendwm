"""Checks a screenshot of dcompprobe's scene at twelve points of its spec (dcompprobe.cpp; docs/dcomp-plan.md, D2g).

  python -I tools/win10/dcompprobe/probecheck.py [--transforms | --diagnostics | --effects] <screenshot.png> <probe.log>
      [<golden.png> <golden log>]

--transforms checks the --transforms scene instead (D7a): each point is where the transform puts its surface's colour
or takes it away, the opposite of what the untransformed surface shows there. --diagnostics checks the --diagnostics
scene (D7b): heat maps in place of the red surfaces, and the redraw regions' colour over one, any of its four.
--effects checks the --effects scene (D7d): each filter effect's output on its red surface, and where it leaves the white;
the turbulence's two points must differ from each other and from the white (a colour of None).

The client's screen origin is the probe log's last "client at (x, y)" line. A point passes when each channel is within
3 of the spec's colour. With a golden screenshot (d4.02.probe.png: Windows' own DWM), its colour at the same client
point is printed too. The two cyan points are the offset animation's at rest (D3). The exit code is the number of
points that fail.
"""
import re
import sys

from PIL import Image

WHITE, RED, GREEN, BLUE50 = (255, 255, 255), (255, 0, 0), (0, 255, 0), (127, 127, 255)
YELLOW, MAGENTA, GRAY, CYAN = (255, 255, 0), (255, 0, 255), (128, 128, 128), (0, 255, 255)
# (client x, client y, colour, what)
POINTS = [
    (10, 10, WHITE, 'background'),
    (120, 95, RED, 'red surface'),
    (290, 95, GREEN, 'green, inside its clip'),
    (390, 95, WHITE, 'green, clipped away'),
    (120, 265, BLUE50, 'blue at opacity 0.5 over white'),
    (340, 265, YELLOW, 'yellow swap chain'),
    (510, 57, MAGENTA, 'magenta, scaled 0.5'),
    (610, 130, WHITE, 'magenta, outside its scale'),
    (560, 265, GRAY, 'gray, rotated 60 degrees about y'),
    (480, 265, WHITE, 'gray, outside its rotation'),
    (570, 410, CYAN, 'cyan at rest (x 520)'),
    (70, 410, WHITE, 'cyan gone from its start (x 20)'),
]
BLUE = (0, 0, 255)
TRANSFORM_POINTS = [
    (10, 10, WHITE, 'background'),
    (90, 30, RED, 'red, rotated 45 degrees: its top corner'),
    (45, 45, WHITE, 'red, rotated: its unrotated corner'),
    (390, 130, GREEN, 'green, skewed along x: past its unskewed right edge'),
    (260, 130, WHITE, 'green, skewed: its unskewed left side'),
    (495, 150, BLUE, 'blue, turned 90 degrees at rest: below its unturned bottom'),
    (430, 85, WHITE, 'blue, turned: its unturned left end'),
]
# Red under D2D's blue, yellow, green and purple at alpha 0.4, one per frame in turn (10240's CurrentRedrawRegionColor).
REDRAWN = [(153, 0, 102), (255, 102, 0), (153, 51, 0), (204, 0, 51)]
DIAGNOSTICS_POINTS = [
    (10, 10, WHITE, 'background'),
    (90, 90, GREEN, 'red, heat map of green'),
    (260, 60, BLUE50, 'red, heat map of blue at 0.5'),
    (315, 115, (63, 63, 255), 'two heat maps of blue at 0.5, overlapping'),
    (370, 170, BLUE50, 'the second alone'),
    (90, 250, GREEN, 'red, under a visual with a heat map of green'),
    (490, 90, REDRAWN, 'red, redraw regions'),
    (430, 90, WHITE, 'beside the redraw regions'),
]
EFFECT_POINTS = [
    (10, 10, WHITE, 'background'),
    (90, 90, (255, 128, 128), 'brightness, black point (0, 0.5)'),
    (230, 90, (128, 0, 0), 'linear transfer, red to 0.5'),
    (370, 90, YELLOW, 'table transfer, green to 1'),
    (510, 90, GREEN, 'colour matrix, red into green'),
    (90, 240, (0, 0, 0), 'shadow'),
    (25, 240, WHITE, 'shadow, 15 pixels out'),
    (200, 210, RED, 'affine transform, scale 0.5'),
    (260, 270, WHITE, 'affine transform, beyond the scaled surface'),
    (345, 240, RED, 'xor: the surface alone'),
    (395, 240, WHITE, 'xor: both'),
    (445, 240, RED, 'xor: the moved surface alone'),
    (530, 240, RED, 'blur, the middle'),
    (600, 240, WHITE, 'blur, 20 pixels out'),
    (50, 350, None, 'turbulence'),
    (130, 430, None, 'turbulence'),
    (160, 390, WHITE, 'beyond the turbulence'),
    (182, 390, RED, 'hard blur, at its edge'),
    (176, 390, WHITE, 'hard blur, past its edge'),
    (370, 390, (54, 54, 54), 'saturation 0'),
    (510, 390, (0, 109, 109), 'hue rotation 180'),
]
TOLERANCE = 3


def origin(log):
    found = None
    with open(log, encoding='utf-8', errors='replace') as f:
        for line in f:
            m = re.search(r'client at \((-?\d+), (-?\d+)\)', line)
            if m:
                found = int(m.group(1)), int(m.group(2))
    if not found:
        sys.exit(f'{log}: no "client at" line')
    return found


def main(argv):
    points = POINTS
    if argv and argv[0] == '--transforms':
        points = TRANSFORM_POINTS
        argv = argv[1:]
    elif argv and argv[0] == '--diagnostics':
        points = DIAGNOSTICS_POINTS
        argv = argv[1:]
    elif argv and argv[0] == '--effects':
        points = EFFECT_POINTS
        argv = argv[1:]
    if len(argv) not in (2, 4):
        sys.exit(__doc__)
    shot = Image.open(argv[0]).convert('RGB')
    ox, oy = origin(argv[1])
    golden = None
    if len(argv) == 4:
        golden = Image.open(argv[2]).convert('RGB'), origin(argv[3])
    print(f'client at ({ox}, {oy})' + (f'; golden at {golden[1]}' if golden else ''))
    failed = 0
    varied = []
    for x, y, want, what in points:
        got = shot.getpixel((ox + x, oy + y))
        if want is None:    # varies: differs from the white and from the other varying points
            ok = got != WHITE and got not in varied
            varied.append(got)
        else:
            ok = any(all(abs(a - b) <= TOLERANCE for a, b in zip(got, colour))
                     for colour in (want if isinstance(want, list) else [want]))
        if not ok:
            failed += 1
        tag = 'ok' if ok else 'FAIL'
        g = ''
        if golden:
            gx, gy = golden[1]
            g = f'  golden {golden[0].getpixel((gx + x, gy + y))}'
        print(f'{tag:4} ({x:3}, {y:3}) want {want} got {got}{g}  {what}')
    print(f'{failed} of {len(points)} points fail')
    return failed


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
