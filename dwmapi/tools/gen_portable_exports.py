"""The portable dwmapi.dll's export table (docs/win10-plan.md, Phase 2: our dwmapi may replace 10240's and 19041's).

usage: python -I tools/gen_portable_exports.py            writes src/platform/dwmapi_portable.def and Stubs.inl
       python -I tools/gen_portable_exports.py --check     fails when the written files are out of date, or when a
                                                           caller in shared/dll would bind an ordinal to another function
       python -I tools/gen_portable_exports.py --dll <dll> checks a built DLL's export table

Inputs: src/dwmapi.def (Windows 7's table, exactly as the original's) and each later build's dwmapi.dll with its IDA
export (../shared/dll/win10_<build>/dwmapi/, functions.json for the PDB names of NONAME entries): 10240 and 19041
(the LTSC 2021 VM's 19044, for builds 19041-19045).

The portable table is the union of the three:
  1. Every Windows 7 NONAME ordinal keeps its number and its Windows 7 function: Windows 7 callers bind those by
     ordinal. Where a later build exports the same function by name at that ordinal, the entry gets the name too.
  2. Every later build's NONAME ordinal that rule 1 left free keeps its number: Windows 10 callers bind those by
     ordinal. It is our function if we have one of that name (Windows 7's, or one of PORTABLE), else a stub. No two
     later builds give one NONAME number two meanings (docs/win10-19041-plan.md §7 Q9); the script fails if one does.
  3. Every later build's name keeps that build's number if rule 1 or 2 left it free, oldest build first: Windows 10's
     callers bind some names by ordinal (10240's and 19041's d3d9 import #136 and #137, which both export as
     DwmpAllocateSecurityDescriptor and DwmpFreeSecurityDescriptor). No Windows 7 binary in shared/dll imports a named
     dwmapi export by ordinal, so Windows 7's names give way.
  4. Every other name either table exports: Windows 7's number if free, else the next free one from 200.
A name is our function if we have one, else a stub. Where an ordinal has two meanings, rule 1 wins (Windows 7's
NONAME). The script prints those collisions, and every later build's name that could not keep its number (a caller
binding it by ordinal would get another function). A stub fails promptly (Stubs.cpp): E_NOTIMPL unless Stubs.cpp names
another kind.

Both modes also read every binary in shared/dll that imports dwmapi by ordinal: Windows 7's (the folders not named
win<version>_<build>) and those of each build in LATER_BUILDS (win10_<build>). The table is refused (nothing written,
or --check fails) when it gives such an ordinal another function than that build's dwmapi does.
"""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REPO = os.path.dirname(ROOT)
sys.path.insert(0, os.path.join(ROOT, "tools"))
import pe as pelib  # noqa: E402

WIN7_DEF = os.path.join(ROOT, "src", "dwmapi.def")
SHARED = os.path.join(REPO, "shared", "dll")
OTHER_BUILD_DIR = re.compile(r"^win\d+_\d+$")   # shared/dll/win10_10240/, win8_9600/: not Windows 7's binaries
LATER_BUILDS = (10240, 19041)       # oldest first: rule 3 lets the older build's name keep a disputed number
OUT_DEF = os.path.join(ROOT, "src", "platform", "dwmapi_portable.def")
OUT_STUBS = os.path.join(ROOT, "src", "platform", "Stubs.inl")
FIRST_FREE = 200

# Later builds' exports that this dwmapi implements (src/Exports.h, PORT10): not stubs.
PORTABLE = {"DwmpCreateSharedThumbnailVisual", "DwmpQueryWindowThumbnailSourceSize",
            "DwmpCreateSharedVirtualDesktopVisual", "DwmpUpdateSharedVirtualDesktopVisual",
            "DwmpUpdateAccentBlurRect", "DwmpTransitionWindow", "DwmpTransitionWindowWithRects",
            "DwmTransitionOwnedWindow", "DwmpUpdateDesktopThumbnail", "DwmpAllocateSecurityDescriptor",
            "DwmpFreeSecurityDescriptor", "DwmpBeginTransitionRequest", "DwmpBeginTransitionRequestWithGUID",
            "DwmpBeginTransitionRequestWithGUIDEx", "DwmpEndTransitionRequest", "DwmpEnableDDASupport",
            "DwmpTransitionBitmap", "DwmpSetImmersiveIconic", "DwmpSetImmersiveIconicNotifyWindow",
            "DwmpResetColorizationParameters", "DwmpCreateSessionShutdownEvent",
            "DwmGetUnmetTabRequirements"}

# Stubs that are not "HRESULT, E_NOTIMPL" (Stubs.cpp implements each kind).
STUB_KIND = {"DllCanUnloadNow": "CANUNLOAD", "DllGetClassObject": "CLASSOBJECT"}


def read_win7_def():
    """{ordinal: (export name, internal symbol, noname)}"""
    out = {}
    for line in open(WIN7_DEF, encoding="utf-8"):
        line = line.split(";", 1)[0].strip()
        m = re.match(r"(\w+)(?:=(\w+))?\s+@(\d+)(\s+NONAME)?$", line)
        if m:
            name, internal, ordinal, noname = m.groups()
            out[int(ordinal)] = (name, internal or name, bool(noname))
    return out


