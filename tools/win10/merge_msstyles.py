"""Makes a Windows 10 .msstyles whose DWMWindow class is Windows 7's (docs/win10-19041-plan.md §6, 2026-12-24).

usage: python -I tools/win10/merge_msstyles.py <win7.msstyles> <win10.msstyles> <output.msstyles>

The output is a copy of the Windows 10 theme for the ThemeBackend = 1 setting: applications keep the Windows 10 theme,
and OpenDWM, which then reads the session's theme, finds Windows 7's frames in it. <win7.msstyles> is the plain
Windows 7 theme (theme/aero.msstyles).

What changes in the copy:
- VARIANT: the DWMWindow records are replaced by Windows 7's, with the class index and the stream's id of the target.
- DWMWindow has no base class, so it inherits from "globals", which the two themes fill differently (2431, the opaque
  glass colour, for one). Windows 7's globals that the target lacks or has other values for become records of
  DWMWindow itself, part 0 state 0. The target's own globals stay as they are, for the other classes. One that only
  the target has is still inherited (some themes have a text colour, 3803; the parts OpenDWM reads it from set it).
- STREAM: Windows 7's DWMWindow image replaces the target's, or gets a new id if another class uses that one too.
- The signature trailer: uxtheme (CThemeSignature::ReadSignature, 10240 0x171B55DC4) refuses to apply a file without
  one before it looks at the signature. The changed file cannot have a valid signature, so this one is all zeros:
  applying the theme needs a system that accepts unsigned themes (SecureUxTheme, for example).
Every other resource is unchanged. The language folders next to the Windows 10 theme (en-US/<name>.mui) are copied
next to the output; a theme with an MUI resource, as Microsoft's have, does not load without them (0x80070490).

Runs on Windows only (BeginUpdateResourceW). Never pass a file under shared/dll/ as the output.
"""
import ctypes
import os
import shutil
import struct
import sys
from ctypes import wintypes

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # python -I leaves it out
from port_msstyles import copy_muis, read_resource, resource_languages, update_resources

RECORD = "<8i"  # _VSRECORD: see port_msstyles.py
TMT_DISKSTREAM = 213
SIGNATURE_TAG = 0x84692426
SIGNATURE_SIZE = 128


def resource_id(number):
    """MAKEINTRESOURCE. Not "#<number>": UpdateResourceW takes that as a name, unlike FindResourceW."""
    return ctypes.cast(number, wintypes.LPCWSTR)


def class_names(cmap):
    """CMAP: zero-terminated UTF-16 names, each padded to 8 bytes. Lower case, as class names ignore case."""
    names, pos = [], 0
    while pos < len(cmap):
        end = pos
        while cmap[end:end + 2] != b"\0\0":
            if end >= len(cmap):
                raise ValueError("CMAP ends inside a name")
            end += 2
        names.append(cmap[pos:end].decode("utf-16le").lower())
        pos = (end + 2 + 7) & ~7
    return names


def make_record(fields, data=b""):
    rec = struct.pack(RECORD, *fields) + data
    return rec + b"\0" * (-len(rec) % 8)


def records(variant):
    """(fields, data, the record's bytes) of each record. The data of one with a resource id is in that resource."""
    pos = 0
    while pos < len(variant):
        fields = struct.unpack_from(RECORD, variant, pos)
        size = 32 + (0 if fields[5] else fields[7])
        end = pos + ((size + 7) & ~7)
        if fields[7] < 0 or end > len(variant):
            raise ValueError("VARIANT ends inside a record")
        yield fields, variant[pos + 32:pos + size], variant[pos:end]
        pos = end


def language(path, rtype, name):
    """The language of a resource: Microsoft's themes use 1033, many others 0."""
    found = resource_languages(path, rtype, name)
    if len(found) != 1:
        raise ValueError("%s: DWMWindow's %s is there in %d languages, not in one" % (path, rtype, len(found)))
    return found[0]


