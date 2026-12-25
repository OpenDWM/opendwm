"""Import audit of the stack's binaries against every Windows build in shared/dll (docs/win10-plan.md, Phase 2).

usage: python -I tools/win10/audit_imports.py <binary> [--defs DIR] [--bindings FILE ...] [--original PATH] [-v]
       python -I tools/win10/audit_imports.py --markdown <out.md> --bin <dir>

Resolves, using only the system binaries in shared/dll/ (Windows 7, build 7601) and shared/dll/win<n>_<build>/ (each
later build: today win10_10240 and win10_19041, the LTSC 2021 VM's 19044 for builds 19041-19045):
  * every static import (normal and delay-loaded) of <binary>, on every build: a static import must mean the same on
    all of them;
  * every line of the platform layer's binding tables (--bindings, src/platform/Bindings.inl), on each build of its
    range [minBuild, maxBuild] that has binaries. A binding's further lines (PLATFORM_BIND_*_ALSO) are lines too.

A by-name import must be exported by name, following forwarders (API sets resolved through that build's
apisetschema.dll). A by-ordinal import must have a known meaning: its name in the module's src/import/*.def (--defs)
or in the binding table. On each build the ordinal must exist and its PDB name (from <module>/export/functions.json,
made by tools/win10/export_all.ps1 or the projects' ida_export.py) must be that meaning; the Nt* and Zw* names of one
system-call stub count as one. On Windows 7 an ordinal that the original module imports (--original) is accepted
whatever the export's PDB name, or without one: the original's PDB names the IAT slot, which is where the .def names
come from (Windows 7's gdi32 #1011 DwmGetNotificationTokens is the stub ZwGdiSfmGetNotificationTokens itself).

Fails on: a missing DLL or export, a forwarder to SHUNIMPL or to a missing target, an ordinal whose meaning is
unknown or differs from the PDB name, an ordinal that cannot be checked, an ordinal binding without an upper build
(its meaning on later builds was never audited), a binding line whose range has no build with binaries, an _ALSO
line before its binding's first line, a second first line, and two lines of one binding whose ranges overlap. Imports
from the stack's own DLLs (dwmcore, dwmredir, uDWM) are skipped: they are our binaries, whose .def files the linker
checks.
Exit code 0 when everything resolves, 1 otherwise.

--markdown writes docs/imports.md: every module's static imports and runtime bindings, by the builds they are for,
from the binaries in <dir> (the staged build/bin/Release) and each module's .defs, Bindings.inl and original. It
audits them on the way and writes nothing if anything fails.
"""
import json
import os
import re
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SHARED = os.path.join(ROOT, "shared", "dll")
WIN7_BUILD = 7601           # shared/dll/<module>/: Windows 7 SP1's system binaries (shared/dll/VERSIONS_win7.txt)
WIN7_BUILDS = (7600, 7601)
LATER_DIR = re.compile(r"^win(\d+)_(\d+)$")      # shared/dll/win10_10240/: a later build's system binaries
LATEST = 0xFFFFFFFF         # PLATFORM_LATEST: no upper bound
STACK = {"dwmcore.dll", "dwmredir.dll", "udwm.dll"}
# Ordinals that the SDK's own import libraries bind (oleaut32.lib, comctl32.lib), so no .def names them.
SDK_ORDINALS = {("oleaut32.dll", 2): "SysAllocString", ("oleaut32.dll", 6): "SysFreeString",
                ("oleaut32.dll", 8): "VariantInit", ("oleaut32.dll", 9): "VariantClear",
                ("comctl32.dll", 345): "TaskDialogIndirect", ("comctl32.dll", 380): "LoadIconMetric",
                ("comctl32.dll", 381): "LoadIconWithScaleDown"}
FOLDER_OF = {"comctl32.dll": "comctl32_v6"}
# The six modules, for --markdown: binary, project folder, original (under shared/dll).
MODULES = [("dwm.exe", "dwm", "dwm/dwm.exe"), ("uDWM.dll", "udwm", "udwm/uDWM.dll"),
           ("dwmredir.dll", "dwmredir", "dwmredir/dwmredir.dll"), ("dwmcore.dll", "dwmcore", "dwmcore/dwmcore.dll"),
           ("dwmapi.dll", "dwmapi", "dwmapi/dwmapi.dll"),
           ("rdsdwmdr.dll", "rdsdwmdr", "win10_10240/rdsdwmdr/rdsdwmdr.dll")]

