"""Writes src/PipelineTables.inc: the HLSL shader-fragment tables and the precompiled pipeline selection rows of the HW
shader pipeline, copied from the original's .data/.rdata:

  g_pVertexShaderFunctionTables  0x7FF4E18CF18  4 stages (LightingSetup, MapInputData, TransformData, ExpandData)
  g_pPixelShaderFunctionTables   0x7FF4E18CF38  4 stages (CalculateColor, TransformColor, TranslateColorSpace,
                                                MultiplyResult)
  g_oPipelineEntryTable_2_Elements  0x7FF4E18D800  42 rows  {vs, ps, hash[2]}
  g_oPipelineEntryTable_3_Elements  0x7FF4E18DAA0  330 rows {vs, ps, hash[3]}
  g_oPipelineEntryTable_4_Elements  0x7FF4E1923E0  492 rows {vs, ps, hash[4]}

Each stage table is an array of VertexShaderFunction / PixelShaderFunction pointers (0x50-byte records: the fragment's
name and HLSL body, its arguments and its constant parameters). The HLSL text is not compiled at run time (the shaders
are the precompiled blobs of the resources); the code only reads the parameter lists (register allocation) and the
pixel functions' transparency effect.

usage: python -I tools/gen_pipeline_tables.py [output]

The tables are data, so the generated file is committed.
"""
import os, struct, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHARED = os.environ.get("UDWM_SHARED_DLL", os.path.join(os.path.dirname(ROOT), "shared", "dll"))
DLL = os.path.join(SHARED, "dwmcore", "dwmcore.dll")
BASE = 0x7FF4E0B0000

data = open(DLL, "rb").read()
pe = struct.unpack_from("<I", data, 0x3C)[0]
nsec = struct.unpack_from("<H", data, pe + 6)[0]
optsz = struct.unpack_from("<H", data, pe + 20)[0]
SECS = []
for i in range(nsec):
    o = pe + 24 + optsz + i * 40
    vsize, va, rsize, raw = struct.unpack_from("<IIII", data, o + 8)
    SECS.append((va, max(vsize, rsize), raw, rsize))


def read(ea, n):
    rva = ea - BASE
    for va, size, raw, rsize in SECS:
        if va <= rva < va + size:
            off = rva - va
            chunk = data[raw + off:raw + min(off + n, rsize)] if off < rsize else b""
            if len(chunk) < n:
                raise SystemExit("%X: zero-initialized data (set at run time)" % ea)
            return chunk
    raise SystemExit("%X is not in the image" % ea)


def u32(ea):
    return struct.unpack("<I", read(ea, 4))[0]


def u64(ea):
    return struct.unpack("<Q", read(ea, 8))[0]


def cstr(ea):
    out = b""
    while True:
        c = read(ea + len(out), 1)
        if c == b"\0":
            return out
        out += c


def literal(b):
    """A C string literal, split into lines at the HLSL newlines."""
    parts = []
    cur = ""
    for ch in b.decode("latin1"):
        if ch == "\n":
            cur += "\\n"
            parts.append(cur)
            cur = ""
        elif ch == "\\":
            cur += "\\\\"
        elif ch == '"':
            cur += '\\"'
        elif ch == "\t":
            cur += "\\t"
        elif ch == "\r":
            cur += "\\r"
        elif 32 <= ord(ch) < 127:
            cur += ch
        else:
            cur += "\\x%02X\"\"" % ord(ch)
    if cur or not parts:
        parts.append(cur)
    if len(parts) == 1:
        return '"%s"' % parts[0]
    return "\n    ".join('"%s"' % p for p in parts)


lines = []
w = lines.append
strings = {}        # ea -> name
string_defs = []
records = {}        # ea -> name (16-byte {name, dw, dw} arrays)
record_defs = []


def string(ea):
    if ea == 0:
        return "nullptr"
    if ea not in strings:
        name = "s_sz%X" % (ea & 0xFFFFFF)
        strings[ea] = name
        string_defs.append("static const char %s[] = %s;" % (name, literal(cstr(ea))))
    return strings[ea]


def record_array(ea, count, ctype):
    if ea == 0 or count == 0:
        return "nullptr"
    if ea not in records:
        name = "s_rg%X" % (ea & 0xFFFFFF)
        records[ea] = name
        rows = []
        for i in range(count):
            p = ea + 16 * i
            rows.append("    { %s, %d, %d }," % (string(u64(p)), u32(p + 8), u32(p + 12)))
        record_defs.append("static const %s %s[%d] =\n{\n%s\n};" % (ctype, name, count, "\n".join(rows)))
    return records[ea]


def hexu(v):
    return "0x%X" % v if v > 9 else "%d" % v


VS_TABLES = [("g_pLightingSetupFunctions", 0x7FF4E18A070, 4), ("g_pMapInputDataFunctions", 0x7FF4E18A020, 3),
             ("g_pTransformDataFunctions", 0x7FF4E189FE0, 2), ("g_pExpandDataFunctions", 0x7FF4E18A090, 4)]
PS_TABLES = [("g_pCalculateColorFunctions", 0x7FF4E18A100, 6), ("g_pTransformColorFunctions", 0x7FF4E18A038, 3),
             ("g_pTranslateColorSpaceFunctions", 0x7FF4E18A050, 3), ("g_pMultiplyResultFunctions", 0x7FF4E18A130, 6)]

