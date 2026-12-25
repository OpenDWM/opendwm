"""The DirectComposition command map (docs/dcomp-plan.md D0, docs/win10-19041-plan.md Q5).

usage: python -I tools/win10/dcompmap.py [--build 10240|19041] [ops|types|emit|all] [--markdown <file>]

From the IDA exports of a build's dwmcore and win32kbase (shared/dll/win10_<build>/<module>/export/), it reads:
  - dwmcore's dispatcher (10240: CComposition::ProcessCommandBatch; 19041: CComposition::ProcessMessage): per opcode,
    the size rule, the handle's resource type, the optional second handle's type (the DWORD at +8), the handler and its
    MILCMD_* struct where the PDB names one;
  - dwmcore's CResourceFactory::Create: resource type -> class;
  - win32kbase's marshalers: DirectComposition::C*Marshaler::GetType (and 19041's CreateInternalResource), and every
    function that writes a command into a batch (CBatch::EnsureBatchBuffer, then the item's size and opcode, read from
    the disassembly): opcode -> the kernel functions that emit it, with the item sizes they reserve;
  - Windows 7's numbering from our dwmcore/src/milcore.h (enum MILCMD, enum MIL_RESOURCE_TYPE), matched by name.
The Windows 7 column is a name match only: a hint for the decoder's table (DComp<build>.inl), never its source.
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BUILD = "10240"
W10 = os.path.join(ROOT, "shared", "dll", "win10_" + BUILD)
CORE = os.path.join(W10, "dwmcore", "export")
KBASE = os.path.join(W10, "win32kbase", "export")
MILCORE_H = os.path.join(ROOT, "dwmcore", "src", "milcore.h")


def set_build(build):
    global BUILD, W10, CORE, KBASE
    BUILD = str(build)
    W10 = os.path.join(ROOT, "shared", "dll", "win10_" + BUILD)
    CORE = os.path.join(W10, "dwmcore", "export")
    KBASE = os.path.join(W10, "win32kbase", "export")


# ---------------------------------------------------------------------------------------------------------------------
# Export files

def split_functions(path):
    """{demangled name: (ea, text)} of one export file (classes/*.c or disasm/*.asm)."""
    out = {}
    text = open(path, encoding="utf-8", errors="replace").read()
    for chunk in re.split(r"(?m)^(?:// |;; )==== ", text)[1:]:
        head = chunk.split("\n", 1)[0]
        ea, _, name = head.partition("  ")
        out.setdefault(name.strip(), (int(ea, 16), chunk))
    return out


def find_function(directory, cls_file, prefix, ext="c"):
    sub = "classes" if ext == "c" else "disasm"
    fns = split_functions(os.path.join(directory, sub, "%s.%s" % (cls_file, ext)))
    for name, v in fns.items():
        if name.startswith(prefix):
            return v
    raise SystemExit("%s not found in %s" % (prefix, cls_file))


def num(s):
    return int(s.rstrip("uLi"), 0)


# ---------------------------------------------------------------------------------------------------------------------
# dwmcore: the dispatcher

HELPERS = {"GetResource", "IsOfType", "Release", "AddRef", "MilInstrumentationCheckHR",
           "MilInstrumentationCheckHR_MaybeFailFast", "GetNextItemSafe",
           "DoStackCapture", "MilUnexpectedError", "NotifyOnChanged", "FailFastOnMalformedPacket"}
CALL = re.compile(r"\b((?:[A-Z]\w*::)+)(~?\w+)\(")
SIZE = re.compile(r"(?:\((?:_DWORD|unsigned int)\))?(?:v13|a4) (==|!=|<|>=|<=|>) (0x[0-9A-Fa-f]+|\d+)u?")
GETRES = re.compile(
    r"GetResource\(\w+, (?:"
    r"\*\(\((?:unsigned int|_DWORD) \*\)(\w+) \+ (\d)\)"
    r"|\*\((?:unsigned int|_DWORD) \*\)\((\w+) \+ (\d+)\)"
    r"|(\w+)"
    r"), (\d+)(?:u?LL)?\)")
ISOF = re.compile(r"IsOfType\([^;]*?, (\d+)(?:u?LL)?\)")
MILCMD = re.compile(r"\b(?:tag)?(MILCMD_\w+)")


def case_chunks(code):
    """[(opcode, text)] of the cases of the dispatcher's `switch ( v11 )` or `switch ( a2 )` statements (nested
    switches on other values are inside a case's text)."""
    lines = code.split("\n")
    depth = 0
    switch_depths = []      # brace depth of the body of each open top-level switch
    pending_switch = False
    cases = []
    cur = None
    for line in lines:
        s = line.strip()
        m = re.match(r"case (0x[0-9A-Fa-f]+|\d+)u?:", s)
        if m and switch_depths and depth == switch_depths[-1]:
            cur = [num(m.group(1)), []]
            cases.append(cur)
            continue
        if s == "default:" and switch_depths and depth == switch_depths[-1]:
            cur = None
            continue
        if cur is not None:
            cur[1].append(line)
        if re.match(r"switch \( (?:v11|a2) \)", s):
            pending_switch = True
        for ch in s:
            if ch == "{":
                depth += 1
                if pending_switch:
                    switch_depths.append(depth)
                    pending_switch = False
            elif ch == "}":
                if switch_depths and depth == switch_depths[-1]:
                    switch_depths.pop()
                    cur = None
                depth -= 1
    return [(op, "\n".join(t)) for op, t in cases]


def var_types(code):
    """{variable: MILCMD_* type} from the function's declarations."""
    out = {}
    for m in re.finditer(r"(?m)^\s+(?:const )?struct (?:tag)?(MILCMD_\w+) \*(v\d+);", code):
        out[m.group(2)] = m.group(1)
    return out


def size_rule(text):
    for op, n in SIZE.findall(text):
        n = num(n)
        if op in ("==", "!="):
            return "= %d" % n
        if op == "<":
            return ">= %d" % n
        if op == ">=":
            return ">= %d" % n
    return "?"


def dispatcher():
    fns = split_functions(os.path.join(CORE, "classes", "CComposition.c"))
    ea = code = None
    for prefix in ("CComposition::ProcessMessage(", "CComposition::ProcessCommandBatch("):
        for name, v in fns.items():
            if name.startswith(prefix):
                ea, code = v
                break
        if code is not None:
            break
    if code is None:
        raise SystemExit("dispatcher not found in CComposition.c")
    vtypes = var_types(code)
    noise = {"MILCMD_ANIMATION_SETPAUSED"}     # 10240's declared type of the command pointer itself (v12, v601)
    ops = {}
    for op, text in case_chunks(code):
        handle_type, opt_type = None, None
        for var, word, var3, byteoff, var2, t in GETRES.findall(text):
            is_h1 = (word == "1") or (byteoff == "4")
            if is_h1 and handle_type is None:
                handle_type = int(t)
            elif not is_h1 and opt_type is None:
                opt_type = int(t)
        if handle_type is None:
            m = ISOF.search(text)
            if m:
                handle_type = int(m.group(1))
        handler = None
        for cls, meth in CALL.findall(text):
            if meth in HELPERS or meth.startswith("Template_"):
                continue
            handler = cls + meth
            break
        # 19041 casts (const struct tagMILCMD_ANIMATION_SETPAUSED *)a3 explicitly, so don't drop it if the handler matches.
        names = [n for n in MILCMD.findall(text) if n not in noise or (handler and "SetPaused" in handler)]
        for v in re.findall(r"\bv\d+\b", text):
            if v in vtypes and vtypes[v] not in noise:
                names.append(vtypes[v])
        ops[op] = dict(size=size_rule(text), type=handle_type, opt=opt_type, handler=handler,
                       milcmd=names[0] if names else None)
    return ops, ea


# ---------------------------------------------------------------------------------------------------------------------
# dwmcore: resource types

def parse_asm(text):
    """(instructions sorted by address [(ea, mnemonic, operands, comment)], {label: ea})."""
    ins, labels, pending = [], {}, []
    for line in text.split("\n"):
        m = re.match(r"^(\w+):\s*(?:;.*)?$", line)
        if m:
            pending.append(m.group(1))
            continue
        m = re.match(r"\s+([0-9A-F]{6,})\s+(\w+)\s*([^;]*?)\s*(?:;\s*(.*))?$", line)
        if not m:
            continue
        ea = int(m.group(1), 16)
        for lab in pending:
            labels[lab] = ea
        pending = []
        ins.append((ea, m.group(2), m.group(3), m.group(4) or ""))
    ins.sort()
    return ins, labels


def walk_compare_tree(ins, labels, reg, extract_fn, lo_init=0):
    """Walk a compiler-emitted compare/subtract binary-search tree on `reg` (e.g. r8d or edx).
    Tracks register immediates (including `lea` arithmetic like 19041's `lea edi, [r15+68h]`) and both signed
    (`jg`/`jle`) and unsigned (`ja`/`jbe`) branches."""
    reg64 = SUBREG.get(reg, reg)
    index = {e: i for i, (e, _, _, _) in enumerate(ins)}
    out = {}
    seen = set()
    stack = [(0, lo_init, (1 << 31) - 1, 0, None, ())]
    while stack:
        i, lo, hi, off, cmpv, regs_t = stack.pop()
        regs = dict(regs_t)
        while i < len(ins):
            state = (i, lo, hi, off, cmpv, tuple(sorted(regs.items())))
            if state in seen:
                break
            seen.add(state)
            if lo == hi:
                val = extract_fn(ins, index, labels, i)
                if val and lo not in out:
                    out[lo] = val
                break
            e, mn, ops, cmt = ins[i]
            o = [x.strip() for x in ops.split(",")]
            d64 = SUBREG.get(o[0]) if o else None
            if mn == "mov" and len(o) == 2 and d64 and d64 != reg64:
                s64 = SUBREG.get(o[1])
                v = regs.get(s64) if s64 in regs else try_imm(o[1])
                if v is not None:
                    regs[d64] = v
                else:
                    regs.pop(d64, None)
            elif mn == "lea" and len(o) == 2 and d64 and d64 != reg64:
                m = re.match(r"\[(\w+)([+-])([0-9A-Fa-f]+h?)\]$", o[1])
                if m and SUBREG.get(m.group(1)) in regs:
                    k = try_imm(m.group(3))
                    if k is not None:
                        regs[d64] = regs[SUBREG[m.group(1)]] + (k if m.group(2) == "+" else -k)
                    else:
                        regs.pop(d64, None)
                else:
                    regs.pop(d64, None)
            elif mn == "xor" and len(o) == 2 and o[0] == o[1] and d64 and d64 != reg64:
                regs[d64] = 0
            elif mn == "cmp" and len(o) == 2 and o[0] == reg:
                s64 = SUBREG.get(o[1])
                v = regs.get(s64) if s64 in regs else try_imm(o[1])
                if v is not None:
                    cmpv = v + off
            elif mn == "sub" and len(o) == 2 and o[0] == reg:
                s64 = SUBREG.get(o[1])
                v = regs.get(s64) if s64 in regs else try_imm(o[1])
                if v is not None:
                    cmpv = v + off
                    off += v
            elif mn == "dec" and len(o) == 1 and o[0] == reg:
                cmpv = 1 + off
                off += 1
            elif mn == "test" and len(o) == 2 and o[0] == reg and o[1] == reg:
                cmpv = off
            elif mn in ("jz", "jnz", "jg", "jle", "ja", "jbe") and cmpv is not None:
                tgt = index[labels[o[0].split()[-1]]]
                eq = (cmpv, cmpv)
                ne = (lo + (lo == cmpv), hi - (hi == cmpv))
                gt = (max(lo, cmpv + 1), hi)
                le = (lo, min(hi, cmpv))
                taken, fall = {"jz": (eq, ne), "jnz": (ne, eq),
                               "jg": (gt, le), "jle": (le, gt),
                               "ja": (gt, le), "jbe": (le, gt)}[mn]
                if taken[0] <= taken[1]:
                    stack.append((tgt, taken[0], taken[1], off, cmpv, tuple(sorted(regs.items()))))
                lo, hi = fall
                if lo > hi:
                    break
            elif mn == "jmp":
                lab = o[0].split()[-1]
                if lab not in labels:
                    break
                i = index[labels[lab]]
                continue
            elif mn == "retn":
                break
            elif mn == "call":
                for r in ("rax", "rcx", "rdx", "r8", "r9", "r10", "r11"):
                    regs.pop(r, None)
            i += 1
    return out


def factory():
    """{type: class} from CResourceFactory::Create."""
    ea, text = find_function(CORE, "CResourceFactory", "CResourceFactory::Create", "asm")
    ins, labels = parse_asm(text)
    return walk_compare_tree(ins, labels, "r8d", branch_class, lo_init=0)


def branch_class(ins, index, labels, i):
    """The first vftable stored after the branch's last constructor call names the class (a derived class stores its
    vftable after its base's constructor; a member's vftable follows its owner's, CRgnGeometry's CRegionShape);
    without one, that constructor does."""
    ctor = vft = None
    for _ in range(80):
        if i >= len(ins):
            break
        e, mn, ops, cmt = ins[i]
        m = re.match(r"(.+?)::\1\(", cmt)
        if mn == "call" and m:
            ctor, vft = m.group(1), None
        m = re.match(r"const (.+?)::`vftable'", cmt)
        if m and not vft:
            vft = m.group(1)
        if mn == "jmp":
            if vft or ctor:
                break
            lab = ops.split()[-1]
            if lab not in labels:
                break
            i = index[labels[lab]]
            continue
        if mn == "retn":
            break
        i += 1
    return vft or ctor


def try_imm(s):
    s = s.split()[0]
    try:
        return int(s[:-1], 16) if s.endswith("h") else int(s)
    except ValueError:
        return None


def imm(s):
    v = try_imm(s)
    if v is None:
        raise ValueError(s)
    return v


# ---------------------------------------------------------------------------------------------------------------------
# win32kbase: marshalers and emitters

def branch_marshaler(ins, index, labels, i):
    """Extract the DirectComposition::C*Marshaler class name from a CreateInternalResource branch."""
    ctor = vft = None
    for _ in range(80):
        if i >= len(ins):
            break
        e, mn, ops, cmt = ins[i]
        m = re.search(r"DirectComposition::(\w+Marshaler)::\1\(", cmt)
        if mn == "call" and m:
            ctor, vft = m.group(1), None
        m = re.search(r"const DirectComposition::(\w+Marshaler)::`vftable'", cmt)
        if m and not vft:
            vft = m.group(1)
        if mn == "jmp":
            if vft or ctor:
                break
            lab = ops.split()[-1]
            if lab not in labels:
                break
            i = index[labels[lab]]
            continue
        if mn == "retn":
            break
        i += 1
    return vft or ctor


def marshaler_types():
    out = {}
    for path in glob.glob(os.path.join(KBASE, "classes", "DirectComposition__*.c")):
        for name, (ea, text) in split_functions(path).items():
            m = re.match(r"DirectComposition::(\w+Marshaler)::GetType\(void\)", name)
            if m:
                r = re.search(r"return (\d+)(?:u?LL)?;", text)
                if r:
                    out.setdefault(int(r.group(1)), []).append(m.group(1))
    # 19041 stores ResTypeID in CResourceMarshaler+40 and instantiates marshalers in CreateInternalResource(edx).
    app_asm = os.path.join(KBASE, "disasm", "DirectComposition__CApplicationChannel.asm")
    if os.path.exists(app_asm):
        fns = split_functions(app_asm)
        for name, (ea, text) in fns.items():
            if name.startswith("DirectComposition::CApplicationChannel::CreateInternalResource("):
                ins, labels = parse_asm(text)
                for t, cls in walk_compare_tree(ins, labels, "edx", branch_marshaler, lo_init=0).items():
                    if cls not in out.get(t, ()):
                        out.setdefault(t, []).append(cls)
                break
    return out


REG64 = ["rax", "rbx", "rcx", "rdx", "rsi", "rdi", "rbp", "rsp", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15"]
SUBREG = {}
for _r in REG64:
    if _r.startswith("r") and _r[1:].isdigit():
        for _s in (_r, _r + "d", _r + "w", _r + "b"):
            SUBREG[_s] = _r
    else:
        _b = _r[1:]
        for _s in (_r, "e" + _b, _b):
            SUBREG[_s] = _r
SUBREG.update({"al": "rax", "bl": "rbx", "cl": "rcx", "dl": "rdx", "sil": "rsi", "dil": "rdi"})


def emitters():
    """{opcode: {(function, item size)}} from win32kbase's disassembly.

    After each call to CBatch::EnsureBatchBuffer, the buffer pointer is loaded from the out parameter; a small register
    tracker follows it (mov, lea +k) and records the dword stored at buffer+0 (the item size) and buffer+4 (the
    opcode), immediate or through a register holding a constant."""
    out = {}
    for path in glob.glob(os.path.join(KBASE, "disasm", "DirectComposition__*.asm")):
        for name, (ea, text) in split_functions(path).items():
            if name.startswith("DirectComposition::CBatch::"):
                continue
            if "EnsureBatchBuffer" in text:
                found = scan_emits(text)
            else:
                # A command written into a buffer the caller reserved: the function's `void *` parameter
                # (e.g. CVisualMarshaler::ProcessFirstPendingRemove, called per pending remove).
                params = [p.strip() for p in name[name.find("(") + 1:name.rfind(")")].split(",")]
                if "void *" not in params or params.index("void *") > 2:
                    continue
                reg = ["rcx", "rdx", "r8", "r9"][params.index("void *") + 1]
                found = [(s, op) for s, op in scan_emits(text, reg) if 0 < op <= 0x400]
            for size, op in found:
                out.setdefault(op, set()).add((name.split("(")[0].replace("DirectComposition::", ""), size))
    # The tracker loses the buffer pointer in some functions (one kept in a register that a zeroing instruction names
    # too); their pseudocode shows the same stores.
    for path in glob.glob(os.path.join(KBASE, "classes", "DirectComposition__*.c")):
        for name, (ea, text) in split_functions(path).items():
            if name.startswith("DirectComposition::CBatch::") or "EnsureBatchBuffer" not in text:
                continue
            fn = name.split("(")[0].replace("DirectComposition::", "")
            for m in re.finditer(r"\*\(\(_DWORD \*\)(v\d+) \+ 1\) = (v?\d+);", text):
                before = text[text.rfind("EnsureBatchBuffer(", 0, m.start()):m.start()]
                size = re.findall(r"\*\(_DWORD \*\)v\d+ = (\d+);", before)
                size = int(size[-1]) if size and "EnsureBatchBuffer" in before else None
                value = m.group(2)
                ops = re.findall(r"\b%s = (\d+);" % value, before) if value[0] == "v" else [value]
                for op in (int(o) for o in ops):
                    if 0 < op <= 0x400 and not any(f == fn for f, _ in out.get(op, ())):
                        out.setdefault(op, set()).add((fn, size))
    return out


def scan_emits(text, buffer_reg=None):
    res = []
    consts = {}         # reg -> constant
    ptr = {buffer_reg: 0} if buffer_reg else {}     # reg -> offset into the current buffer
    outslot = None      # the [rsp+...] operand passed as the out parameter
    stack_out = None
    seen = bool(buffer_reg)
    item = {}
    r11_entry = False   # r11 holds the entry rsp (`mov r11, rsp`), so [r11+k] is IDA's arg_(k-8)
    for line in text.split("\n"):
        m = re.match(r"\s+[0-9A-F]+\s+(\w+)\s+(.*?)\s*(?:;.*)?$", line)
        if not m:
            continue
        ins, ops = m.group(1), [o.strip() for o in re.split(r",(?![^\[]*\])", m.group(2))]
        if ins == "mov" and len(ops) == 2 and ops[0] == "r11":
            r11_entry = ops[1] == "rsp"
        if ins == "lea" and len(ops) == 2 and SUBREG.get(ops[0]) == "r8" and "rsp" in ops[1]:
            outslot = ops[1]
        elif ins == "lea" and len(ops) == 2 and SUBREG.get(ops[0]) == "r8" and r11_entry:
            # e.g. CBaseExpressionMarshaler::EmitSetTarget (0x1C00D82FC): lea r8, [r11+8], later mov rax, [rsp+28h+arg_0]
            mm = re.match(r"\[r11\+([0-9A-F]+)(h?)\]$", ops[1])
            if mm:
                outslot = "arg_%X" % (int(mm.group(1), 16 if mm.group(2) else 10) - 8)
        if ins == "call":
            if "EnsureBatchBuffer" in ops[0]:
                if item:
                    res.append(item)
                item = {}
                stack_out = outslot
                ptr = {}
                seen = True
            consts = {k: v for k, v in consts.items() if k in ("rbx", "rsi", "rdi", "rbp", "r12", "r13", "r14", "r15")}
            ptr = {k: v for k, v in ptr.items() if k in ("rbx", "rsi", "rdi", "rbp", "r12", "r13", "r14", "r15")}
            continue
        if len(ops) != 2:
            continue
        dst, src = ops
        d = SUBREG.get(dst)
        if ins == "mov" and d:
            if stack_out and (src.replace("qword ptr ", "") == stack_out.replace("qword ptr ", "") or
                              stack_out.startswith("arg_") and re.search(r"\+%s\]$" % stack_out, src)):
                ptr[d] = 0
                consts.pop(d, None)
                continue
            s = SUBREG.get(src)
            if s in ptr:
                ptr[d] = ptr[s]
            else:
                ptr.pop(d, None)
            if s in consts:
                consts[d] = consts[s]
            elif re.match(r"^-?[0-9A-F]+h?$", src):
                consts[d] = int(src.rstrip("h"), 16) if src.endswith("h") else int(src)
            else:
                consts.pop(d, None)
            continue
        if ins == "lea" and d:
            mm = re.match(r"\[(\w+)\+([0-9A-F]+)h?\]$", src)
            if mm and SUBREG.get(mm.group(1)) in ptr:
                k = mm.group(2)
                ptr[d] = ptr[SUBREG[mm.group(1)]] + (int(k, 16) if src.endswith("h]") else int(k))
            else:
                ptr.pop(d, None)
            if mm and SUBREG.get(mm.group(1)) in consts:
                k = mm.group(2)
                consts[d] = consts[SUBREG[mm.group(1)]] + (int(k, 16) if src.endswith("h]") else int(k))
            else:
                consts.pop(d, None)
            continue
        if ins == "mov" and dst.startswith(("dword ptr [", "[")) and seen:
            mm = re.match(r"(?:dword ptr )?\[(\w+)(?:\+([0-9A-F]+)h?)?\]$", dst)
            if not mm or SUBREG.get(mm.group(1)) not in ptr:
                continue
            k = mm.group(2)
            off = ptr[SUBREG[mm.group(1)]] + ((int(k, 16) if dst.endswith("h]") else int(k)) if k else 0)
            if src in SUBREG and SUBREG[src] in consts:
                v = consts[SUBREG[src]]
            elif re.match(r"^-?[0-9A-F]+h?$", src):
                v = int(src.rstrip("h"), 16) if src.endswith("h") else int(src)
            else:
                continue
            if off in (0, 4) and (dst.startswith("dword") or src in SUBREG and src.startswith("e")):
                if off == 4 and v == 0:
                    continue
                item.setdefault(off, v)
        elif d and ins not in ("test", "cmp", "bt", "push"):
            consts.pop(d, None)
            ptr.pop(d, None)
    if item:
        res.append(item)
    return [(it.get(0), it[4]) for it in res if 4 in it]


# ---------------------------------------------------------------------------------------------------------------------
# Windows 7's numbering (our dwmcore/src/milcore.h)

def win7_names():
    text = open(MILCORE_H, encoding="utf-8").read()
    ops = {}
    body = re.search(r"enum MILCMD\s*\{(.*?)\};", text, re.S).group(1)
    for m in re.finditer(r"MilCmd(\w+)\s*=\s*(0x[0-9A-Fa-f]+|\d+)", body):
        ops[int(m.group(2), 0)] = m.group(1)
    types = {}
    body = re.search(r"enum MIL_RESOURCE_TYPE\s*\{(.*?)\};", text, re.S).group(1)
    for m in re.finditer(r"TYPE_(\w+)\s*=\s*(0x[0-9A-Fa-f]+|\d+),?\s*(?://\s*(.*))?", body):
        types[int(m.group(2), 0)] = (m.group(1), (m.group(3) or "").strip())
    return ops, types


def key(s):
    return re.sub(r"[^A-Z0-9]", "", s.upper())


def class_key(cls):
    """CMilTranslateTransformDuce, CSlaveHWndRenderTarget, CTranslateTransform -> TRANSLATETRANSFORM, ...;
    TValueResource<double,MILCMD_DOUBLERESOURCE,41> -> DOUBLERESOURCE."""
    m = re.search(r"MILCMD_(\w+)", cls)
    if m:
        return key(m.group(1))
    cls = re.sub(r"^C(?:Mil)?(?:Slave)?", "", cls)
    return key(re.sub(r"Duce$", "", cls))


# ---------------------------------------------------------------------------------------------------------------------
# The table

def table():
    import json
    sigs = {}
    for f in json.load(open(os.path.join(CORE, "functions.json"), encoding="utf-8")):
        sigs.setdefault(f["demangled"].split("(")[0], f["demangled"])
    ops, disp_ea = dispatcher()
    classes = factory()
    marshalers = marshaler_types()
    emits = emitters()
    w7ops, w7types = win7_names()
    w7op_by_key = {key(n): op for op, n in w7ops.items()}
    w7type_by_key = {}
    for t, (n, cmt) in w7types.items():
        w7type_by_key.setdefault(key(n), t)
        m = re.match(r"(C\w+)", cmt)
        if m:
            w7type_by_key.setdefault(class_key(m.group(1)), t)
    concrete = set(classes.values())
    for op, d in ops.items():
        owner = classes.get(d["type"])
        if d["handler"] and owner and d["handler"].split("::")[-2] in concrete - {owner}:
            # COMDAT folding: the handler is another class's identical body (0xDC hue rotation runs under
            # CSaturationEffect's name); its PDB struct name is that class's too.
            d["handler"] += " (folded)"
            d["name"] = "~" + class_key(owner)
        elif not d["milcmd"] and d["handler"]:
            m = re.search(r"\b(MILCMD_\w+)", sigs.get(d["handler"], ""))
            if m:
                d["milcmd"] = m.group(1)
        if d.get("name"):
            name = d["name"]
        elif d["milcmd"]:
            name = d["milcmd"][len("MILCMD_"):]
        elif d["handler"]:
            cls, meth = d["handler"].split("::")[-2:]
            if cls == "CComposition" or d["type"] is None:
                name = key(meth)
            else:
                owner = classes.get(d["type"], cls)
                name = class_key(owner) + "_" + key(re.sub(r"^Process", "", meth))
            name = "~" + name                   # derived from the handler, not a PDB struct name
        elif owner and "MILCMD_" in owner:
            name = re.search(r"MILCMD_(\w+)", owner).group(1)     # a value resource's update, handled inline
        else:
            # An inline handler: named after a kernel emitter (CAnimationMarshaler::EmitBeginTime ->
            # ~ANIMATION_BEGINTIME) unless it only has the generic ones.
            name = None
            for fn, _ in sorted(emits.get(op, ())):
                cls, meth = fn.split("::")[-2:]
                meth = re.sub(r"^Emit", "", meth)
                if meth not in ("UpdateCommands", "Data"):
                    name = "~%s_%s" % (key(re.sub(r"Marshaler$", "", cls)[1:]), key(meth))
                    break
        d["name"] = name
        k = key((name or "").lstrip("~"))
        if k.endswith("UPDATE") and k[:-6] in w7op_by_key:
            k = k[:-6]
        d["w7"] = w7op_by_key.get(k)
        d["emit"] = sorted(emits.get(op, ()))
    types = {}
    for t in sorted(set(classes) | set(marshalers)):
        cls = classes.get(t)
        types[t] = dict(cls=cls, marshalers=marshalers.get(t, []),
                        w7=w7type_by_key.get(class_key(cls)) if cls else None)
    return ops, types, w7ops, w7types, disp_ea


def fmt_size(d):
    return d["size"].replace(">=", "&ge;")


def fmt_type(t, types):
    if t is None:
        return "-"
    c = types.get(t, {}).get("cls")
    if c and "MILCMD_" in c:
        return "%d value" % t
    return "%d %s" % (t, c[1:] if c else "(abstract)")


def markdown(path):
    ops, types, w7ops, w7types, disp_ea = table()
    emitted = {op for op, d in ops.items() if d["emit"]}
    out = []
    w = out.append
    w("# DirectComposition command map: build %s" % BUILD)
    w("")
    cmd_build = (" --build %s" % BUILD) if BUILD != "10240" else ""
    w("Generated by `python -I tools/win10/dcompmap.py%s --markdown %s` from the IDA exports of %s's" % (
        cmd_build, path.replace("\\", "/"), BUILD))
    w("dwmcore and win32kbase (`shared/dll/win10_%s/<module>/export/`) and our `dwmcore/src/milcore.h`. Do not edit" % BUILD)
    w("it by hand.")
    w("")
    w("- **Op**: %s's opcode. **Name**: the MILCMD struct the PDB gives the handler; `~NAME` is derived from the" % BUILD)
    w("  handler and the handle's class where no struct is named. **Size**: the command size dwmcore's dispatcher")
    w("  (dwmcore `0x%X`) checks, opcode and handle included, item size excluded; `&ge;` is a fixed part and a blob." % disp_ea)
    w("- **Handle**: the resource type of the handle at +4 (`CResourceTable::GetResource`), with the class")
    w("  `CResourceFactory::Create` makes for it; abstract types are checked through `IsOfType` only. **+8**: the type of")
    w("  the optional handle at +8.")
    w("- **Kernel**: the win32kbase functions that write the command into a batch, with the item size they write")
    w("  (command size + 4; `?` when computed). An empty cell: no kernel emitter was found, so only the DWM's own")
    w("  channels send it (to confirm by the census).")
    w("- **Windows 7**: the opcode of the same name in our `milcore.h` (`enum MILCMD`). A name match is a hint for")
    w("  `DComp%s.inl`, not a mapping: payload layouts differ (`VISUAL_SETOFFSET` has a z on Win10)." % BUILD)
    w("")
    w("Totals: %d opcodes handled (%d to 0x%03X),"
      % (len(ops), min(ops), max(ops)))
    w("%d of them emitted by the kernel; %d resource types created by dwmcore's factory, %d with a kernel marshaler."
      % (len(emitted), sum(1 for t in types.values() if t["cls"]), sum(1 for t in types.values() if t["marshalers"])))
    w("")
    w("## Opcodes")
    w("")
    w("| Op | Name | Size | Handle | +8 | Handler | Kernel | Windows 7 |")
    w("|---|---|---|---|---|---|---|---|")
    for op, d in sorted(ops.items()):
        em = "<br>".join("`%s` %s" % (fn, s if s else "?") for fn, s in d["emit"])
        w7 = "0x%02X %s" % (d["w7"], w7ops[d["w7"]]) if d["w7"] is not None else ""
        w("| 0x%02X | %s | %s | %s | %s | %s | %s | %s |" % (
            op, ("`%s`" % d["name"]) if d["name"] else "", fmt_size(d), fmt_type(d["type"], types),
            fmt_type(d["opt"], types), ("`%s`" % d["handler"]) if d["handler"] else "(inline)", em, w7))
    w("")
    w("## Resource types")
    w("")
    w("| Type | dwmcore class | Kernel marshaler | Windows 7 |")
    w("|---|---|---|---|")
    for t, d in sorted(types.items()):
        w7 = "0x%02X %s" % (d["w7"], w7types[d["w7"]][0]) if d["w7"] is not None else ""
        w("| %d (0x%02X) | %s | %s | %s |" % (t, t, ("`%s`" % d["cls"]) if d["cls"] else "(none)",
                                            ", ".join("`%s`" % m for m in d["marshalers"]), w7))
    w("")
    open(path, "w", encoding="utf-8", newline="\n").write("\n".join(out))


if __name__ == "__main__":
    argv = sys.argv[1:]
    if "--build" in argv:
        idx = argv.index("--build")
        set_build(argv[idx + 1])
        del argv[idx:idx + 2]
    if "--markdown" in argv:
        idx = argv.index("--markdown")
        markdown(argv[idx + 1])
        sys.exit(0)
    what = argv[0] if argv else "ops"
    if what == "ops":
        ops, types, w7ops, _, _ = table()
        for op, d in sorted(ops.items()):
            print("0x%03X %-8s %-4s %-4s %-44s %-36s %s %s" % (
                op, d["size"], d["type"], d["opt"], d["handler"], d["name"],
                ("0x%02X %s" % (d["w7"], w7ops[d["w7"]])) if d["w7"] is not None else "-",
                ",".join("%s/%s" % e for e in d["emit"])))
    elif what == "types":
        ops, types, _, w7types, _ = table()
        for t, d in sorted(types.items()):
            print("%3d 0x%02X %-36s %-40s %s" % (t, t, d["cls"], ",".join(d["marshalers"]),
                                                ("0x%02X %s" % (d["w7"], w7types[d["w7"]][0])) if d["w7"] else "-"))
    elif what == "emit":
        for op, s in sorted(emitters().items()):
            print("0x%03X %s" % (op, sorted(s)))
