"""svctable.py <win32k.sys> <number> (docs/magnifier-plan.md §8; docs/win10-plan.md §6, 2026-11-27): which function
does a win32k system call number reach on that build?

A number is 0x1000 + a position in win32k.sys's W32pServiceTable (section TABLERO; 10240: 8-byte addresses), which is in
alphabetical order, so servicing that adds a call moves every later one. Each entry points at a stub that jumps through
the import table into win32kfull.sys or win32kbase.sys; the import names the function. Prints the entries around the
number. Read the guest's own win32k.sys (vmrun copyFileFromGuestToHost), not the RTM copy in shared/dll/win10_10240.
"""
import struct
import sys


def sections(data):
    pe = struct.unpack_from('<I', data, 0x3C)[0]
    count = struct.unpack_from('<H', data, pe + 6)[0]
    opt = struct.unpack_from('<H', data, pe + 20)[0]
    base = struct.unpack_from('<Q', data, pe + 24 + 24)[0]
    table = pe + 24 + opt
    out = []
    for i in range(count):
        name, vsize, va, rsize, raw = struct.unpack_from('<8sIIII', data, table + 40 * i)
        out.append((name.rstrip(b'\0').decode(), va, vsize, raw, rsize))
    return base, out, pe


def to_off(secs, rva):
    for _, va, vsize, raw, rsize in secs:
        if va <= rva < va + max(vsize, rsize):
            return raw + rva - va
    raise ValueError(hex(rva))


def imports(data, secs, pe, base):
    """{IAT slot VA: 'dll!function'}"""
    dirs = pe + 24 + 112
    imp_rva = struct.unpack_from('<I', data, dirs + 8)[0]
    names = {}
    off = to_off(secs, imp_rva)
    while True:
        oft, _, _, name_rva, ft = struct.unpack_from('<IIIII', data, off)
        if not name_rva:
            break
        dll = data[to_off(secs, name_rva):].split(b'\0')[0].decode()
        thunk = oft or ft
        i = 0
        while True:
            v = struct.unpack_from('<Q', data, to_off(secs, thunk) + 8 * i)[0]
            if not v:
                break
            if not v >> 63:
                fn = data[to_off(secs, v & 0x7FFFFFFF) + 2:].split(b'\0')[0].decode()
            else:
                fn = '#%d' % (v & 0xFFFF)
            names[base + ft + 8 * i] = dll + '!' + fn
            i += 1
        off += 20
    return names


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    data = open(sys.argv[1], 'rb').read()
    index = int(sys.argv[2], 16) & 0xFFF
    base, secs, pe = sections(data)
    tab = [s for s in secs if s[0] == 'TABLERO'][0]
    names = imports(data, secs, pe, base)
    off = tab[3]
    count = 0
    while True:     # the table's entries: addresses in the image
        v = struct.unpack_from('<Q', data, off + 8 * count)[0]
        if not (base <= v < base + 0x10000000):
            break
        count += 1
    print('W32pServiceTable at rva %X: %d entries, 0x1000 to 0x%X' % (tab[1], count, 0x1000 + count - 1))
    for i in range(max(0, index - 2), min(count, index + 3)):
        v = struct.unpack_from('<Q', data, off + 8 * i)[0]
        code = data[to_off(secs, v - base):][:6]
        target = ''
        if code[:2] == b'\xff\x25':     # jmp qword ptr [rip + disp32]
            slot = v + 6 + struct.unpack_from('<i', code, 2)[0]
            target = names.get(slot, 'slot %X' % slot)
        print('%s 0x%X -> %X %s' % ('*' if i == index else ' ', 0x1000 + i, v, target))


main()
