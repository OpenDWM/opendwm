"""Resolves API-set names against an apisetschema.dll (schema version 6: Windows 10).

usage: python -I tools/win10/apiset.py <apisetschema.dll> [name-substring ...]
Prints "<api set> -> <host dll>[, <alias import>:<host> ...]" for every set whose name contains one of the
substrings (all sets when none is given). Version 2 (Windows 7/8) schemas are not handled.
"""
import struct
import sys


def section(data, name):
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    opt = struct.unpack_from("<H", data, pe + 20)[0]
    off = pe + 24 + opt
    for i in range(nsec):
        s = off + 40 * i
        if data[s:s + 8].rstrip(b"\0") == name:
            size, _, raw_size, raw = struct.unpack_from("<IIII", data, s + 8)
            return data[raw:raw + min(size, raw_size) if size else raw_size]
    raise SystemExit("no %r section" % name)


def wstr(buf, off, length):
    return buf[off:off + length].decode("utf-16-le")


def main():
    data = open(sys.argv[1], "rb").read()
    filters = [f.lower() for f in sys.argv[2:]]
    m = section(data, b".apiset")
    version, size, flags, count, entry_off, hash_off, mult = struct.unpack_from("<IIIIIII", m, 0)
    if version != 6:
        raise SystemExit("schema version %d not handled" % version)
    for i in range(count):
        e = entry_off + 24 * i
        eflags, name_off, name_len, hashed_len, value_off, value_count = struct.unpack_from("<IIIIII", m, e)
        name = wstr(m, name_off, name_len)
        if filters and not any(f in name.lower() for f in filters):
            continue
        hosts = []
        for j in range(value_count):
            v = value_off + 20 * j
            vflags, iname_off, iname_len, vname_off, vname_len = struct.unpack_from("<IIIII", m, v)
            host = wstr(m, vname_off, vname_len) if vname_len else "(none)"
            hosts.append(("%s:%s" % (wstr(m, iname_off, iname_len), host)) if iname_len else host)
        print("%s -> %s" % (name, ", ".join(hosts) or "(no host)"))


if __name__ == "__main__":
    main()
