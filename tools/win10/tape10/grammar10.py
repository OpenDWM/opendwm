"""Checks a translated 10240 tape (dwm_translate10's output: Win7 ids) against the event grammar of
dwmredir/docs/dwmredir.md section 5 (docs/win10-plan.md, Phase 3 exit: "0 grammar violations").

  python -I tools/win10/tape10/grammar10.py <x.w7.tape> [-v]

Violations (exit 1 if any):
  R3  ChildLink (0x40000011) names a window that does not exist (either end; a null parent is allowed)
  R5  CreateSprite (0x40000002) names a window that does not exist, or a sprite that already exists
  R7  ChildDestroy (0x40000013) of a window that still has a live sprite (Win7: the sprite always dies first)
  ID  a kernel message whose id is not a Win7 id the stack routes (the translator let a 10240 id through)
Notes (counted, not violations; rule 12 says they are normal in races):
  messages about an unknown HWND or HSPRITE, ChildCreate of a window that exists (handle reuse without a destroy).
"""
import collections
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tape10  # noqa: E402

# Win7 kernel ids that some receiver handles (dwmredir/docs/dwmredir.md §4, dwm/docs/dwm.md §4,
# udwm/docs/CWindowList.md): anything else from the kernel would mean the translator passed a 10240 id.
WIN7_KERNEL_IDS = {
    0x40000001, 0x40000002, 0x40000003, 0x40000004, 0x40000005, 0x40000006, 0x40000007, 0x40000008, 0x40000009,
    0x4000000A, 0x4000000B, 0x4000000C, 0x4000000E, 0x40000010, 0x40000011, 0x40000012, 0x40000013, 0x40000014,
    0x40000015, 0x40000016, 0x40000017, 0x40000018, 0x4000001A, 0x4000001B, 0x4000001C, 0x40000029, 0x4000002C,
    0x40000032, 0x40000033, 0x40000034, 0x40000036, 0x40000037, 0x40000038, 0x4000003A, 0x4000003B, 0x4000003F,
    0x40000043, 0x40000044, 0x40000045, 0x40000050, 0x80000006, 0x8000000A, 0x8000000B, 0x80000011,
    # The magnifier (udwm CMagnifierControl; docs/magnifier-plan.md): window create, destroy, colour, filter list,
    # textures, the sync capture, then the desktop's colour and transform.
    0x40000047, 0x40000048, 0x40000049, 0x4000004A, 0x4000004B, 0x4000004C, 0x4000004E, 0x4000004F,
    # OpenDWM's own (dwmredir/src/RedirectionCommands.h): DirectComposition hwnd targets created and destroyed, shared
    # thumbnail visuals registered.
    0x4F000011, 0x4F000012, 0x4F000013,
    # OpenDWM's own (udwm/src/DwmMessages.h; docs/magnifier-plan.md §8): the magnifier's slicer, and its capture.
    0x4F000017, 0x4F000018,
    # OpenDWM's own (dwmredir/src/RedirectionCommands.h; docs/win10-plan.md §4): a FlipEx swap chain bound to a window.
    0x4F000019,
    # OpenDWM's own (udwm/src/DwmMessages.h; udwm/docs/CTransitionScheduler.md): a window's transition target.
    0x4F00001E,
    # OpenDWM's own (dwmredir/src/RedirectionCommands.h; docs/dwmapi-stubs-plan.md section 3.4): ChildCreate with the
    # window's ExStyle2.
    0x4F000023,
    # OpenDWM's own (udwm/src/DwmMessages.h; udwm/src/platform/MitHitTest.cpp): 19041 EditionUpdateCursorAsync.
    0x4F000024,
    # OpenDWM's own (dwmredir/src/RedirectionCommands.h; docs/dpi-plan.md): a sprite's DPI.
    0x4F000026,
    # OpenDWM's report of a DComp target's region (19041's UpdateVisRgn, UpdateLargeVisRgn)
    0x4F000027,
}

# Kernel ids whose +4 is an HWND, and those whose +4 is an HSPRITE (Win7 numbering).
HWND_IDS = {0x40000009, 0x4000000C, 0x4000000E, 0x40000012, 0x40000014, 0x40000015, 0x40000016,
            0x40000037, 0x4000003F, 0x8000000A, 0x40000017, 0x40000018, 0x4F000011, 0x4F000012,
            0x4F000013, 0x4F000019, 0x4F00001E, 0x4F000027}
SPRITE_IDS = {0x40000003, 0x40000005, 0x40000006, 0x40000007, 0x4F000026}


def q(p, off):
    return struct.unpack_from('<Q', p, off)[0]


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    verbose = '-v' in sys.argv
    header, recs = tape10.read(sys.argv[1])
    windows = set()
    sprites = {}            # hsprite -> hwnd
    sprite_of = {}          # hwnd -> hsprite
    viol = collections.Counter()
    notes = collections.Counter()
    examples = collections.defaultdict(list)

    def bad(rule, m, text):
        viol[rule] += 1
        if len(examples[rule]) < 5:
            examples[rule].append('#%d %s' % (m.index, text))

    for m in recs:
        if m.type != 1 or not m.kernel or m.lpc_type & 0x7FFF not in (1, 3):
            continue
        p = m.payload
        i = m.msg_id
        if i not in WIN7_KERNEL_IDS:
            bad('ID', m, '%08X' % i)
            continue
        if i in (0x40000010, 0x4F000023):           # ChildCreate
            h = q(p, 4)
            if h in windows:
                notes['ChildCreate of an existing window'] += 1
            windows.add(h)
        elif i == 0x40000011:                       # ChildLink
            h, parent = q(p, 4), q(p, 12)
            if h not in windows:
                bad('R3', m, 'link of unknown %X' % h)
            if parent and parent not in windows:
                bad('R3', m, 'link of %X to unknown parent %X' % (h, parent))
        elif i == 0x40000013:                       # ChildDestroy
            h = q(p, 4)
            if h not in windows:
                notes['ChildDestroy of an unknown window'] += 1
            if h in sprite_of:
                bad('R7', m, 'window %X destroyed with live sprite %X' % (h, sprite_of[h]))
                sprites.pop(sprite_of.pop(h), None)
            windows.discard(h)
        elif i == 0x40000002:                       # CreateSprite
            s, h = q(p, 4), q(p, 12)
            if h and h not in windows:
                bad('R5', m, 'sprite %X of unknown window %X' % (s, h))
            if s in sprites:
                bad('R5', m, 'sprite %X created twice' % s)
            sprites[s] = h
            if h:
                sprite_of[h] = s
        elif i == 0x40000003:                       # DestroySprite
            s = q(p, 4)
            h = sprites.pop(s, None)
            if h is None:
                notes['DestroySprite of an unknown sprite'] += 1
            elif sprite_of.get(h) == s:
                del sprite_of[h]
        elif i in SPRITE_IDS:
            if q(p, 4) not in sprites:
                notes['%08X about an unknown sprite' % i] += 1
        elif i in HWND_IDS:
            h = q(p, 4)
            if h and h not in windows:
                notes['%08X about an unknown window' % i] += 1

    total = sum(viol.values())
    print('%s: %d violations %s' % (sys.argv[1], total, dict(viol)))
    for k, v in sorted(notes.items()):
        print('  note: %-45s %d' % (k, v))
    print('  at end: %d windows, %d sprites' % (len(windows), len(sprites)))
    if verbose or total:
        for rule, ex in examples.items():
            for e in ex:
                print('  %s %s' % (rule, e))
    return 1 if total else 0


if __name__ == '__main__':
    sys.exit(main())