class Theme:
    def __init__(self, path):
        self.path = path
        cmap = read_resource(path, "CMAP", "CMAP")
        variant = read_resource(path, "VARIANT", "NORMAL")
        if cmap is None or variant is None:
            raise ValueError("%s is not a theme with a NORMAL variant" % path)
        names = class_names(cmap)
        if "dwmwindow" not in names or "globals" not in names:
            raise ValueError("%s has no DWMWindow or no globals class" % path)
        self.dwm = names.index("dwmwindow")
        self.records = list(records(variant))
        streams = [f for f, _, _ in self.records if f[2] == self.dwm and f[5]]
        if len(streams) != 1 or streams[0][1] != TMT_DISKSTREAM:
            raise ValueError("%s: DWMWindow does not have exactly one resource, a stream" % path)
        self.stream = streams[0][5]
        # Part 0, state 0: what a class without a base inherits.
        self.globals = {f[0]: (f, data) for f, data, _ in self.records
                        if f[2] == names.index("globals") and f[3] == f[4] == 0}


def merged_variant(win7, win10, stream):
    own = {f[0] for f, _, _ in win7.records if f[2] == win7.dwm and f[3] == f[4] == 0}
    new, inherited = b"", []
    for symbol, (fields, data) in win7.globals.items():
        other = win10.globals.get(symbol)
        if symbol in own or (other and other[0][1] == fields[1] and other[1] == data):
            continue
        if fields[5]:
            raise ValueError("%s: globals property %d is a resource" % (win7.path, symbol))
        new += make_record(fields[:2] + (win10.dwm,) + fields[3:], data)
        inherited.append(symbol)
    for fields, data, _ in win7.records:
        if fields[2] == win7.dwm:
            new += make_record(fields[:2] + (win10.dwm,) + fields[3:5] + (stream if fields[5] else 0,) + fields[6:],
                               data)
    # In place of the old ones: BCMAP follows the order in which the classes first appear.
    first = next(i for i, r in enumerate(win10.records) if r[0][2] == win10.dwm)
    before = b"".join(raw for _, _, raw in win10.records[:first])
    after = b"".join(raw for f, _, raw in win10.records[first:] if f[2] != win10.dwm)
    return before + new + after, inherited


def add_signature_trailer(path):
    """SIGNATURE_BLOB_TAIL at the end of the file: tag, signature size, file size. The signature is before it."""
    size = os.path.getsize(path) + SIGNATURE_SIZE + 16
    with open(path, "ab") as f:
        f.write(b"\0" * SIGNATURE_SIZE + struct.pack("<IIQ", SIGNATURE_TAG, SIGNATURE_SIZE, size))


def main(argv):
    if len(argv) != 4:
        print(__doc__)
        return 2
    src7, src10, dst = (os.path.abspath(a) for a in argv[1:])
    if os.path.normcase(dst) in (os.path.normcase(src7), os.path.normcase(src10)):
        print("merge_msstyles: the output must differ from the sources")
        return 2
    try:
        win7, win10 = Theme(src7), Theme(src10)
        if read_resource(src10, "AMAP", "AMAP") is None:
            raise ValueError("%s has no AMAP: not a Windows 10 theme" % src10)
        stream = win10.stream
        stream_lang = language(src10, "STREAM", resource_id(stream))
        if any(f[5] == stream and f[1] == TMT_DISKSTREAM and f[2] != win10.dwm for f, _, _ in win10.records):
            while read_resource(src10, "STREAM", resource_id(stream)) is not None:
                stream += 1
        variant, inherited = merged_variant(win7, win10, stream)
        updates = [("VARIANT", "NORMAL", language(src10, "VARIANT", "NORMAL"), variant),
                   ("STREAM", resource_id(stream), stream_lang,
                    read_resource(src7, "STREAM", resource_id(win7.stream)))]
    except (OSError, ValueError) as e:
        print("merge_msstyles: %s" % e)
        return 1
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    tmp = dst + ".tmp"
    shutil.copyfile(src10, tmp)
    update_resources(tmp, updates)
    add_signature_trailer(tmp)
    os.replace(tmp, dst)
    if not copy_muis(src10, dst) and read_resource(src10, "MUI", resource_id(1)) is not None:
        print("merge_msstyles: warning: no language folder with %s.mui next to the Windows 10 theme; "
              "the output does not load without one" % os.path.basename(src10))
    print("merge_msstyles: %s with the DWMWindow of %s -> %s (stream %d, from globals: %s)"
          % (src10, src7, dst, stream, ", ".join(map(str, inherited)) or "nothing"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
