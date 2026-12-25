"""Makes a Windows 7 .msstyles loadable by Windows 10's uxtheme loader (docs/win10-plan.md, Phase 1).

usage: python -I tools/win10/port_msstyles.py <source.msstyles> <output.msstyles>

10240's LoaderLoadTheme (uxtheme ordinal 92) unpacks a theme with VSLoad, which requires an AMAP (animation map)
resource: CVSUnpack::LoadAnimationDataMap (10240 uxtheme 0x171B4DD1C) fails with ERROR_RESOURCE_TYPE_NOT_FOUND when
it is missing, and Windows 7 themes have none. It also needs at least one record, because it processes the first
record before looking at the size.

The output is a copy of the source with one AMAP record added: an INT property (symbol 2425, value 0) of the
"documentation" class, part 0, state 0. Windows 7's VARIANT has no records for "documentation" (class 0 of CMAP),
so this shadows nothing, and nothing in the DWM reads documentation properties.

That record creates one more live class than the VARIANT does, so BCMAP (the base class of each live class, in
order) also gets one more entry, -1 (no base class). Without it CThemeLoader::CopyLocalThemeToLive reads past the
end of the base-class array. Windows 10's own aero.msstyles is sized the same way: BCMAP has 259 entries for 257
VARIANT classes plus 2 AMAP-only classes, and the AMAP ones are -1. Every other resource is unchanged.
The language folders next to the source (e.g. en-US/aero.msstyles.mui) are copied next to the output, since the
MUI resource still points at them. A source that already has an AMAP is copied unchanged.

Runs on Windows only (BeginUpdateResourceW). Never pass a file under shared/dll/ as the output.
"""
import ctypes
import os
import shutil
import struct
import sys
from ctypes import wintypes

RT_AMAP = "AMAP"
RT_BCMAP = "BCMAP"

# _VSRECORD: lSymbolVal, lType, iClass, iPart, iState, uResID, lReserved, cbData, then cbData bytes, the whole
# record padded to 8 bytes (GetNextVSRecord, 10240 uxtheme 0x171B4D5C8).
TMT_TYPE_INT = 202
DOC_CLASS = 0
SYMBOL = 2425


def amap_record():
    data = struct.pack("<i", 0)
    rec = struct.pack("<8i", SYMBOL, TMT_TYPE_INT, DOC_CLASS, 0, 0, 0, 0, len(data)) + data
    return rec + b"\0" * (-len(rec) % 8)


def read_resource(path, rtype, name, lang=0):
    """The resource's bytes, or None when the file has none. lang=0 picks the default language."""
    k32 = ctypes.WinDLL("kernel32", use_last_error=True)
    k32.LoadLibraryExW.restype = wintypes.HMODULE
    k32.LoadLibraryExW.argtypes = [wintypes.LPCWSTR, wintypes.HANDLE, wintypes.DWORD]
    k32.FindResourceExW.restype = wintypes.HANDLE
    k32.FindResourceExW.argtypes = [wintypes.HMODULE, wintypes.LPCWSTR, wintypes.LPCWSTR, wintypes.WORD]
    k32.SizeofResource.restype = wintypes.DWORD
    k32.SizeofResource.argtypes = [wintypes.HMODULE, wintypes.HANDLE]
    k32.LoadResource.restype = wintypes.HANDLE
    k32.LoadResource.argtypes = [wintypes.HMODULE, wintypes.HANDLE]
    k32.LockResource.restype = ctypes.c_void_p
    k32.LockResource.argtypes = [wintypes.HANDLE]
    k32.FreeLibrary.argtypes = [wintypes.HMODULE]
    LOAD_LIBRARY_AS_DATAFILE = 0x2
    h = k32.LoadLibraryExW(path, None, LOAD_LIBRARY_AS_DATAFILE)
    if not h:
        raise OSError(ctypes.get_last_error(), "LoadLibraryExW failed", path)
    try:
        res = k32.FindResourceExW(h, rtype, name, lang)
        if not res:
            return None
        size = k32.SizeofResource(h, res)
        pv = k32.LockResource(k32.LoadResource(h, res))
        if not pv:
            raise OSError(ctypes.get_last_error(), "LoadResource failed", path)
        return ctypes.string_at(pv, size)
    finally:
        k32.FreeLibrary(h)