sys.path.insert(0, os.path.join(ROOT, "dwm", "tools"))
import pe as pelib  # noqa: E402


# ---- API sets -------------------------------------------------------------------------------------------------------

def _section(data, name):
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    opt = struct.unpack_from("<H", data, pe + 20)[0]
    for i in range(nsec):
        s = pe + 24 + opt + 40 * i
        if data[s:s + 8].rstrip(b"\0") == name:
            size, _, raw_size, raw = struct.unpack_from("<IIII", data, s + 8)
            return data[raw:raw + (min(size, raw_size) if size else raw_size)]
    return None


def _w(buf, off, n):
    return buf[off:off + n].decode("utf-16-le")


def load_apisets(path):
    """{lowercase set name without .dll: host dll} for schema v2 (Windows 7) and v6 (Windows 10)."""
    m = _section(open(path, "rb").read(), b".apiset")
    out = {}
    version = struct.unpack_from("<I", m, 0)[0]
    if version == 2:
        count = struct.unpack_from("<I", m, 4)[0]
        for i in range(count):
            name_off, name_len, data_off = struct.unpack_from("<III", m, 8 + 12 * i)
            name = "api-" + _w(m, name_off, name_len).lower()     # stored without the "api-" prefix
            nvals = struct.unpack_from("<I", m, data_off)[0]
            hosts = []
            for j in range(nvals):
                _ino, _inl, vo, vl = struct.unpack_from("<IIII", m, data_off + 4 + 16 * j)
                if vl:
                    hosts.append(_w(m, vo, vl))
            if hosts:
                out[name] = hosts[-1] if len(hosts) == 1 else hosts[0]
    elif version == 6:
        count, entry_off = struct.unpack_from("<I", m, 12)[0], struct.unpack_from("<I", m, 16)[0]
        for i in range(count):
            _f, name_off, name_len, _h, value_off, value_count = struct.unpack_from("<IIIIII", m, entry_off + 24 * i)
            name = _w(m, name_off, name_len).lower()
            for j in range(value_count):
                _vf, _io, il, vo, vl = struct.unpack_from("<IIIII", m, value_off + 20 * j)
                if vl and not il:
                    out[name] = _w(m, vo, vl)
    else:
        raise SystemExit("%s: API set schema version %d not handled" % (path, version))
    return out


def apiset_host(apisets, dll):
    """The host of an API set name (with or without .dll), else None. Matches the way the loader ignores the last
    version digit for v6 (an exact name first, then the longest prefix up to the last hyphen)."""
    n = dll.lower()
    if n.endswith(".dll"):
        n = n[:-4]
    if not (n.startswith("api-") or n.startswith("ext-")):
        return None
    if n in apisets:
        return apisets[n]
    base = n.rsplit("-", 1)[0]
    for k, v in apisets.items():
        if k.rsplit("-", 1)[0] == base:
            return v
    return ""


# ---- export tables --------------------------------------------------------------------------------------------------

class Exports:
    def __init__(self, path):
        self.path = path
        p = pelib.PE(path)
        rva, size = p.dirs[pelib.DIR_EXPORT]
        self.by_name, self.by_ord = {}, {}
        for ordinal, name, frva in p.exports():
            fwd = p.cstr(frva) if rva <= frva < rva + size else None
            entry = (ordinal, name, frva, fwd)
            self.by_ord[ordinal] = entry
            if name:
                self.by_name[name] = entry
        self.pdb = {}
        fj = os.path.join(os.path.dirname(path), "export", "functions.json")
        if os.path.exists(fj):
            for f in json.load(open(fj, encoding="utf-8")):
                self.pdb[int(f["ea"], 16) - p.base] = f["name"]

    def meaning(self, entry):
        """What an export is: its export-table name if it has one (folded code makes the PDB name at that address
        another function's), else the PDB name at its address."""
        _o, name, frva, fwd = entry
        if name:
            return name
        return None if fwd else self.pdb.get(frva)


