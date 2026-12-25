"""Lists the functions of dwmapi.dll that no /src comment names (docs/plan.md, layer 8).

usage: python -I tools/check_coverage.py [-v]

Every re-implemented function carries its original address in a comment ("// 0x7FF70F61010 DwmIsCompositionEnabled").
This compares the addresses found in src/ with ../shared/dll/dwmapi/export/functions.json and prints the functions
without one, skipping what the compiler, the CRT and the import thunks provide (docs/Globals.md).
A line that also says "STUB (" (a placeholder for a later layer, docs/plan.md) does not count.
-v also prints the skipped functions.
"""
import json, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHARED = os.environ.get("UDWM_SHARED_DLL", os.path.join(os.path.dirname(ROOT), "shared", "dll"))
FUNCTIONS = os.path.join(SHARED, "dwmapi", "export", "functions.json")

# Compiler- and CRT-generated code, and the thunks to imports (Globals.md sections 1.1 and 7.3).
SKIP_PATTERNS = [
    r"`scalar deleting destructor'", r"`vector deleting destructor'", r"`eh vector",
    r"^_?_?security_", r"^__report_gsfailure", r"^__GSHandlerCheck", r"^__chkstk", r"^_?_?DllMainCRTStartup",
    r"^_CRT_INIT", r"^_initterm", r"^__?C_specific_handler", r"^_?_?local_unwind", r"^atexit", r"^_onexit",
    r"^__dllonexit", r"^_amsg_exit", r"^_XcptFilter", r"^__crt", r"^_?_?NLG_", r"^_?purecall", r"^__CppXcptFilter",
    r"^memset_0$", r"^memcpy_0$", r"^memmove_0$", r"^memcmp_0$", r"_0$", r"^j_", r"^nullsub_",
    r"^__GSHandler", r"^_RTC_", r"^__security_check_cookie", r"^__security_init_cookie", r"^_guard_",
    r"^unknown_libname", r"^_TlgWrite", r"^__raise_securityfailure",
    r"^_?_?GSHandler", r"^__C_specific", r"^_except_handler", r"^_FindPESection", r"^_IsNonwritableInCurrentImage",
    r"^_ValidateImageBase", r"^__DestructExceptionObject", r"^_IsExceptionObjectToBeDestroyed",
    r"^__crtCapturePreviousContext", r"^__crtUnhandledException", r"^__crtTerminateProcess", r"^pre_c_init$",
    r"^__delayLoadHelper2$", r"^__imp_load_", r"^__tailMerge_",     # /DELAYLOAD
    r"^\[thunk\]:.*`adjustor\{", r"`vector constructor iterator'",     # the compiler makes these for the same classes
    r"^WinMainCRTStartup$", r"^__mainCRTStartup$", r"^pre_cpp_init$", r"^_get_image_app_type$", r"^RtlpImageNtHeader$",
    r"^__CxxSetUnhandledExceptionFilter$", r"^__CxxUnhandledExceptionFilter", r"^_matherr$", r"^operator new\[\]",
    r"^operator delete\[\]", r"_dynamic_initializer_for_", r"_dynamic_atexit_destructor_for_",   # EXE startup, statics
]
SKIP = [re.compile(p) for p in SKIP_PATTERNS]

# Unnamed functions (sub_*) that the CRT or the compiler provides. Every other sub_* is real code and counts as missing
# (sub_7FF70F632C0 is the DisableInstrumentationBreaking check). DllMain and _DllMainStartup (the avalonutil entry point,
# which creates the process heap before the CRT starts) are ours: they are not skipped.
SKIP_EAS = {
    "7FF70F61A4C": "__DllMainCRTStartup (CRT: _CRT_INIT around DllMain)",
    "7FF70F61D48": "__onexitinit (CRT: malloc(0x100) for the atexit table)",
    "7FF70F61E60": "dynamic initializer of CDwmHwndData::s_cs (InitializeCriticalSection + atexit)",
    "7FF70F61E88": "dynamic initializer of g_PortClientWithData (CApiPortClient(0x13C) + atexit)",
    "7FF70F61EB0": "dynamic initializer of g_PortClient (CApiPortClient(0) + atexit)",
    "7FF70F61ED8": "dynamic initializer of CDwmHwndData::s_dwmHwndDataMap (RtlInitializeGenericTable + atexit)",
    "7FF70F64110": "atexit destructor of CDwmHwndData::s_dwmHwndDataMap (deletes every element)",
    "7FF70F64150": "atexit destructor of CDwmHwndData::s_cs (DeleteCriticalSection)",
    "7FF70F64164": "atexit destructor of g_PortClientWithData (~CApiPortClient)",
    "7FF70F64178": "atexit destructor of g_PortClient (~CApiPortClient)",
}


def imported_names():
    """The import thunks the binary calls through (jmp [__imp_X])."""
    names = set()
    path = os.path.join(SHARED, "dwmapi", "export", "imports.txt")
    for line in open(path, encoding="utf-8"):
        module_name = line.split(" @")[0]
        if "!" in module_name:
            names.add(module_name.split("!", 1)[1])
    return names


def addresses_in_src():
    found = set()
    pattern = re.compile(r"0x(7FF70F6[0-9A-Fa-f]{4})")
    for folder in ("src",):
        for dirpath, _dirs, files in os.walk(os.path.join(ROOT, folder)):
            for name in files:
                if name.endswith((".cpp", ".h")):
                    for line in open(os.path.join(dirpath, name), encoding="utf-8", errors="replace"):
                        if "STUB (" not in line:
                            found.update(m.upper() for m in pattern.findall(line))
    return found


def main():
    verbose = "-v" in sys.argv
    functions = json.load(open(FUNCTIONS, encoding="utf-8"))
    found = addresses_in_src()
    imports = imported_names()
    missing, skipped = [], []
    for f in functions:
        if f["ea"].upper() in found:
            continue
        name = f["demangled"] or f["name"]
        bare = re.sub(r"\(.*", "", name)
        if bare in imports or f["ea"].upper() in SKIP_EAS or any(p.search(name) or p.search(f["name"]) for p in SKIP):
            skipped.append(f)
        else:
            missing.append(f)
    covered = len(functions) - len(missing) - len(skipped)
    print("%d functions: %d named in /src, %d compiler/CRT/thunks, %d missing" %
          (len(functions), covered, len(skipped), len(missing)))
    for f in sorted(missing, key=lambda f: (f["class"], f["ea"])):
        print("  missing  %s  %-28s %s" % (f["ea"], f["class"], f["demangled"] or f["name"]))
    if verbose:
        for f in sorted(skipped, key=lambda f: f["ea"]):
            print("  skipped  %s  %s%s" % (f["ea"], f["demangled"] or f["name"],
                                           "  (%s)" % SKIP_EAS[f["ea"].upper()] if f["ea"].upper() in SKIP_EAS else ""))
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