def read_build(build):
    """{ordinal: (export name or None, meaning)}: the meaning of a NONAME entry is its PDB name."""
    folder = os.path.join(SHARED, "win10_%d" % build, "dwmapi")
    p = pelib.PE(os.path.join(folder, "dwmapi.dll"))
    pdb = {}
    for f in json.load(open(os.path.join(folder, "export", "functions.json"), encoding="utf-8")):
        pdb[int(f["ea"], 16) - p.base] = f["name"]
    return {o: (n, n or pdb.get(rva)) for o, n, rva in p.exports()}


def read_later():
    """[(build, its table)], oldest first."""
    return [(b, read_build(b)) for b in LATER_BUILDS]


def layout():
    w7, later = read_win7_def(), read_later()
    ours = {internal for _n, internal, _x in w7.values()} | {n for n, _i, _x in w7.values()} | PORTABLE
    table = {}      # ordinal -> [export name or None, symbol]
    notes = []

    def ours_or_stub(name):
        return name if name in ours else "stub:" + name

    # 1. Windows 7's NONAME ordinals.
    for o, (name, internal, noname) in sorted(w7.items()):
        if not noname:
            continue
        entry = [None, internal]
        for build, exp in later:
            if o not in exp:
                continue
            lname, meaning = exp[o]
            if lname and meaning == name:
                entry[0] = lname
            elif meaning != name:
                notes.append("#%d: Windows 7 %s keeps the number; %d has %s%s there" %
                             (o, name, build, meaning, "" if lname else " (NONAME)"))
        table[o] = entry

    # 2. Later builds' NONAME ordinals.
    noname_of = {}      # ordinal -> (build, meaning) of rule 2's entries
    for build, exp in later:
        for o, (name, meaning) in sorted(exp.items()):
            if name:
                continue
            if o in noname_of:
                if noname_of[o][1] != meaning:
                    raise SystemExit("#%d is NONAME %s on %d and %s on %d: one number, two meanings (dispatch by build)"
                                     % (o, noname_of[o][1], noname_of[o][0], meaning, build))
                continue
            if o in table:
                continue        # Windows 7's (rule 1), noted there
            table[o] = [None, ours_or_stub(meaning)]
            noname_of[o] = (build, meaning)

    # Every name, with the symbol it gets.
    names = {}
    for o, (name, internal, noname) in w7.items():
        if not noname:
            names[name] = internal
    for _build, exp in later:
        for o, (name, meaning) in exp.items():
            if name and name not in names:
                names[name] = ours_or_stub(name)
    placed = {e[0] for e in table.values() if e[0]}

    # 3. Later builds' names at their own numbers.
    for _build, exp in later:
        for o, (name, meaning) in sorted(exp.items()):
            if name and name not in placed and o not in table:
                table[o] = [name, names[name]]
                placed.add(name)

    # 4. The other names.
    w7_ordinal = {name: o for o, (name, _i, noname) in w7.items() if not noname}
    nxt = FIRST_FREE
    for name in sorted((n for n in names if n not in placed), key=lambda n: (w7_ordinal.get(n, 1 << 16), n)):
        o = w7_ordinal.get(name)
        if o is None or o in table:
            while nxt in table:
                nxt += 1
            o = nxt
        table[o] = [name, names[name]]
        placed.add(name)

    # Later builds' names that lost their number to another build's export (rule 1's losses are noted above).
    ordinal_of = {e[0]: o for o, e in table.items() if e[0]}
    for build, exp in later:
        for o, (name, _meaning) in sorted(exp.items()):
            if name and ordinal_of[name] != o and not (o in w7 and w7[o][2]):
                taker = table[o][0] or symbol_meaning(table[o]) + " (NONAME)"
                notes.append("#%d: %d's %s moved to #%d; %s has the number" % (o, build, name, ordinal_of[name], taker))
    return table, notes


def symbol_meaning(entry):
    """The function an entry stands for: its symbol, a stub's meaning, or its name."""
    _name, symbol = entry
    return symbol[5:] if symbol.startswith("stub:") else symbol


def ordinal_importers():
    """[(build, binary, ordinal)]: every by-ordinal dwmapi import of the binaries in shared/dll. Windows 7's folders are
    build 7601's."""
    out = []
    folders = [(7601, os.path.join(SHARED, d)) for d in os.listdir(SHARED)
               if not OTHER_BUILD_DIR.match(d) and os.path.isdir(os.path.join(SHARED, d))]
    for build in LATER_BUILDS:
        root = os.path.join(SHARED, "win10_%d" % build)
        folders += [(build, os.path.join(root, d)) for d in os.listdir(root) if os.path.isdir(os.path.join(root, d))]
    for build, folder in folders:
        for f in os.listdir(folder):
            if not f.lower().endswith((".dll", ".exe")) or f.lower() == "dwmapi.dll":
                continue
            try:
                imports = pelib.PE(os.path.join(folder, f)).imports()
            except Exception:       # not a PE file we read (a MUI, a resource-only file)
                continue
            for dll, name, ordinal, _iat, _delay in imports:
                if name is None and dll.lower().startswith("dwmapi"):
                    out.append((build, f, ordinal))
    return out


