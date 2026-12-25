"""Reads the DirectComposition records of a 10240 tape (tools/win10/tape10/tape10.h; docs/dcomp-plan.md, D0).

  python -I tools/win10/tape10/dcomptape.py <tape> [summary|census|channel <n>...|targets|frames|dump <frame id> [channel]]

summary  dcomp calls by ordinal, frames, batch-list headers by type, channels opened and closed
census   per channel, then in total: commands by opcode and resource types created, with dcompmap.py's names; the
         decoding checks of D2's exit (unknown opcodes, size mismatches, unresolved handles, malformed items)
channel  the same for the channels named
targets  hwnd targets: the port's 0x40000044/0x40000045, dwmredir's ReferenceSharedResourceOnDwmChannel (1014), and
         the application channel that duplicates the same system visual (CHANNEL_DUPLICATEHANDLEONTARGET, 0x15)
frames   one line per frame: id, headers, commands, bytes, surface updates
dump     the commands of one frame (or one channel of it), decoded

A channel is named after its client when the tape's <name>.windows.txt (the workload's window list: hwnd pid name
class) gives the process of an hwnd target whose system visual the channel duplicated.
"""
import collections
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.dirname(HERE))
import tape10  # noqa: E402
import dcompmap  # noqa: E402

CALL = struct.Struct('<II5Q4Q')
BATCH = struct.Struct('<Q40sII')
ORDINALS = {510: 'TokenManagerOpenSectionAndEvents', 1000: 'CreateConnection', 1001: 'GetConnectionBatch',
            1002: 'DestroyConnection', 1003: 'CreateDwmChannel', 1004: 'DestroyChannel', 1006: 'SubmitDWMBatch',
            1007: 'BeginFrame', 1008: 'GetFrameSurfaceUpdates', 1009: 'GetFrameLegacyTokens', 1011: 'ConfirmFrame',
            1012: 'RetireFrame', 1013: 'DiscardFrame', 1014: 'ReferenceSharedResourceOnDwmChannel'}
HEADER_TYPES = {5: 'open', 6: 'close', 7: 'app batch', 8: 'dwm batch'}


def find_channel_ops(ops):
    by_name = {d['name']: op for op, d in ops.items() if d['name']}
    return (by_name['CHANNEL_CREATERESOURCE'],
            by_name['CHANNEL_DELETERESOURCE'],
            by_name.get('CHANNEL_DUPLICATEHANDLE', -1),
            by_name['CHANNEL_DUPLICATEHANDLEONTARGET'])


class Call:
    def __init__(self, m):
        self.index, self.status, self.tid, self.qpc = m.index, m.status, m.tid, m.qpc
        self.ordinal, cb, *rest = CALL.unpack_from(m.raw, 0)
        self.args, self.outs = rest[:5], rest[5:]
        self.blob = m.raw[CALL.size:CALL.size + cb]


class Header:
    def __init__(self, m):
        self.index, self.qpc = m.index, m.qpc
        self.frame, raw, c, _ = BATCH.unpack_from(m.raw, 0)
        self.type, = struct.unpack_from('<I', raw, 0)
        self.channel, = struct.unpack_from('<I', raw, 16)
        self.blocks = []
        off = BATCH.size
        for _ in range(c):
            cb, = struct.unpack_from('<I', m.raw, off)
            self.blocks.append(m.raw[off + 4:off + 4 + cb])
            off += 4 + ((cb + 3) & ~3)


def load(path):
    header, recs = tape10.read(path)
    events = []
    for m in recs:
        if m.type == 5:
            events.append(Call(m))
        elif m.type == 6:
            events.append(Header(m))
        elif m.type == 1:
            events.append(m)
    return header, events


def commands(block):
    """(offset, opcode, handle, command bytes) of each item; a malformed item ends the block with opcode None."""
    off = 0
    while off < len(block):
        if off + 4 > len(block):
            yield off, None, None, b''
            return
        cb, = struct.unpack_from('<I', block, off)
        if cb < 8 or cb & 3 or off + cb > len(block):
            yield off, None, None, b''
            return
        cmd = block[off + 4:off + cb]
        op, = struct.unpack_from('<I', cmd, 0)
        handle = struct.unpack_from('<I', cmd, 4)[0] if len(cmd) >= 8 else 0
        yield off, op, handle, cmd
        off += cb