vs_funcs = {}
vs_defs = []
ps_funcs = {}
ps_defs = []


def vs_function(ea):
    if ea not in vs_funcs:
        name = "s_vsf%X" % (ea & 0xFFFFFF)
        vs_funcs[ea] = name
        f = [u64(ea + 8 * k) for k in range(10)]
        vs_defs.append("static const VertexShaderFunction %s = { %s, %s, %s, %s, 0, %d, %s, %d, %s, %d, nullptr };  // 0x%X"
                       % (name, string(f[0]), hexu(f[1] & 0xFFFFFFFF), string(f[2]), hexu(f[3] & 0xFFFFFFFF),
                          f[4], record_array(f[5], f[4], "ShaderFunctionArgument"), f[6],
                          record_array(f[7], f[6], "ShaderFunctionConstantData"), f[8], ea))
        assert f[9] == 0 and f[8] == 0
    return vs_funcs[ea]


def ps_function(ea):
    if ea not in ps_funcs:
        name = "s_psf%X" % (ea & 0xFFFFFF)
        ps_funcs[ea] = name
        f = [u64(ea + 8 * k) for k in range(10)]
        ps_defs.append("static const PixelShaderFunction %s = { (TransparencyEffect::Enum)%d, %s, %s, %s, %s, 0, %d, %s, %d, %s, %d };"
                       "  // 0x%X"
                       % (name, f[0] & 0xFFFFFFFF, string(f[1]), hexu(f[2] & 0xFFFFFFFF), string(f[3]),
                          hexu(f[4] & 0xFFFFFFFF), f[5], record_array(f[6], f[5], "ShaderFunctionArgument"), f[7],
                          record_array(f[8], f[7], "ShaderFunctionConstantData"), f[9], ea))
    return ps_funcs[ea]


stage_defs = []
for name, ea, n in VS_TABLES:
    entries = [vs_function(u64(ea + 8 * i)) for i in range(n)]
    stage_defs.append("// 0x%X\nconst VertexShaderFunction *%s[%d] = { %s };" % (ea, name, n, ", ".join("&" + e for e in entries)))
for name, ea, n in PS_TABLES:
    entries = [ps_function(u64(ea + 8 * i)) for i in range(n)]
    stage_defs.append("// 0x%X\nconst PixelShaderFunction *%s[%d] = { %s };" % (ea, name, n, ", ".join("&" + e for e in entries)))

# The stage tables of the two lookups must be the ones above, in this order.
for k, (name, ea, n) in enumerate(VS_TABLES):
    assert u64(0x7FF4E18CF18 + 8 * k) == ea
for k, (name, ea, n) in enumerate(PS_TABLES):
    assert u64(0x7FF4E18CF38 + 8 * k) == ea

w("// Generated by tools/gen_pipeline_tables.py from the original dwmcore.dll (6.1.7601.18917). Do not edit.")
w("// The shader-fragment tables of the HW shader pipeline and the pipeline selection rows (docs/CHwShaderPipelineBuilder.md,")
w("// docs/CHwSurfaceRenderTargetSharedData.md).")
w("")
w("// The strings: fragment names and HLSL bodies, argument and constant names.")
lines.extend(string_defs)
w("")
w("// {name, type, flags} records: arguments (ShaderFunctionArgument) and constant parameters (ShaderFunctionConstantData).")
lines.extend(record_defs)
w("")
w("// Vertex fragments: {name, cchName, body, cchBody, pad, cArguments, rgArguments, cConstants, rgConstants, reserved}.")
lines.extend(vs_defs)
w("")
w("// Pixel fragments: {transparency, name, cchName, body, cchBody, pad, cArguments, rgArguments, cConstants, rgConstants,")
w("// reserved}.")
lines.extend(ps_defs)
w("")
lines.extend(stage_defs)
w("")
w("// 0x7FF4E18CF18, 0x7FF4E18CF38: the stage tables, indexed by ShaderFunctionDefinition slot.")
w("const VertexShaderFunction **g_pVertexShaderFunctionTables[4] = { %s };"
  % ", ".join(n for n, _, _ in VS_TABLES))
w("const PixelShaderFunction **g_pPixelShaderFunctionTables[4] = { %s };"
  % ", ".join(n for n, _, _ in PS_TABLES))
w("")

for n, ea, rows in ((2, 0x7FF4E18D800, 42), (3, 0x7FF4E18DAA0, 330), (4, 0x7FF4E1923E0, 492)):
    stride = 4 * (n + 2)
    w("// 0x%X g_oPipelineEntryTable_%d_Elements: {vertex shader, pixel shader, item hashes}" % (ea, n))
    w("const ShaderTableEntry_%d_Hashes g_oPipelineEntryTable_%d_Elements[%d] =" % (n, n, rows))
    w("{")
    for r in range(rows):
        v = [u32(ea + stride * r + 4 * k) for k in range(n + 2)]
        w("    { %d, %d, { %s } }," % (v[0], v[1], ", ".join(str(x) for x in v[2:])))
    w("};")
    w("")

out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "src", "PipelineTables.inc")
with open(out, "w", newline="\n") as f:
    f.write("\n".join(lines))
print("wrote", out)
