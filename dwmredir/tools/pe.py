"""Minimal read-only PE32+ reader shared by the tools (no third-party modules).

As a script it prints a module's imports (normal and delay-load, marking imports by ordinal), exports and resources:
  python -I tools/pe.py [-m module | path] [imports|exports|resources]
  module one of dwmredir (default), dwm, udwm, dwmcore, dwmapi, uxsms, win32k, user32 (folders under ../shared/dll)
"""
import os, struct, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHARED = os.environ.get("UDWM_SHARED_DLL", os.path.join(os.path.dirname(ROOT), "shared", "dll"))
BINARIES = {"udwm": "uDWM.dll", "dwm": "dwm.exe", "dwmcore": "dwmcore.dll", "dwmredir": "dwmredir.dll",
            "dwmapi": "dwmapi.dll", "uxsms": "uxsms.dll", "win32k": "win32k.sys", "user32": "user32.dll",
            "mui": "dwm.exe.mui"}

DIR_EXPORT, DIR_IMPORT, DIR_RESOURCE, DIR_BASERELOC, DIR_DELAYIMPORT = 0, 1, 2, 5, 13


def module_path(module):
    return os.path.join(SHARED, module, BINARIES[module])


class PE:
    def __init__(self, path):
        self.path = path
        self.data = open(path, "rb").read()
        d = self.data
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        if d[pe:pe + 4] != b"PE\0\0":
            raise ValueError("%s: not a PE file" % path)
        self.machine, nsec = struct.unpack_from("<HH", d, pe + 4)
        optsz = struct.unpack_from("<H", d, pe + 20)[0]
        opt = pe + 24
        if struct.unpack_from("<H", d, opt)[0] != 0x20B:
            raise ValueError("%s: not PE32+" % path)
        self.entry = struct.unpack_from("<I", d, opt + 16)[0]
        self.base = struct.unpack_from("<Q", d, opt + 24)[0]
        self.size_of_image = struct.unpack_from("<I", d, opt + 56)[0]
        self.size_of_headers = struct.unpack_from("<I", d, opt + 60)[0]
        ndirs = struct.unpack_from("<I", d, opt + 108)[0]
        self.dirs = [struct.unpack_from("<II", d, opt + 112 + 8 * i) for i in range(ndirs)]
        self.sections = []
        for i in range(nsec):
            o = opt + optsz + i * 40
            name = d[o:o + 8].rstrip(b"\0").decode()
            vsize, va, rsize, raw = struct.unpack_from("<IIII", d, o + 8)
            chars = struct.unpack_from("<I", d, o + 36)[0]
            self.sections.append((name, va, vsize, raw, rsize, chars))

    def offset(self, rva):
        for _name, va, vsize, raw, rsize, _c in self.sections:
            if va <= rva < va + max(vsize, rsize):
                if rva - va >= rsize:
                    raise ValueError("RVA %X is zero-initialized" % rva)
                return raw + rva - va
        if rva < self.size_of_headers:
            return rva
        raise ValueError("RVA %X is not inside the image" % rva)

    def read(self, rva, n):
        o = self.offset(rva)
        return self.data[o:o + n]

    def u16(self, rva):
        return struct.unpack_from("<H", self.data, self.offset(rva))[0]

    def u32(self, rva):
        return struct.unpack_from("<I", self.data, self.offset(rva))[0]

    def u64(self, rva):
        return struct.unpack_from("<Q", self.data, self.offset(rva))[0]

    def cstr(self, rva):
        o = self.offset(rva)
        return self.data[o:self.data.index(b"\0", o)].decode("ascii")

    def _thunks(self, dll, int_rva, iat_rva, delay):
        out = []
        k = 0
        while True:
            t = self.u64(int_rva + 8 * k)
            if t == 0:
                return out
            iat = self.base + iat_rva + 8 * k
            if t & (1 << 63):
                out.append((dll, None, t & 0xFFFF, iat, delay))
            else:
                out.append((dll, self.cstr((t & 0x7FFFFFFF) + 2), self.u16(t & 0x7FFFFFFF), iat, delay))
            k += 1

    def imports(self):
        """[(dll, name or None, ordinal or hint, IAT address, is_delay_load)]"""
        out = []
        rva, size = self.dirs[DIR_IMPORT]
        while size and True:
            ilt, _ts, _fc, name, iat = struct.unpack_from("<IIIII", self.read(rva, 20))
            if name == 0:
                break
            out += self._thunks(self.cstr(name), ilt or iat, iat, False)
            rva += 20
        rva, size = self.dirs[DIR_DELAYIMPORT] if len(self.dirs) > DIR_DELAYIMPORT else (0, 0)
        while size:
            attrs, name, _hmod, iat, int_, _b, _u, _ts = struct.unpack_from("<8I", self.read(rva, 32))
            if name == 0:
                break
            out += self._thunks(self.cstr(name), int_, iat, True)
            rva += 32
        return out

    def exports(self):
        """[(ordinal, name or None, rva)]"""
        rva, size = self.dirs[DIR_EXPORT]
        if not size:
            return []
        _c, _ts, _v, _name, obase, nfun, nnames, afun, anames, aords = struct.unpack_from("<IIIIIIIIII", self.read(rva, 40))
        names = {}
        for i in range(nnames):
            names[self.u16(aords + 2 * i)] = self.cstr(self.u32(anames + 4 * i))
        return [(obase + i, names.get(i), self.u32(afun + 4 * i)) for i in range(nfun) if self.u32(afun + 4 * i)]

    def resources(self):
        """[(type, id, lang, codepage, bytes)]; type/id are ints or strings."""
        root, size = self.dirs[DIR_RESOURCE]
        if not size:
            return []

        def entries(rva):
            n_named, n_id = struct.unpack_from("<HH", self.read(rva + 12, 4))
            for i in range(n_named + n_id):
                name, off = struct.unpack_from("<II", self.read(rva + 16 + 8 * i, 8))
                if name & 0x80000000:
                    o = root + (name & 0x7FFFFFFF)
                    n = self.u16(o)
                    name = self.read(o + 2, 2 * n).decode("utf-16-le")
                yield name, off

        out = []
        for rtype, off1 in entries(root):
            for rid, off2 in entries(root + (off1 & 0x7FFFFFFF)):
                for lang, off3 in entries(root + (off2 & 0x7FFFFFFF)):
                    drva, dsize, cp, _r = struct.unpack_from("<IIII", self.read(root + off3, 16))
                    out.append((rtype, rid, lang, cp, self.read(drva, dsize)))
        return out


def main():
    args = sys.argv[1:]
    path = module_path("dwmredir")
    if args and args[0] == "-m":
        path = module_path(args[1])
        args = args[2:]
    elif args and os.path.exists(args[0]):
        path = args[0]
        args = args[1:]
    what = args[0] if args else "imports"
    pe = PE(path)
    if what == "imports":
        for dll, name, hint, iat, delay in pe.imports():
            kind = "delay " if delay else ""
            print("%s%s!%s @%X" % (kind, dll, name if name else "#%d (by ordinal)" % hint, iat))
    elif what == "exports":
        for ordinal, name, rva in pe.exports():
            print("%d %s %X" % (ordinal, name or "(no name)", pe.base + rva))
    elif what == "resources":
        for rtype, rid, lang, cp, b in pe.resources():
            print("type %s id %s lang %s cp %s: %d bytes" % (rtype, rid, lang, cp, len(b)))
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main()
