"""Summarises a session tape (tests/TapeSpec.h): python -I tools/tapedump.py <tape> [counts|threads|msgs|grammar|dump N]"""
import collections, re, struct, sys, os
HERE = os.path.dirname(os.path.abspath(__file__))
SPEC = open(os.path.join(HERE, "..", "tests", "TapeSpec.h")).read()
IMPORTS = re.findall(r'\{ "([\w.]+)", "([#\w]+)", \d', SPEC)
SLOTS = ["CreateWindow", "DestroyWindow", "CreateSprite", "DestroySprite", "ShowHide", "MoveSize", "ZOrder", "ReparentingFromDesktop", "StyleChange", "OwnerChange", "ClientMarginsChange", "ClientGlassChange", "ActivationChange", "AlphaChange", "BlurBehindChange", "ClipChange", "DXContentChange", "ContentProtectionChange", "GDISurfaceChange", "GhostChange", "ForceIconicRepresentationChange", "Flip3DWindowPolicyChange", "ForceDisconnectClientNode", "HasIconicBitmapChange", "TransitionsForceDisabledChange", "LivePreviewExcludeChange", "ForceActiveWindowAppearanceChange", "DisallowPeekChange", "GetWindowBounds", "GetClientVideoMemory", "ProcessAsyncDwmMessage", "ProcessSyncDwmMessage", "ProcessBackChannelMessage", "UpdateScene", "ParametrizedRenderingChange", "BackChannelCallback"]
EXPORTS = re.findall(r'"(Dwm\w+)"', SPEC.split("g_rgTapeExportNames")[1].split("};")[0])
TYPES = {1: "imp", 2: "exp>", 3: "exp<", 4: "cli>", 5: "cli<", 6: "get>", 7: "get<", 8: "held", 9: "row", 10: "fcinit", 11: "fcrow", 12: "flushout", 13: "timingrow"}

def records(path):
    b = open(path, "rb").read()
    magic, ver, base, pid, _ = struct.unpack_from("<IIQII", b, 0)
    assert magic == 0x45504154 and ver == 1
    o = 24
    while o + 40 <= len(b):
        cb, t, i, tid, seq, argc, nb, err, ret = struct.unpack_from("<8IQ", b, o)
        if cb == 0 or o + cb > len(b):
            break
        args = struct.unpack_from("<%dQ" % argc, b, o + 40)
        p = o + 40 + 8 * argc
        blobs = []
        for _ in range(nb):
            ia, kind, n, _r = struct.unpack_from("<4I", b, p)
            blobs.append((ia, chr(kind), b[p + 16:p + 16 + n]))
            p += 16 + n
        yield dict(type=t, id=i, tid=tid, seq=seq, args=args, blobs=blobs, ret=ret, err=err)
        o += cb

def msg(r):
    for ia, k, d in r["blobs"]:
        if ia == 100:
            return d
    return None

def name(r):
    t, i = r["type"], r["id"]
    if t == 1: return IMPORTS[i][1]
    if t in (2, 3): return EXPORTS[i]
    if t in (4, 5): return SLOTS[i]
    if t in (6, 7): return "getter%d" % i
    return TYPES[t]

