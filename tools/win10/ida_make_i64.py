# IDAPython, run by make_i64.ps1 under idat64 -A: finish auto-analysis with the public PDB applied, report how
# well the PDB covered the binary, then exit (which saves the new database).
#
# Writes one line of JSON to the file named by OPENDWM_I64_REPORT:
#   {"file": ..., "functions": N, "named": N, "pdb": bool, "imagebase": "0x..."}
# "named" counts functions whose name is not an IDA default (sub_/nullsub_/j_), the evidence that symbols applied.
import json
import os

import ida_auto
import ida_funcs
import ida_loader
import ida_nalt
import ida_name
import ida_netnode
import idautils
import idc


def count_named():
    total = named = 0
    for ea in idautils.Functions():
        total += 1
        name = ida_funcs.get_func_name(ea) or ''
        if not name.startswith(('sub_', 'nullsub_', 'j_', 'unknown_libname')):
            named += 1
    return total, named


ida_auto.auto_wait()
total, named = count_named()

# The PDB plugin runs by itself at load time when _NT_SYMBOL_PATH is set. If it did not (no answer to its prompt,
# offline symbol server...), ask it once more explicitly, then wait for the reanalysis it triggers.
pdb_loaded = named > total // 4
if not pdb_loaded:
    ida_loader.load_and_run_plugin('pdb', 0)   # PDB_CC_USER: look up the PDB named in the debug directory
    ida_auto.auto_wait()
    total, named = count_named()
    pdb_loaded = named > total // 4

report = {
    'file': ida_nalt.get_root_filename(),
    'functions': total,
    'named': named,
    'pdb': pdb_loaded,
    'imagebase': hex(ida_nalt.get_imagebase()),
}
out = os.environ.get('OPENDWM_I64_REPORT')
if out:
    with open(out, 'w', encoding='utf-8') as f:
        f.write(json.dumps(report))
print('OPENDWM_I64', json.dumps(report))

idc.qexit(0)
