"""Lists the functions of dwmredir.dll that no /src comment names (docs/plan.md, layer 9).

usage: python -I tools/check_coverage.py [-v]

Every re-implemented function carries its original address in a comment ("// 0x7FF719811A0 Class::Method").
This compares the addresses found in src/ with ../shared/dll/dwmredir/export/functions.json and prints the functions
without one, skipping what the compiler, the CRT and the import thunks provide (docs/Globals.md).
A line that also says "STUB (" (a placeholder for a later layer, docs/plan.md) does not count.
-v also prints the skipped functions.
"""
import json, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHARED = os.environ.get("UDWM_SHARED_DLL", os.path.join(os.path.dirname(ROOT), "shared", "dll"))
FUNCTIONS = os.path.join(SHARED, "dwmredir", "export", "functions.json")

# Compiler- and CRT-generated code, and the thunks to imports (Globals.md sections 1.1 and 7.3).
SKIP_PATTERNS = [
    r"`scalar deleting destructor'", r"`vector deleting destructor'", r"`eh vector",
    r"^_?_?security_", r"^__report_gsfailure", r"^__GSHandlerCheck", r"^__chkstk", r"^_?_?DllMainCRTStartup",
    r"^_CRT_INIT", r"^_initterm", r"^__?C_specific_handler", r"^_?_?local_unwind", r"^atexit", r"^_onexit",
    r"^__dllonexit", r"^_amsg_exit", r"^_XcptFilter", r"^__crt", r"^_?_?NLG_", r"^_?purecall", r"^__CppXcptFilter",
    r"^memset_0$", r"^memcpy_0$", r"^memmove_0$", r"^memcmp_0$", r"_0$", r"^j_", r"^nullsub_", r"^sub_",
    r"^__GSHandler", r"^_RTC_", r"^__security_check_cookie", r"^__security_init_cookie", r"^_guard_",
    r"^unknown_libname", r"^_DllMainStartup$", r"^DllMain$", r"^_TlgWrite", r"^__raise_securityfailure",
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


def imported_names():
    """The import thunks the binary calls through (jmp [__imp_X])."""
    names = set()
    path = os.path.join(SHARED, "dwmredir", "export", "imports.txt")
    for line in open(path, encoding="utf-8"):
        module_name = line.split(" @")[0]
        if "!" in module_name:
            names.add(module_name.split("!", 1)[1])
    return names


def addresses_in_src():
    found = set()
    pattern = re.compile(r"0x(7FF719[0-9A-Fa-f]{5})")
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
        if bare in imports or any(p.search(name) or p.search(f["name"]) for p in SKIP):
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
            print("  skipped  %s  %s" % (f["ea"], f["demangled"] or f["name"]))
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