def size_ok(rule, n):
    kind, v = rule.split()
    return n == int(v) if kind == '=' else n >= int(v)


class Decoder:
    """Decodes batches in tape order, keeping each channel's handle table (handle -> resource type) for the checks."""

    def __init__(self, build=10240):
        dcompmap.set_build(19041 if build >= 19041 else 10240)
        self.ops, self.types, _, _, _ = dcompmap.table()
        self.op_create, self.op_delete, self.op_dup_source, self.op_dup_target = find_channel_ops(self.ops)
        self.tables = collections.defaultdict(dict)     # channel -> {handle: type or None (duplicated)}
        self.unknown = collections.Counter()
        self.badsize = collections.Counter()
        self.unresolved = collections.Counter()
        self.malformed = 0
        self.by_channel = collections.defaultdict(collections.Counter)
        self.created = collections.defaultdict(collections.Counter)
        self.dups = []                                  # (channel, source channel, source handle, handle)

    def header(self, h):
        if h.type == 5:
            self.tables[h.channel] = {}
        elif h.type == 6:
            self.tables.pop(h.channel, None)
        for block in h.blocks:
            self.block(h.channel, block)

    def block(self, ch, block):
        table = self.tables[ch]
        for off, op, handle, cmd in commands(block):
            if op is None:
                self.malformed += 1
                return
            self.by_channel[ch][op] += 1
            d = self.ops.get(op)
            if not d:
                self.unknown[op] += 1
                continue
            if not size_ok(d['size'], len(cmd)):
                self.badsize[(op, len(cmd))] += 1
                continue
            words = struct.unpack_from('<%dI' % (len(cmd) // 4), cmd)
            if op == self.op_create:
                table[words[1]] = words[2]
                self.created[ch][words[2]] += 1
            elif op == self.op_delete:
                table.pop(words[1], None)
            elif op == self.op_dup_target:
                src = self.tables.get(words[1], {})
                table[words[3]] = src.get(words[2])
                self.dups.append((ch, words[1], words[2], words[3]))
            elif op == self.op_dup_source:
                if words[1] not in table:
                    self.unresolved[op] += 1
                self.tables[words[2]][words[3]] = table.get(words[1])
            else:
                if d['type'] is not None and handle not in table:
                    self.unresolved[op] += 1
                if d['opt'] is not None and len(words) > 2 and words[2] and words[2] not in table:
                    self.unresolved[op] += 1


def op_name(ops, op):
    d = ops.get(op)
    return (d['name'] or d['handler'] or '?') if d else 'unknown'


def type_name(types, t):
    d = types.get(t)
    return d['cls'] if d and d['cls'] else '?'


def read_windows(tape):
    """{hwnd: 'process (class)'} from <tape>.windows.txt (lines: hwnd pid process class title; `#` lines are notes)."""
    path = re.sub(r'\.tape$', '', tape) + '.windows.txt'
    out = {}
    if os.path.exists(path):
        for line in open(path, encoding='utf-8', errors='replace'):
            parts = line.split()
            if len(parts) >= 3 and parts[0].isdigit():
                out.setdefault(int(parts[0]), '%s (%s)' % (parts[2], parts[3] if len(parts) > 3 else ''))
    return out


def targets(events):
    """[(hwnd, topmost, handle, system channel, system handle, status)] in tape order, from 0x40000044 and the 1014
    call that follows it on the port thread."""
    out, pending = [], {}
    for e in events:
        if isinstance(e, tape10.Msg) and e.kernel and e.msg_id == 0x40000044:
            p = e.payload
            hwnd, = struct.unpack_from('<Q', p, 4)
            top, = struct.unpack_from('<I', p, 0xC)
            handle, = struct.unpack_from('<Q', p, 0x10)
            pending[handle] = (hwnd, top)
        elif isinstance(e, Call) and e.ordinal == 1014:
            hwnd, top = pending.pop(e.args[1], (None, None))
            out.append((hwnd, top, e.args[1], e.outs[0], e.outs[1], e.status))
    return out


def client_names(events, windows, app_channels, op_dup_target):
    """{application channel: client(s)} through the hwnd targets' system visuals (dwmredir's DWM channel duplicates
    them too; only application channels are named). The kernel reuses a system visual's handle once its window is
    gone, so a duplicate (0x15) is matched with the reference (1014) of the handle nearest to it in time: the
    application's commit and dwmredir's reference of a new target come within milliseconds of each other, in either
    order, while the handle's previous holder is seconds away."""
    held = collections.defaultdict(list)       # (system channel, handle) -> [(event index, name)]
    pending = {}
    dups = []                                   # (event index, channel, system channel, handle)
    for i, e in enumerate(events):
        if isinstance(e, tape10.Msg) and e.kernel and e.msg_id == 0x40000044:
            pending[struct.unpack_from('<Q', e.payload, 0x10)[0]] = struct.unpack_from('<Q', e.payload, 4)[0]
        elif isinstance(e, Call) and e.ordinal == 1014:
            hwnd = pending.pop(e.args[1], None)
            if e.status >= 0:       # a reference no 0x40000044 announced holds the handle too, unnamed
                held[(e.outs[0], e.outs[1])].append((e.qpc, windows.get(hwnd, 'hwnd %X' % hwnd) if hwnd is not None
                                                     else None))
        elif isinstance(e, Header) and e.type == 7 and e.channel in app_channels:
            for b in e.blocks:
                for off, op, handle, cmd in commands(b):
                    if op is None:
                        break
                    if op == op_dup_target and len(cmd) >= 16:
                        dups.append((e.qpc, e.channel) + struct.unpack_from('<II', cmd, 4))
    names = collections.defaultdict(list)
    for t, ch, sch, sh in dups:
        owners = held.get((sch, sh))
        if not owners:
            continue
        name = min(owners, key=lambda o: abs(o[0] - t))[1]
        if name and name not in names[ch]:
            names[ch].append(name)
    return {ch: ', '.join(n) for ch, n in names.items()}


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    path = sys.argv[1]
    cmd = sys.argv[2] if len(sys.argv) > 2 else 'summary'
    header, events = load(path)
    calls = [e for e in events if isinstance(e, Call)]
    headers = [e for e in events if isinstance(e, Header)]

    if cmd == 'summary':
        print('build %(build)d pid %(pid)d session %(session)d' % header)
        c = collections.Counter((e.ordinal, e.status >= 0) for e in calls)
        for (o, ok), n in sorted(c.items()):
            print('  %4d %-36s %-6s %8d' % (o, ORDINALS.get(o, '?'), 'ok' if ok else 'failed', n))
        c = collections.Counter(h.type for h in headers)
        print('headers:', ', '.join('%s %d' % (HEADER_TYPES.get(t, t), n) for t, n in sorted(c.items())))
        print('bytes: app %d, dwm %d' % (sum(len(b) for h in headers if h.type == 7 for b in h.blocks),
                                         sum(len(b) for h in headers if h.type == 8 for b in h.blocks)))
        print('frames: %d begun, %d with batches' % (sum(1 for e in calls if e.ordinal == 1007 and e.status >= 0),
                                                     len({h.frame for h in headers})))
        failed = [e for e in calls if e.status < 0]
        for e in failed[:10]:
            print('  failed: #%d %s %08X' % (e.index, ORDINALS.get(e.ordinal, e.ordinal), e.status & 0xFFFFFFFF))
    elif cmd == 'census':
        dec = Decoder(header['build'])
        app_channels, dwm_channels = set(), set()
        for h in headers:
            dec.header(h)
            (app_channels if h.type == 7 else dwm_channels if h.type == 8 else set()).add(h.channel)
        names = client_names(events, read_windows(path), app_channels, dec.op_dup_target)
        for group, chans in (('application channels', app_channels), ('DWM channels', dwm_channels)):
            total = collections.Counter()
            created = collections.Counter()
            for ch in sorted(chans):
                total.update(dec.by_channel[ch])
                created.update(dec.created[ch])
                print('channel %d%s: %d commands, %d resources' % (
                    ch, (' ' + names[ch]) if ch in names else '', sum(dec.by_channel[ch].values()),
                    sum(dec.created[ch].values())))
            print('\n== %s: %d commands' % (group, sum(total.values())))
            for op, n in total.most_common():
                print('  0x%03X %-44s %8d' % (op, op_name(dec.ops, op), n))
            print('  -- resources created')
            for t, n in created.most_common():
                print('  %3d %-44s %8d' % (t, type_name(dec.types, t), n))
            print()
        print('checks: unknown opcodes %d, size mismatches %d, unresolved handles %d, malformed items %d' % (
            sum(dec.unknown.values()), sum(dec.badsize.values()), sum(dec.unresolved.values()), dec.malformed))
        for (op, n), c in dec.badsize.most_common(10):
            print('  size: 0x%03X %s size %d (rule %s) x%d' % (op, op_name(dec.ops, op), n, dec.ops[op]['size'], c))
        for op, c in dec.unknown.most_common(10):
            print('  unknown: 0x%03X x%d' % (op, c))
        for op, c in dec.unresolved.most_common(10):
            print('  unresolved: 0x%03X %s x%d' % (op, op_name(dec.ops, op), c))
    elif cmd == 'channel':
        dec = Decoder(header['build'])
        for h in headers:
            dec.header(h)
        for ch in (int(c) for c in sys.argv[3:]):
            print('channel %d: %d commands' % (ch, sum(dec.by_channel[ch].values())))
            for op, n in dec.by_channel[ch].most_common():
                print('  0x%03X %-44s %8d' % (op, op_name(dec.ops, op), n))
            print('  -- resources created')
            for t, n in dec.created[ch].most_common():
                print('  %3d %-44s %8d' % (t, type_name(dec.types, t), n))
    elif cmd == 'targets':
        windows = read_windows(path)
        dec = Decoder(header['build'])
        for h in headers:
            dec.header(h)
        apps = collections.defaultdict(list)
        for ch, sch, sh, h in dec.dups:
            apps[(sch, sh)].append((ch, h))
        for e in events:
            if isinstance(e, tape10.Msg) and e.kernel and e.msg_id == 0x40000045:
                hwnd, = struct.unpack_from('<Q', e.payload, 4)
                print('#%d destroy hwnd %X %s' % (e.index, hwnd, windows.get(hwnd, '')))
        for hwnd, top, handle, sch, sh, st in targets(events):
            print('hwnd %s topmost %s handle %X -> 1014 %08X: system channel %d handle %d; duplicated into %s %s' % (
                '%X' % hwnd if hwnd is not None else '?', top, handle, st & 0xFFFFFFFF, sch, sh,
                apps.get((sch, sh), 'nothing'), windows.get(hwnd, '')))
    elif cmd == 'frames':
        by = collections.defaultdict(list)
        for h in headers:
            by[h.frame].append(h)
        surf = collections.Counter()
        for e in calls:
            if e.ordinal == 1008 and e.status >= 0:
                surf[e.outs[0]] += e.outs[1]
        for f in sorted(by):
            hs = by[f]
            print('frame %d: %d headers, %d commands, %d bytes, %d surface updates' % (
                f, len(hs), sum(1 for h in hs for b in h.blocks for _ in commands(b)),
                sum(len(b) for h in hs for b in h.blocks), surf[f]))
    elif cmd == 'dump':
        frame = int(sys.argv[3])
        only = int(sys.argv[4]) if len(sys.argv) > 4 else None
        dcompmap.set_build(19041 if header['build'] >= 19041 else 10240)
        ops = dcompmap.table()[0]
        for h in headers:
            if h.frame != frame or (only is not None and h.channel != only):
                continue
            print('#%d %s channel %d' % (h.index, HEADER_TYPES.get(h.type, h.type), h.channel))
            for b in h.blocks:
                for off, op, handle, c in commands(b):
                    if op is None:
                        print('    +%X malformed' % off)
                        break
                    words = ' '.join('%08X' % w for w in struct.unpack_from('<%dI' % (len(c) // 4), c)[2:])
                    print('    0x%02X %-36s h %-5d %s' % (op, op_name(ops, op), handle, words))
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main())