def check_importers(table):
    """Problems: an ordinal a caller in shared/dll imports that the table gives another function than the caller's
    build does."""
    w7, later = read_win7_def(), dict(read_later())
    bad = []
    for build, binary, o in sorted(set(ordinal_importers())):
        if build in later:
            want = later[build].get(o, (None, None))[1]     # the build's export name, or its PDB name if NONAME
        else:
            want = w7[o][1] if o in w7 else None            # Windows 7's symbol
        entry = table.get(o)
        # An entry matches by the function it calls or by its export name: a Windows 7 alias
        # (DwmpRetired108=DwmpSetColorizationColor) calls a symbol of another name.
        if want is None or entry is None or want not in (symbol_meaning(entry), entry[0]):
            got = symbol_meaning(entry) if entry else "nothing"
            bad.append("%d %s imports dwmapi #%d (%s): the table has %s there" % (build, binary, o, want, got))
    return bad


def render(table):
    lines = ["; GENERATED by tools/gen_portable_exports.py from src/dwmapi.def and 10240's and 19041's dwmapi.dll. Do",
             "; not edit. The portable dwmapi.dll's export table: Windows 7's, 10240's and 19041's, merged (the script's",
             "; docstring has the rules). stub:<name> entries are Stubs.cpp's DwmpStub_<name>.",
             "LIBRARY dwmapi", "EXPORTS"]
    stubs = []
    for o in sorted(table):
        name, symbol = table[o]
        target = symbol
        if symbol.startswith("stub:"):
            stub = symbol[5:]
            stubs.append(stub)
            target = "DwmpStub_" + stub
        if name:
            lhs = name if name == target else "%s=%s" % (name, target)
            lines.append("    %-60s @%d" % (lhs, o))
        else:
            # NONAME: the import library still needs a symbol; keep the meaning's name where it is free.
            alias = "DwmpOrdinal%d" % o
            lines.append("    %-60s @%d NONAME" % ("%s=%s" % (alias, target), o))
    inl = ["// GENERATED by tools/gen_portable_exports.py. Do not edit. The later builds' exports the portable dwmapi.dll",
           "// stubs (Stubs.cpp): DWMAPI_STUB(name, kind), kind HRESULT unless STUB_KIND in the script says otherwise."]
    for s in sorted(set(stubs)):
        inl.append("DWMAPI_STUB(%s, %s)" % (s, STUB_KIND.get(s, "HRESULT")))
    return "\n".join(lines) + "\n", "\n".join(inl) + "\n"


def check_dll(path):
    """The built DLL exports what the tables promise: every Windows 7 ordinal (NONAME kept), every later build's NONAME
    ordinal not taken by Windows 7, every name of all of them, and the merged table's numbers."""
    w7, later = read_win7_def(), read_later()
    got = {o: n for o, n, _r in pelib.PE(path).exports()}
    names = {n for n in got.values() if n}
    bad = 0
    for o, (name, _i, noname) in w7.items():
        if noname and o not in got:
            print("missing Windows 7 #%d (%s)" % (o, name)); bad += 1
        if not noname and name not in names:
            print("missing Windows 7 name %s" % name); bad += 1
    for build, exp in later:
        for o, (name, meaning) in exp.items():
            if name and name not in names:
                print("missing %d name %s" % (build, name)); bad += 1
            if not name and o not in got:
                print("missing %d #%d (%s)" % (build, o, meaning)); bad += 1
    table, _notes = layout()
    for o, (name, _s) in table.items():
        if got.get(o, "?") != name:
            print("#%d: %s, expected %s" % (o, got.get(o, "(absent)"), name or "(NONAME)")); bad += 1
    print("%s: %d exports, %d problems" % (os.path.basename(path), len(got), bad))
    return 1 if bad else 0


def main():
    args = sys.argv[1:]
    if len(args) == 2 and args[0] == "--dll":
        sys.exit(check_dll(args[1]))
    table, notes = layout()
    text_def, text_inl = render(table)
    if args == ["--check"]:
        stale = [p for p, t in ((OUT_DEF, text_def), (OUT_STUBS, text_inl))
                 if not os.path.exists(p) or open(p, encoding="utf-8").read() != t]
        for p in stale:
            print("out of date: %s (run tools/gen_portable_exports.py)" % os.path.relpath(p, ROOT))
        wrong = check_importers(table)
        for w in wrong:
            print(w)
        sys.exit(1 if stale or wrong else 0)
    if args:
        raise SystemExit(__doc__)
    for n in notes:
        print(n)
    wrong = check_importers(table)
    if wrong:
        for w in wrong:
            print(w)
        sys.exit("nothing written: the table would break the callers above")
    for p, t in ((OUT_DEF, text_def), (OUT_STUBS, text_inl)):
        with open(p, "w", encoding="utf-8", newline="\n") as f:
            f.write(t)
    print("%d exports, %d stubs" % (len(table), text_inl.count("DWMAPI_STUB(")))


if __name__ == "__main__":
    main()