class World:
    """One Windows build's system binaries."""

    def __init__(self, build, folder):
        self.build = build
        self.dir = folder
        self.is_win7 = build in WIN7_BUILDS
        self.cache = {}
        self.apisets = load_apisets(self.find_file("apisetschema.dll"))

    def find_file(self, dll):
        dll = dll.lower()
        if not dll.endswith((".dll", ".exe", ".sys")):
            dll += ".dll"
        folder = FOLDER_OF.get(dll, dll.rsplit(".", 1)[0])
        d = os.path.join(self.dir, folder)
        if os.path.isdir(d):
            for f in os.listdir(d):
                if f.lower() == dll:
                    return os.path.join(d, f)
        return None

    def exports(self, dll):
        host = apiset_host(self.apisets, dll)
        if host is not None:
            if not host:
                return None, "API set %s has no host" % dll
            dll = host
        if dll.lower() not in self.cache:
            path = self.find_file(dll)
            self.cache[dll.lower()] = Exports(path) if path else None
        e = self.cache[dll.lower()]
        return e, (None if e else "%s not in %s" % (dll, rel(self.dir)))

    def resolve(self, dll, name=None, ordinal=None, depth=0):
        """(entry, exports, error). Follows forwarders."""
        if depth > 8:
            return None, None, "forwarder loop"
        exp, err = self.exports(dll)
        if not exp:
            return None, None, err
        entry = exp.by_name.get(name) if name is not None else exp.by_ord.get(ordinal)
        if not entry:
            what = name if name is not None else "#%d" % ordinal
            return None, exp, "%s!%s not exported" % (dll, what)
        fwd = entry[3]
        if fwd:
            tdll, tsym = fwd.split(".", 1)
            if tdll.lower() == "shunimpl":
                return None, exp, "%s!%s forwards to SHUNIMPL.%s" % (dll, name or "#%d" % ordinal, tsym)
            if tsym.startswith("#"):
                return self.resolve(tdll, ordinal=int(tsym[1:]), depth=depth + 1)
            return self.resolve(tdll, name=tsym, depth=depth + 1)
        return entry, exp, None


def load_worlds():
    """Windows 7, then every later build with binaries, oldest first."""
    worlds = [World(WIN7_BUILD, SHARED)]
    for d in os.listdir(SHARED):
        m = LATER_DIR.match(d)
        # A build's DWM modules alone (win8_9200, win8_9600: references for research) are not a world.
        if m and os.path.isdir(os.path.join(SHARED, d, "apisetschema")):
            worlds.append(World(int(m.group(2)), os.path.join(SHARED, d)))
    return sorted(worlds, key=lambda w: w.build)


# ---- inputs ---------------------------------------------------------------------------------------------------------

def read_defs(folder):
    """{(dll lower, ordinal): name} from every .def in folder."""
    out = {}
    if not folder or not os.path.isdir(folder):      # a module with no import libraries of its own (rdsdwmdr)
        return out
    for fn in os.listdir(folder):
        if not fn.lower().endswith(".def"):
            continue
        lib = None
        for line in open(os.path.join(folder, fn), encoding="utf-8"):
            line = line.split(";", 1)[0].strip()
            m = re.match(r"LIBRARY\s+(\S+)", line, re.I)
            if m:
                lib = m.group(1).lower()
                if not lib.endswith(".dll"):
                    lib += ".dll"
                continue
            m = re.match(r"(\w+)\s+@(\d+)", line)
            if m and lib:
                out[(lib, int(m.group(2)))] = m.group(1)
    return out


BIND_RE = re.compile(r'^\s*PLATFORM_BIND_(NAME|ORDINAL)(_ALSO)?\s*\(\s*(\w+)\s*,\s*(\d+)\s*,\s*(\d+|PLATFORM_LATEST)\s*,'
                     r'\s*L?"([^"]+)"\s*,\s*(?:"([^"]+)"|(\d+)\s*,\s*"([^"]+)")\s*\)', re.M)


class Item:
    """A static import or a runtime binding."""

    def __init__(self, dll, name, ordinal, meaning, where, builds=None, delay=False, id=None):
        self.dll, self.name, self.ordinal, self.meaning = dll, name, ordinal, meaning
        self.where = where
        self.id = id            # a binding's id (Bind_<id>)
        self.also = False       # a binding's further line (PLATFORM_BIND_*_ALSO)
        self.builds = builds    # (min, max) for a binding; None for a static import (every build)
        self.delay = delay
        self.checked = []       # the builds it was checked on
        self.errors = []        # (build, reason)

    def symbol(self):
        return self.name if self.name is not None else "#%d (%s)" % (self.ordinal, self.meaning)


def rel(path):
    """path relative to the repository, or as given when it is on another drive."""
    try:
        return os.path.relpath(path, ROOT).replace("\\", "/")
    except ValueError:
        return path


