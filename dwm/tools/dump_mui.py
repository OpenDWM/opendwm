"""Prints a resource satellite's or PE's strings, dialogs and event messages, and its MUI configuration (read-only).

usage: python -I tools/dump_mui.py [path]     (default: ../shared/dll/mui/dwm.exe.mui)
"""
import os, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pe as pelib

RT_STRING, RT_MESSAGETABLE, RT_DIALOG = 6, 11, 5


def strings(block_id, data):
    o = 0
    for i in range(16):
        n = struct.unpack_from("<H", data, o)[0]
        o += 2
        if n:
            yield (block_id - 1) * 16 + i, data[o:o + n * 2].decode("utf-16-le")
        o += n * 2


def messages(data):
    for i in range(struct.unpack_from("<I", data)[0]):
        lo, hi, off = struct.unpack_from("<III", data, 4 + i * 12)
        for mid in range(lo, hi + 1):
            length, flags = struct.unpack_from("<HH", data, off)
            raw = data[off + 4:off + length]
            yield mid, (raw.decode("utf-16-le") if flags else raw.decode("mbcs")).rstrip("\0\r\n ")
            off += length


def mui_config(data):
    """RT_MUI ('MUI', 1): the checksums the loader matches between an image and its satellites."""
    sig, size, ver, _r, file_type, system_attr, fallback = struct.unpack_from("<IIIIIII", data)
    print("MUI config: signature %08X size %d version %08X type %X attrs %X fallback %X" %
          (sig, size, ver, file_type, system_attr, fallback))
    print("  service checksum %s" % data[28:44].hex())
    print("  checksum         %s" % data[44:60].hex())


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else pelib.module_path("mui")
    image = pelib.PE(path)
    for rtype, rid, _lang, _cp, data in image.resources():
        if rtype == RT_STRING:
            for sid, text in strings(rid, data):
                print("S %5d  %s" % (sid, text.replace("\r", "\\r").replace("\n", "\\n")))
        elif rtype == RT_MESSAGETABLE:
            for mid, text in messages(data):
                print("M %08X  %s" % (mid, text.replace("\r", "\\r").replace("\n", "\\n")))
        elif rtype == RT_DIALOG:
            print("D %5d  %d bytes" % (rid, len(data)))
        elif rtype == "MUI":
            mui_config(data)


if __name__ == "__main__":
    main()
