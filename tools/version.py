"""OpenDWM's version block: one version for all six modules, configured in shared/version.ini.

usage: python -I tools/version.py bump <version.ini>
       python -I tools/version.py header <version.ini> <OpenDwmVersion.h>
       python -I tools/version.py check <version.ini> <built> <original> [<built> <original> ...]

bump    The superbuild, once per build, before any module builds: Build goes up by one and Stamp becomes the local
        time (yyyymmdd-hhmm). Only those two lines of the file change. Without the file it changes nothing.
header  Each module, at every build: the macros its .rc's VERSIONINFO statement uses. The header is rewritten only
        when its text changes, so an unchanged version rebuilds nothing.
check   The superbuild's version_block test: each built binary carries version.ini's values, and the original's
        FileDescription, InternalName and OriginalFilename.

version.ini holds `Key = value` lines (UTF-8; `;` or `#` starts a comment line). The shared values of the version block:
  FILEVERSION, PRODUCTVERSION   <yyyy>,<Build>,0,0       yyyy: the stamp's year
  FileVersion                   <yyyy>.<Build>.0.0 (<Prefix>_<Stage>.<Stamp>)
  ProductVersion                <yyyy>.<Build>.0.0
  CompanyName, LegalCopyright, ProductName              as given
Without version.ini every shared value is empty (the strings "", the numbers 0,0,0,0), and so are the four version
values while Build or Stamp is empty (before the first bump). A missing key reads as empty. An empty FileVersion
string makes .NET's FileVersionInfo (PowerShell's VersionInfo) show every string as empty; the Win32 API still reads
the rest.
"""
import ctypes, os, re, struct, sys, time
from ctypes import wintypes

STRINGS = ("CompanyName", "FileVersion", "LegalCopyright", "ProductName", "ProductVersion")
PER_FILE = ("FileDescription", "InternalName", "OriginalFilename")


def parse(text, config):
    values = {}
    for line in text.splitlines():
        line = line.strip()
        if not line or line[0] in ";#":
            continue
        key, sep, value = line.partition("=")
        if not sep:
            raise SystemExit("%s: not `Key = value`: %r" % (config, line))
        values[key.strip()] = value.strip()
    return values


def read(config):
    """version.ini's values, {} when there is no file."""
    if not os.path.isfile(config):
        return {}
    with open(config, encoding="utf-8-sig") as f:
        return parse(f.read(), config)


def shared(values):
    """(the four version numbers, {name: text} of STRINGS) for these version.ini values."""
    build, stamp = values.get("Build", ""), values.get("Stamp", "")
    numbers, version, file_version = (0, 0, 0, 0), "", ""
    if build and stamp:
        if not build.isdigit() or int(build) > 0xFFFF:
            raise SystemExit("Build must be a number from 0 to 65535, not %r" % build)
        if not re.fullmatch(r"\d{8}-\d{4}", stamp):
            raise SystemExit("Stamp must be yyyymmdd-hhmm, not %r" % stamp)
        numbers = (int(stamp[:4]), int(build), 0, 0)
        version = "%d.%d.%d.%d" % numbers
        file_version = "%s (%s_%s.%s)" % (version, values.get("Prefix", ""), values.get("Stage", ""), stamp)
    strings = {name: values.get(name, "") for name in ("CompanyName", "LegalCopyright", "ProductName")}
    strings["FileVersion"] = file_version
    strings["ProductVersion"] = version
    return numbers, strings


def bump(config):
    if not os.path.isfile(config):
        print("tools/version.py: no %s, so the version block stays empty" % config)
        return
    build = read(config).get("Build", "") or "0"
    if not build.isdigit():
        raise SystemExit("%s: Build must be a number, not %r" % (config, build))
    with open(config, "rb") as f:
        data = f.read()
    bom = b"\xef\xbb\xbf" if data.startswith(b"\xef\xbb\xbf") else b""
    text = data[len(bom):].decode("utf-8")
    newline = "\r\n" if "\r\n" in text else "\n"
    for key, value in (("Build", str(int(build) + 1)), ("Stamp", time.strftime("%Y%m%d-%H%M"))):
        text, n = re.subn(r"(?m)^([ \t]*%s[ \t]*=)[^\r\n]*" % key, lambda m: "%s %s" % (m.group(1), value), text)
        if not n:
            text += ("" if not text or text.endswith("\n") else newline) + "%s = %s%s" % (key, value, newline)
    _numbers, strings = shared(parse(text, config))   # nothing is written that header could not use
    with open(config + ".tmp", "wb") as f:
        f.write(bom + text.encode("utf-8"))
    os.replace(config + ".tmp", config)
    print("OpenDWM %s" % strings["FileVersion"])


