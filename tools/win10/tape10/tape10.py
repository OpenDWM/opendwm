"""Reads a port tape of 10240 or a later build (tools/win10/tape10/tape10.h; docs/win10-plan.md, Phase 3).

  python -I tools/win10/tape10/tape10.py <tape> [summary|counts|dump [n] [start]|notes]

summary  header, notes, record counts
counts   messages by (kernel/user, type, id, DataLength), with the msgmap.py name of the tape's build's sender where
         known
dump     n records from start, with the payload as dwords
"""
import collections
import os
import struct
import sys

HDR = struct.Struct('<QIIQIIQ')
REC = struct.Struct('<IHHIIiIQQ')
MAGIC = 0x30315450414D5744
TYPES = {1: 'recv', 2: 'recvfail', 3: 'reply', 4: 'note', 5: 'dcomp', 6: 'dcomphdr'}
LPC_TYPES = {1: 'request', 2: 'reply', 3: 'datagram', 5: 'port_closed', 6: 'client_died', 10: 'connection_request'}


class Msg:
    __slots__ = ('index', 'type', 'seq', 'tid', 'status', 'qpc', 'ctx', 'raw')

    @property
    def data_length(self):
        return struct.unpack_from('<H', self.raw, 0)[0] if len(self.raw) >= 2 else 0

    @property
    def total_length(self):
        return struct.unpack_from('<H', self.raw, 2)[0] if len(self.raw) >= 4 else 0

    @property
    def lpc_type(self):
        return struct.unpack_from('<H', self.raw, 4)[0] if len(self.raw) >= 6 else 0

    @property
    def kernel(self):
        return bool(self.lpc_type & 0x8000)

    @property
    def pid(self):
        return struct.unpack_from('<Q', self.raw, 8)[0] if len(self.raw) >= 16 else 0

    @property
    def msg_id(self):
        return struct.unpack_from('<I', self.raw, 0x28)[0] if len(self.raw) >= 0x2C else None

    @property
    def payload(self):
        return self.raw[0x28:]


def read(path):
    data = open(path, 'rb').read()
    magic, version, build, freq, pid, session, start = HDR.unpack_from(data, 0)
    if magic != MAGIC:
        raise SystemExit('%s: not a 10240 tape' % path)
    header = dict(version=version, build=build, freq=freq, pid=pid, session=session, start=start)
    out = []
    off = HDR.size
    while off + REC.size <= len(data):
        cb, typ, cbm, seq, tid, status, _, qpc, ctx = REC.unpack_from(data, off)
        if cb < REC.size or off + cb > len(data):
            break   # a record cut by the process ending
        m = Msg()
        m.index, m.type, m.seq, m.tid, m.status, m.qpc, m.ctx = len(out), typ, seq, tid, status, qpc, ctx
        # DComp records (types 5, 6) size their own payloads; raw is the whole payload (dcomptape.py reads them).
        m.raw = data[off + REC.size: off + (cb if typ in (5, 6) else REC.size + cbm)]
        out.append(m)
        off += cb
    return header, out


def sender_names(build):
    """The tape's build's sender names by (id), from msgmap.py's table when it can be imported (19041-19045 share
    shared/dll/win10_19041)."""
    try:
        sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..'))
        import msgmap
        return msgmap.names("19041" if 19041 <= build <= 19045 else str(build))
    except Exception:
        return {}


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    header, recs = read(sys.argv[1])
    cmd = sys.argv[2] if len(sys.argv) > 2 else 'summary'
    if cmd in ('summary', 'notes'):
        print('build %(build)d pid %(pid)d session %(session)d qpc %(freq)d' % header)
        for m in recs:
            if m.type == 4:
                print('note:', m.raw.decode('ascii', 'replace'))
        if cmd == 'notes':
            return 0
        c = collections.Counter(TYPES.get(m.type, m.type) for m in recs)
        print(dict(c))
        lpc = collections.Counter(LPC_TYPES.get(m.lpc_type & 0x7FFF, m.lpc_type & 0x7FFF) + ('/k' if m.kernel else '/u')
                                  for m in recs if m.type == 1)
        print(dict(lpc))
        if recs and header['freq']:     # hosted-mode tapes (dwm.exe --hosted) carry no clock
            print('span %.1f s' % ((recs[-1].qpc - recs[0].qpc) / header['freq']))
    elif cmd == 'counts':
        names = sender_names(header['build'])
        c = collections.Counter()
        for m in recs:
            if m.type == 1 and m.lpc_type & 0x7FFF in (1, 3):
                c[(m.kernel, m.lpc_type & 0x7FFF, m.msg_id, m.data_length)] += 1
        for (k, t, i, n), v in sorted(c.items(), key=lambda kv: (kv[0][0], kv[0][2] or 0)):
            print('%s %-8s %08X len %3d  %6d  %s' % ('K' if k else 'U', LPC_TYPES[t], i or 0, n, v,
                                                   names.get(i, '') if k else ''))
    elif cmd == 'dump':
        n = int(sys.argv[3]) if len(sys.argv) > 3 else 50
        start = int(sys.argv[4]) if len(sys.argv) > 4 else 0
        for m in recs[start:start + n]:
            if m.type == 4:
                print('%6d note %s' % (m.index, m.raw.decode('ascii', 'replace')))
                continue
            words = ' '.join('%08X' % w for w in struct.unpack_from('<%dI' % (len(m.payload) // 4), m.payload))
            print('%6d %-6s tid %5d st %08X %s %s len %3d ctx %X: %s' % (
                m.index, TYPES.get(m.type), m.tid, m.status & 0xFFFFFFFF, 'K' if m.kernel else 'U',
                LPC_TYPES.get(m.lpc_type & 0x7FFF, m.lpc_type), m.data_length, m.ctx, words))
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main())