def main():
    path = sys.argv[1]; what = sys.argv[2] if len(sys.argv) > 2 else "counts"
    R = list(records(path))
    if what == "counts":
        print(len(R), "records; threads", len({r["tid"] for r in R}))
        for t in sorted(TYPES):
            c = collections.Counter(name(r) for r in R if r["type"] == t)
            if c: print(TYPES[t], sum(c.values()), c.most_common(45))
    elif what == "threads":
        c = collections.Counter((r["tid"], TYPES[r["type"]], name(r)) for r in R if r["type"] in (2, 6))
        tids = collections.Counter(r["tid"] for r in R)
        print(tids)
        for k, v in sorted(c.items()): print(k, v)
    elif what == "msgs":
        c = collections.Counter(); 
        for r in R:
            if r["type"] == 2 and r["id"] == 1:
                m = msg(r); mid = struct.unpack_from("<I", m, 40)[0]; ty = struct.unpack_from("<H", m, 4)[0]
                c[("%08X" % mid, "kernel" if ty & 0x8000 else "user", "sync" if ty & 0x7FFF == 1 else "async", struct.unpack_from("<H", m, 0)[0])] += 1
        for k, v in sorted(c.items()): print(k, v)
    elif what == "grammar":
        # the order of window and sprite events per HWND/sprite key, as (id) sequences reduced to transitions
        tr = collections.Counter()
        last = {}
        for r in R:
            if r["type"] == 2 and r["id"] == 1:
                m = msg(r); mid = struct.unpack_from("<I", m, 40)[0]
                if not (0x40000002 <= mid <= 0x40000016 or mid in (0x40000034, 0x40000037, 0x40000029)): continue
                key = struct.unpack_from("<Q", m, 44)[0]
                tr[(last.get(key, "start"), "%X" % mid)] += 1
                last[key] = "%X" % mid
        for k, v in sorted(tr.items()): print(k, v)
    elif what == "compare":
        def ids(rs):
            return [struct.unpack_from("<I", msg(r), 40)[0] for r in rs if r["type"] == 2 and r["id"] == 1]
        A, B = ids(R), ids(records(sys.argv[3]))
        ca, cb = collections.Counter(A), collections.Counter(B)
        print(len(A), len(B), "messages")
        for k in sorted(set(ca) | set(cb)):
            print("%08X %6d %6d%s" % (k, ca[k], cb[k], "" if ca[k] == cb[k] else "   differs"))
    elif what == "order":
        # the facts behind the event grammar (docs/dwmredir.md section 5)
        sprites, known, parents = {}, set(), collections.Counter()
        stats = collections.Counter()
        for r in R:
            if r["type"] != 2 or r["id"] != 1: continue
            m = msg(r); mid = struct.unpack_from("<I", m, 40)[0]
            q = lambda off: struct.unpack_from("<Q", m, 40 + off)[0]
            if mid == 0x40000010:
                h, p = q(4), q(12)
                stats["create parent zero" if not p else ("create parent known" if p in known else "create parent NOT yet known")] += 1
                known.add(h)
            elif mid == 0x40000002:
                s, h = q(4), q(12)
                stats["sprite without hwnd" if not h else ("sprite hwnd known" if h in known else "sprite hwnd NOT known")] += 1
                sprites[s] = h
            elif mid == 0x40000003:
                s = q(4); h = sprites.pop(s, None)
                stats["destroy sprite, unknown sprite" if h is None else ("destroy hwndless sprite" if not h else ("destroy sprite before window" if h in known else "destroy sprite AFTER window"))] += 1
            elif mid == 0x40000013:
                h = q(4); stats["destroy window, sprite still live" if h in sprites.values() else "destroy window, no sprite"] += 1
                known.discard(h)
            elif mid == 0x40000011:
                a, b = q(4), q(12)
                stats["link child known" if a in known else "link child NOT known"] += 1
                stats["link parent known" if b in known else ("link parent zero" if not b else "link parent NOT known")] += 1
            elif mid in (0x40000004, 0x40000005, 0x40000006, 0x40000007):
                stats["%X sprite known" % mid if q(4) in sprites else "%X sprite NOT known" % mid] += 1
        for k, v in sorted(stats.items()): print(v, k)
    elif what == "find":
        # find <id> [max]: the record index of each message with that id, and its payload from +0x28 (id first)
        want = int(sys.argv[3], 16); n = int(sys.argv[4]) if len(sys.argv) > 4 else 20
        for i, r in enumerate(R):
            if r["type"] == 2 and r["id"] == 1:
                m = msg(r)
                if struct.unpack_from("<I", m, 40)[0] == want:
                    print(i, m[40:].hex())
                    n -= 1
                    if not n: break
    elif what == "dump":
        n = int(sys.argv[3]); s = int(sys.argv[4]) if len(sys.argv) > 4 else 0
        for r in R[s:s + n]:
            print(r["seq"], r["tid"], TYPES[r["type"]], name(r), [hex(a) for a in r["args"]], hex(r["ret"]), [(a, k, len(d)) for a, k, d in r["blobs"]])

main()