def wide(text):
    """An rc.exe wide string: printable ASCII as is, any other UTF-16 unit as \\xHHHH (rc reads at most 4 digits)."""
    data = text.encode("utf-16-le")
    units = struct.unpack("<%dH" % (len(data) // 2), data)
    return 'L"%s"' % "".join(chr(u) if 0x20 <= u < 0x7F and chr(u) not in '"\\' else "\\x%04X" % u for u in units)


def header(config, out):
    numbers, strings = shared(read(config))
    lines = ["// Generated by tools/version.py from %s%s. Do not edit." %
             (config, "" if os.path.isfile(config) else " (not found: every shared value is empty)"),
             "#define OPENDWM_VERSION %d,%d,%d,%d" % numbers]
    lines += ["#define OPENDWM_%s_STR %s" % (name.upper(), wide(strings[name])) for name in STRINGS]
    text = "\n".join(lines) + "\n"
    if os.path.isfile(out):
        with open(out, encoding="ascii") as f:
            if f.read() == text:
                return
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, "w", encoding="ascii") as f:
        f.write(text)


def version_info(path):
    """(FILEVERSION, PRODUCTVERSION, {name: text}) of a file's version resource, or None without one."""
    api = ctypes.WinDLL("version")
    api.GetFileVersionInfoSizeW.argtypes = [wintypes.LPCWSTR, ctypes.c_void_p]
    api.GetFileVersionInfoW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p]
    api.VerQueryValueW.argtypes = [ctypes.c_void_p, wintypes.LPCWSTR, ctypes.POINTER(ctypes.c_void_p),
                                   ctypes.POINTER(wintypes.UINT)]
    size = api.GetFileVersionInfoSizeW(path, None)
    if not size:
        return None
    buf = ctypes.create_string_buffer(size)
    if not api.GetFileVersionInfoW(path, 0, size, buf):
        return None
    p, n = ctypes.c_void_p(), wintypes.UINT()
    if not api.VerQueryValueW(buf, "\\", ctypes.byref(p), ctypes.byref(n)):
        return None
    ffi = struct.unpack_from("<13I", ctypes.string_at(p.value, n.value))
    split = lambda ms, ls: (ms >> 16, ms & 0xFFFF, ls >> 16, ls & 0xFFFF)
    strings = {}
    for name in STRINGS + PER_FILE:
        ok = api.VerQueryValueW(buf, "\\StringFileInfo\\040904B0\\" + name, ctypes.byref(p), ctypes.byref(n))
        strings[name] = ctypes.wstring_at(p.value, n.value).rstrip("\0") if ok and n.value else ""
    return split(ffi[2], ffi[3]), split(ffi[4], ffi[5]), strings


def check(config, pairs):
    numbers, strings = shared(read(config))
    bad = 0
    for built, original in pairs:
        name = os.path.basename(built)
        ours, theirs = version_info(built), version_info(original)
        if ours is None or theirs is None:
            print("%s: no version resource in %s" % (name, built if ours is None else original))
            bad += 1
            continue
        expected = dict(strings, **{k: theirs[2][k] for k in PER_FILE})
        problems = ["%s %s, not %s" % (label, got, numbers) for label, got in
                    (("FILEVERSION", ours[0]), ("PRODUCTVERSION", ours[1])) if got != numbers]
        problems += ["%s %r, not %r" % (k, ours[2][k], v) for k, v in expected.items() if ours[2][k] != v]
        for problem in problems:
            print("%s: %s" % (name, problem))
        bad += bool(problems)
    print("%d binaries checked against %s, %d differ" % (len(pairs), config, bad))
    return 1 if bad else 0


def main():
    args = sys.argv[1:]
    if len(args) == 2 and args[0] == "bump":
        bump(args[1])
    elif len(args) == 3 and args[0] == "header":
        header(args[1], args[2])
    elif len(args) >= 4 and len(args) % 2 == 0 and args[0] == "check":
        sys.exit(check(args[1], list(zip(args[2::2], args[3::2]))))
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main()