def read_bindings(path):
    """[Item] from a Bindings.inl X-macro file: one per line, a binding's first line and its _ALSO lines alike."""
    out = []
    text = open(path, encoding="utf-8").read()
    for m in BIND_RE.finditer(text):
        kind, also, field, lo, hi, dll, name, ordinal, meaning = m.groups()
        builds = (int(lo), LATEST if hi == "PLATFORM_LATEST" else int(hi))
        line = text.count("\n", 0, m.start()) + 1
        where = "%s:%d %s" % (rel(path), line, field)
        if kind == "NAME":
            item = Item(dll.lower(), name, None, name, where, builds, id=field)
        else:
            item = Item(dll.lower(), None, int(ordinal), meaning, where, builds, id=field)
        item.also = bool(also)
        out.append(item)
    return out


def check_binding_lines(binds):
    """A binding's _ALSO lines follow its first line (Platform.h makes the id from that one), and the ranges of one
    binding do not overlap (Platform.cpp binds the first line whose range has the build)."""
    first = set()
    for i, item in enumerate(binds):
        if not item.also:
            if item.id in first:
                item.errors.append((None, "%s has a first line already: further lines are PLATFORM_BIND_*_ALSO"
                                          % item.id))
            first.add(item.id)
        elif item.id not in first:
            item.errors.append((None, "no PLATFORM_BIND_NAME or _ORDINAL line of %s before it" % item.id))
        for other in binds[:i]:
            if other.id == item.id and item.builds[0] <= other.builds[1] and other.builds[0] <= item.builds[1]:
                item.errors.append((None, "builds %s overlap those of [%s]" % (format_builds(item.builds),
                                                                               other.where)))


def read_imports(binary, meanings):
    """[Item] for the static imports of binary that are not the stack's own DLLs."""
    out = []
    for dll, name, ordinal, _iat, delay in pelib.PE(binary).imports():
        d = dll.lower()
        if d in STACK:
            continue
        what = "import" + (" (delay)" if delay else "")
        if name is None:
            out.append(Item(d, None, ordinal, meanings.get((d, ordinal)), what, delay=delay))
        else:
            out.append(Item(d, name, None, name, what, delay=delay))
    return out


# ---- the audit ------------------------------------------------------------------------------------------------------

def same_function_name(pdb, meaning):
    """A PDB name names the meaning: equal, or the Nt/Zw names of one system-call stub (10240's dcomp.dll exports its
    NtDComposition* stubs by ordinal only, and its PDB calls some of them Zw*)."""
    if pdb == meaning:
        return True
    return pdb[:2] in ("Nt", "Zw") and meaning[:2] in ("Nt", "Zw") and pdb[2:] == meaning[2:]


def check_one(world, item, original_ords):
    """None when it resolves with the intended meaning, else the reason."""
    dll, ordinal, meaning = item.dll, item.ordinal, item.meaning
    if item.name is not None:
        return world.resolve(dll, name=item.name)[2]
    if not meaning:
        return "%s!#%d: meaning unknown (name it in src/import/*.def or the binding table)" % (dll, ordinal)
    entry, exp, err = world.resolve(dll, ordinal=ordinal)
    if err:
        return err
    pdb = exp.meaning(entry)
    if world.is_win7 and (dll, ordinal) in original_ords:
        # Pinned by the original's import, whose PDB names the slot. The export's own PDB name may differ: Windows 7's
        # gdi32 #1011 DwmGetNotificationTokens is the syscall stub itself, ZwGdiSfmGetNotificationTokens.
        return None
    if pdb:
        if not same_function_name(pdb, meaning):
            return "%s!#%d is %s here, not %s" % (dll, ordinal, pdb or "(unnamed)", meaning)
        return None
    return "%s!#%d: no PDB names for %s, so %s cannot be confirmed" % (dll, ordinal, exp.path, meaning)


def audit(items, worlds, original_ords):
    """Fills each item's checked builds and errors; returns the number of errors."""
    bad = 0
    for item in items:
        if item.builds is None:
            targets = worlds
        else:
            lo, hi = item.builds
            targets = [w for w in worlds if lo <= w.build <= hi]
            if item.ordinal is not None and hi == LATEST:
                item.errors.append((None, "an ordinal binding needs an upper build (PLATFORM_LATEST): its meaning on "
                                          "later builds was never audited"))
            if not targets:
                item.errors.append((None, "no build of %s has binaries in shared/dll" % format_builds(item.builds)))
        for w in targets:
            err = check_one(w, item, original_ords)
            item.checked.append(w.build)
            if err:
                item.errors.append((w.build, err))
        bad += len(item.errors)
    return bad


