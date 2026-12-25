# IDAPython: export per-class pseudocode, function index, strings, imports, vtables.
# Copy of the projects' tools/ida_export.py (identical in all five) with one change for the Win10 binaries:
# class file names longer than 100 characters (deep STL template instantiations in dcomp/dxgi/d3d11) are cut and
# suffixed with a hash, because the full names exceed MAX_PATH. classes.json still maps each full class name to
# its file. Output is otherwise identical to the original's.
import os, re, json, hashlib
import idaapi, idautils, idc, ida_funcs, ida_name, ida_hexrays, ida_nalt, ida_bytes, ida_segment, ida_lines

# Default: ../shared/dll/<module>/export, where <module> is derived from the input file name
# (uDWM.dll -> udwm, dwm.exe -> dwm, ...). Override with UDWM_EXPORT.
_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
_MODULE = os.path.splitext(idaapi.get_root_filename())[0].lower()
OUT = os.environ.get("UDWM_EXPORT", os.path.join(os.path.dirname(_ROOT), "shared", "dll", _MODULE, "export"))
os.makedirs(os.path.join(OUT, "classes"), exist_ok=True)
os.makedirs(os.path.join(OUT, "disasm"), exist_ok=True)

idaapi.auto_wait()
have_hr = ida_hexrays.init_hexrays_plugin()

def demangle(ea):
    n = ida_name.get_name(ea)
    d = ida_name.demangle_name(n, idc.get_inf_attr(idc.INF_SHORT_DEMNAMES))
    return n, (d or n)

def class_of(dem):
    # take the outermost "A::B::" scope before the function name
    s = re.sub(r"\(.*$", "", dem)          # drop args
    s = re.sub(r"^.*?\b(__\w+|public:|private:|protected:|static|virtual)\s+", "", s)
    s = s.split(" ")[-1]
    # strip template args for grouping
    depth = 0; clean = ""
    for ch in s:
        if ch == "<": depth += 1; continue
        if ch == ">": depth -= 1; continue
        if depth == 0: clean += ch
    parts = clean.split("::")
    if len(parts) >= 2:
        return "::".join(parts[:-1])
    return None

groups = {}
index = []
for ea in idautils.Functions():
    raw, dem = demangle(ea)
    cls = class_of(dem) or "_global"
    f = ida_funcs.get_func(ea)
    size = f.end_ea - f.start_ea
    index.append({"ea": "%X" % ea, "name": raw, "demangled": dem, "class": cls, "size": size})
    groups.setdefault(cls, []).append((ea, raw, dem))

def safe(cls):
    s = re.sub(r"[^A-Za-z0-9_.-]", "_", cls.replace("::", "__"))
    if len(s) > 100:
        s = s[:88] + "_" + hashlib.sha1(cls.encode("utf-8")).hexdigest()[:11]
    return s

def disasm(ea):
    out = []
    for item in idautils.FuncItems(ea):
        n = ida_name.get_name(item)
        if item != ea and n:
            out.append("%s:" % n)
        line = ida_lines.tag_remove(idc.generate_disasm_line(item, 0) or "")
        out.append("  %X  %s" % (item, line))
    return "\n".join(out)

summary = {}
for cls, funcs in groups.items():
    asm = []
    for ea, raw, dem in funcs:
        asm.append(";; ==== %X  %s\n;; %s\n%s\n" % (ea, dem, raw, disasm(ea)))
    with open(os.path.join(OUT, "disasm", safe(cls) + ".asm"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(asm))
    lines = []
    total = 0
    for ea, raw, dem in funcs:
        lines.append("// ==== %X  %s\n// %s" % (ea, dem, raw))
        code = None
        if have_hr:
            try:
                cf = ida_hexrays.decompile(ea)
                if cf: code = str(cf)
            except Exception as e:
                code = "// decompile failed: %s" % e
        if code is None:
            code = "// (no decompilation: Hex-Rays returned nothing; see disasm/%s.asm)" % safe(cls)
        total += code.count("\n")
        lines.append(code)
        lines.append("")
    with open(os.path.join(OUT, "classes", safe(cls) + ".c"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    summary[cls] = {"file": "classes/" + safe(cls) + ".c", "functions": len(funcs), "lines": total}

with open(os.path.join(OUT, "functions.json"), "w", encoding="utf-8") as fh:
    json.dump(index, fh, indent=1)
with open(os.path.join(OUT, "classes.json"), "w", encoding="utf-8") as fh:
    json.dump(summary, fh, indent=1)

# imports
imps = []
for i in range(ida_nalt.get_import_module_qty()):
    mod = ida_nalt.get_import_module_name(i)
    def cb(ea, name, ordv, mod=mod):
        imps.append("%s!%s @%X" % (mod, name or ("#%d" % ordv), ea)); return True
    ida_nalt.enum_import_names(i, cb)
with open(os.path.join(OUT, "imports.txt"), "w", encoding="utf-8") as fh:
    fh.write("\n".join(imps))

# exports
with open(os.path.join(OUT, "exports.txt"), "w", encoding="utf-8") as fh:
    for idx, ordv, ea, name in idautils.Entries():
        fh.write("%d %X %s\n" % (ordv, ea, name))

# strings
with open(os.path.join(OUT, "strings.txt"), "w", encoding="utf-8") as fh:
    for s in idautils.Strings():
        try: fh.write("%X %s\n" % (s.ea, str(s).replace("\n", "\\n")))
        except Exception: pass

# vtables / RTTI-ish named data
with open(os.path.join(OUT, "vtables.txt"), "w", encoding="utf-8") as fh:
    for ea, name in idautils.Names():
        if "vftable" in name or name.startswith("??_7"):
            dem = ida_name.demangle_name(name, 0) or name
            fh.write("== %X %s\n" % (ea, dem))
            p = ea
            while True:
                v = ida_bytes.get_qword(p) if idaapi.inf_is_64bit() else ida_bytes.get_dword(p)
                if not ida_funcs.get_func(v) or (p != ea and ida_name.get_name(p)):
                    break
                _, d = demangle(v)
                fh.write("  +%02X %X %s\n" % (p - ea, v, d))
                p += 8 if idaapi.inf_is_64bit() else 4

# all named globals (data)
with open(os.path.join(OUT, "globals.txt"), "w", encoding="utf-8") as fh:
    for ea, name in idautils.Names():
        if not ida_funcs.get_func(ea):
            seg = ida_segment.get_segm_name(ida_segment.getseg(ea))
            fh.write("%X %s %s\n" % (ea, seg, ida_name.demangle_name(name, 0) or name))

idc.qexit(0)