def resource_languages(path, rtype, name):
    """The languages a resource is stored under (Microsoft's themes use 1033, many others 0)."""
    k32 = ctypes.WinDLL("kernel32", use_last_error=True)
    callback = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HMODULE, ctypes.c_void_p, ctypes.c_void_p, wintypes.WORD,
                                  ctypes.c_void_p)
    k32.LoadLibraryExW.restype = wintypes.HMODULE
    k32.LoadLibraryExW.argtypes = [wintypes.LPCWSTR, wintypes.HANDLE, wintypes.DWORD]
    k32.EnumResourceLanguagesW.restype = wintypes.BOOL
    k32.EnumResourceLanguagesW.argtypes = [wintypes.HMODULE, wintypes.LPCWSTR, wintypes.LPCWSTR, callback,
                                           ctypes.c_void_p]
    k32.FreeLibrary.argtypes = [wintypes.HMODULE]
    found = []

    def add(module, rtype, name, lang, param):
        found.append(lang)
        return True

    h = k32.LoadLibraryExW(path, None, 0x2)  # LOAD_LIBRARY_AS_DATAFILE
    if not h:
        raise OSError(ctypes.get_last_error(), "LoadLibraryExW failed", path)
    try:
        k32.EnumResourceLanguagesW(h, rtype, name, callback(add), None)
    finally:
        k32.FreeLibrary(h)
    return found


def bcmap_with_entry(bcmap, base):
    """BCMAP is a count, then one base-class index per live class."""
    (count,) = struct.unpack_from("<i", bcmap)
    if len(bcmap) < 4 + 4 * count:
        raise ValueError("BCMAP is shorter than its count")
    return struct.pack("<i", count + 1) + bcmap[4:4 + 4 * count] + struct.pack("<i", base)


def update_resources(path, updates):
    k32 = ctypes.WinDLL("kernel32", use_last_error=True)
    k32.BeginUpdateResourceW.restype = wintypes.HANDLE
    k32.BeginUpdateResourceW.argtypes = [wintypes.LPCWSTR, wintypes.BOOL]
    k32.UpdateResourceW.argtypes = [wintypes.HANDLE, wintypes.LPCWSTR, wintypes.LPCWSTR, wintypes.WORD,
                                    ctypes.c_void_p, wintypes.DWORD]
    k32.EndUpdateResourceW.argtypes = [wintypes.HANDLE, wintypes.BOOL]
    h = k32.BeginUpdateResourceW(path, False)
    if not h:
        raise OSError(ctypes.get_last_error(), "BeginUpdateResourceW failed", path)
    for rtype, name, lang, data in updates:
        buf = ctypes.create_string_buffer(data, len(data))
        if not k32.UpdateResourceW(h, rtype, name, lang, buf, len(data)):
            err = ctypes.get_last_error()
            k32.EndUpdateResourceW(h, True)
            raise OSError(err, "UpdateResourceW failed", path)
    if not k32.EndUpdateResourceW(h, False):
        raise OSError(ctypes.get_last_error(), "EndUpdateResourceW failed", path)


def copy_muis(src, dst):
    """Copies the language folders (<lang>/<name>.mui) the MUI resource refers to; returns how many there were."""
    name = os.path.basename(src)
    src_dir, dst_dir = os.path.dirname(src), os.path.dirname(dst)
    count = 0
    for entry in os.listdir(src_dir):
        mui = os.path.join(src_dir, entry, name + ".mui")
        if os.path.isfile(mui):
            os.makedirs(os.path.join(dst_dir, entry), exist_ok=True)
            shutil.copyfile(mui, os.path.join(dst_dir, entry, os.path.basename(dst) + ".mui"))
            count += 1
    return count


def main(argv):
    if len(argv) != 3:
        print(__doc__)
        return 2
    src, dst = os.path.abspath(argv[1]), os.path.abspath(argv[2])
    if os.path.normcase(src) == os.path.normcase(dst):
        print("port_msstyles: the output must differ from the source")
        return 2
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    tmp = dst + ".tmp"
    shutil.copyfile(src, tmp)
    if read_resource(tmp, RT_AMAP, RT_AMAP) is not None:
        print("port_msstyles: %s already has an AMAP, copied unchanged" % src)
    else:
        langs = resource_languages(tmp, RT_BCMAP, RT_BCMAP)
        if not langs:
            print("port_msstyles: %s has no BCMAP" % src)
            os.remove(tmp)
            return 1
        # Keep BCMAP's own language (Microsoft's themes use 1033, many third-party ones 0, localized ones their LCID).
        updates = []
        for lang in langs:
            bcmap = read_resource(tmp, RT_BCMAP, RT_BCMAP, lang)
            updates.append((RT_AMAP, RT_AMAP, lang, amap_record()))
            updates.append((RT_BCMAP, RT_BCMAP, lang, bcmap_with_entry(bcmap, -1)))
        update_resources(tmp, updates)
    os.replace(tmp, dst)
    copy_muis(src, dst)
    print("port_msstyles: %s -> %s" % (src, dst))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