def audit_module(binary, defs, bindings, original):
    meanings = dict(SDK_ORDINALS)
    meanings.update(read_defs(defs))
    original_ords = set()
    if original:
        for dll, name, ordinal, _iat, _d in pelib.PE(original).imports():
            if name is None:
                original_ords.add((dll.lower(), ordinal))
    imports = read_imports(binary, meanings)
    binds = []
    for b in bindings:
        binds += read_bindings(b)
    check_binding_lines(binds)
    return imports, binds, original_ords


def format_builds(builds):
    lo, hi = builds
    if hi == LATEST:
        return "%d and later" % lo
    return "%d" % lo if lo == hi else "%d-%d" % (lo, hi)


def main_audit(args):
    binary, defs, bindings, original, verbose = args[0], None, [], None, False
    i = 1
    while i < len(args):
        if args[i] == "--defs":
            defs = args[i + 1]; i += 2
        elif args[i] == "--bindings":
            bindings.append(args[i + 1]); i += 2
        elif args[i] == "--original":
            original = args[i + 1]; i += 2
        elif args[i] == "-v":
            verbose = True; i += 1
        else:
            raise SystemExit(__doc__)
    worlds = load_worlds()
    imports, binds, original_ords = audit_module(binary, defs, bindings, original)
    bad = audit(imports + binds, worlds, original_ords)
    for item in imports + binds:
        for build, err in item.errors:
            print("FAIL  %-6s %s!%s  [%s]: %s" % (build or "-", item.dll, item.symbol(), item.where, err))
        if verbose and not item.errors:
            print("ok    %-6s %s!%s  [%s]" % (",".join(str(b) for b in item.checked), item.dll, item.symbol(),
                                               item.where))
    print("%s: %d static imports, %d runtime bindings, builds %s, %d failures" %
          (os.path.basename(binary), len(imports), len(binds), ", ".join(str(w.build) for w in worlds), bad))
    return 1 if bad else 0


# ---- docs/imports.md ------------------------------------------------------------------------------------------------

def binding_group(item):
    """'later' for a line that starts after Windows 7; else 'all' when it has no upper build, 'win7' when it ends."""
    lo, hi = item.builds
    if lo > max(WIN7_BUILDS):
        return "later"
    return "all" if hi == LATEST else "win7"


def code(s):
    return "`%s`" % s


def import_label(item):
    label = item.name if item.name is not None else "#%d %s" % (item.ordinal, item.meaning)
    return label + (" (delay)" if item.delay else "")


def binding_table(lines, items):
    lines.append("| DLL | Function | Builds | Binding |")
    lines.append("|---|---|---|---|")
    for item in items:
        fn = item.name if item.name is not None else "#%d %s" % (item.ordinal, item.meaning)
        lines.append("| %s | %s | %s | %s |" % (item.dll, code(fn), format_builds(item.builds), code(item.id)))


def main_markdown(args):
    out, bindir = None, None
    i = 0
    while i < len(args):
        if args[i] == "--markdown":
            out = args[i + 1]; i += 2
        elif args[i] == "--bin":
            bindir = args[i + 1]; i += 2
        else:
            raise SystemExit(__doc__)
    if not out or not bindir:
        raise SystemExit(__doc__)
    worlds = load_worlds()
    modules, bad = [], 0
    for binary, project, original in MODULES:
        path = os.path.join(bindir, binary)
        if not os.path.exists(path):
            raise SystemExit("%s: not built (the superbuild stages it there)" % path)
        imports, binds, original_ords = audit_module(
            path, os.path.join(ROOT, project, "src", "import"),
            [os.path.join(ROOT, project, "src", "platform", "Bindings.inl")], os.path.join(SHARED, original))
        bad += audit(imports + binds, worlds, original_ords)
        stack = sorted({dll for dll, *_ in pelib.PE(path).imports() if dll.lower() in STACK}, key=str.lower)
        modules.append((binary, project, imports, binds, stack))
    if bad:
        raise SystemExit("%d audit failures: run the audit on each module (its <module>_audit test) and fix them first"
                         % bad)

    names = ["Windows 7 (%d)" % w.build if w.is_win7 else "build %d" % w.build for w in worlds]
    builds = names[0] if len(names) == 1 else ", ".join(names[:-1]) + " and " + names[-1]
    lines = [
        "# Imports: Windows 7 and later builds",
        "",
        "Generated by `python -I tools/win10/audit_imports.py --markdown docs/imports.md --bin build/bin/Release` from the",
        "built binaries and each module's `src/import/*.def` and `src/platform/Bindings.inl`. Do not edit it by hand;",
        "rerun it after changing an import or a binding.",
        "",
        "Every binary of the stack runs on Windows 7, on Windows 10 build 10240 and on builds 19041-19045. Its **static",
        "imports** are only what every supported build exports with the same meaning, so they are all Windows 7",
        "functions. Everything else is a **runtime binding**: lines of the module's `src/platform/Bindings.inl`, each",
        "with the builds it is for, bound with `GetProcAddress` on those builds only (`src/platform/Platform.h`). A",
        "binding has one line per DLL, export or ordinal it takes (19041's win32u names for 10240's dcomp ordinals);",
        "each line is a row below.",
        "",
        "- **From Windows 7, not on every build**: imports of the original that a later build lacks or gives another",
        "  meaning (the Builds column says up to which build they bind). On the builds past that, the module's import",
        "  shim (`src/platform/Imports.cpp`) calls a replacement, rebuilds the function, or fails with a documented code",
        "  (`docs/win10-plan.md` §6).",
        "- **Added in later Windows**: what a later build offers in their place. Names bind on that build and every later",
        "  one; ordinals only on the builds whose meaning was audited.",
        "- **Every build, at runtime**: functions all builds export, whose calls the platform layer wraps under the",
        "  import's own name (a shim cannot also import it).",
        "",
        "`tools/win10/audit_imports.py` (each module's `<module>_audit` test) checked every line below against the",
        "system binaries of %s in `shared/dll/`." % builds,
        "",
        "One exception binds outside the tables: `src/platform/ThemeSource.cpp` (dwm and udwm) binds uxtheme's",
        "`#7 GetThemeDefaults`, `#92 LoaderLoadTheme` and `#16 OpenThemeDataFromFile` against this machine's uxtheme,",
        "on the builds its own list names (10240 and 19041-19045; on Windows 7, ordinal 92 is",
        "`GetBufferedPaintTargetDC`). It uses the machine's real build even in a test that pretends to run on another",
        "(`docs/win10-plan.md`, Phase 1).",
        "",
        "## Summary",
        "",
        "| Binary | Static imports (Windows 7 and later) | From Windows 7, not on every build | Added in later Windows | Every build, at runtime |",
        "|---|---|---|---|---|",
    ]
    for binary, _project, imports, binds, _stack in modules:
        groups = [binding_group(b) for b in binds]
        lines.append("| %s | %d | %d | %d | %d |" % (binary, len(imports), groups.count("win7"), groups.count("later"),
                                                     groups.count("all")))
    for binary, project, imports, binds, stack in modules:
        lines += ["", "## %s" % binary, ""]
        for title, group in (("From Windows 7, not on every build", "win7"), ("Added in later Windows", "later"),
                             ("Every build, at runtime", "all")):
            items = [b for b in binds if binding_group(b) == group]
            lines += ["### %s" % title, ""]
            if items:
                binding_table(lines, items)
            else:
                lines.append("None.")
            lines.append("")
        lines += ["### Static imports (Windows 7 and later)", ""]
        by_dll = {}
        for item in imports:
            by_dll.setdefault(item.dll, []).append(item)
        for dll in sorted(by_dll):
            names = sorted(by_dll[dll], key=lambda it: (it.name is None, (it.name or "").lower(), it.ordinal or 0))
            lines.append("- **%s** (%d): %s" % (dll, len(names), ", ".join(code(import_label(it)) for it in names)))
        if stack:
            lines.append("- From the stack itself (not audited here): %s" % ", ".join(stack))
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print("%s: %d modules, builds %s" % (out, len(modules), ", ".join(str(w.build) for w in worlds)))
    return 0


def main():
    args = sys.argv[1:]
    if not args:
        raise SystemExit(__doc__)
    if args[0] == "--markdown":
        return main_markdown(args)
    if args[0].startswith("-"):
        raise SystemExit(__doc__)
    return main_audit(args)


if __name__ == "__main__":
    sys.exit(main())
