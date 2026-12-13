#!/usr/bin/env python3
"""Generate V2 adapters and reverse-marshalling callback trampolines.

Each marshalled function must have one callback argument; its other arguments
must be scalars. The adapter calls a separately linked library implementation
with a typed trampoline. That trampoline copies library buffers into the source
cage's destination arena, invokes the callback proxy, and copies results back.
Allocation/copy failures are recorded for the outer adapter to report through
GRATE_ERR, or a trap when the outer function has no result.

Callback contracts use the marshal-infer JSON vocabulary documented in CONFIG.md.
Supported callbacks have during_call lifetime, same_thread_only reentry, scalar
or void results, and scalar or pointer parameters. Pointer extents are constant
byte counts or int32 sibling arguments. Extents reuse gen_grate's checked emitter.

Calls must be non-concurrent and pointer regions non-overlapping. Generated
call state is shared, and pointer aliasing is neither preserved nor detected.

Usage:
  gen_callback_adapter.py <spec>.json --lib-name xerbla_like \
      --out xerbla_like_v2_grate.c
"""
import argparse
import os
import sys
import json

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_grate import Emitter  # noqa: E402
from gen_v2_adapter import (  # noqa: E402
    MANIFEST_VERSION_EXPORT, DEFAULT_MANIFEST_VERSION, V2_SIG_CHAR,
    wasm_scalar_ctype, _v2_scalar_shape_confirmed,
)

CB_SCALAR_CTYPE = {
    "int32": "int32_t", "int64": "int64_t", "float32": "float", "float64": "double",
}
CB_SCALAR_SIGCHAR = {"int32": "i", "int64": "l", "float32": "f", "float64": "d"}
DIR_COPIES_IN = {"in", "inout"}
DIR_COPIES_OUT = {"out", "inout"}

LIND_V2_GRATE_ERR = "((int32_t)(-0x1FFF0003))"
LIND_COPY_FAILED = "((int32_t)0xE0010001)"


def _err(msg):
    print(f"[gen_callback_adapter] ERROR: {msg}", file=sys.stderr)
    sys.exit(1)


def find_callback_arg(fn):
    """Find the single callback argument and validate the other scalar arguments."""
    args = fn.get("args", [])
    cb_indices = [i for i, a in enumerate(args) if a.get("kind") == "callback"]
    if len(cb_indices) != 1:
        _err(f"{fn['name']}: expected exactly one callback-kind argument, found {len(cb_indices)}")
    idx = cb_indices[0]
    for i, a in enumerate(args):
        if i == idx:
            continue
        if a.get("kind", "scalar") != "scalar" or not _v2_scalar_shape_confirmed(a):
            _err(f"{fn['name']}: arg{i} is not a confirmed ordinary scalar "
                 f"(this generator only supports scalar outer arguments alongside "
                 f"the callback argument)")
    return idx, args[idx]


def check_callback_contract(fn_name, cb):
    if cb.get("lifetime") != "during_call":
        _err(f"{fn_name}: callback lifetime {cb.get('lifetime')!r} is not supported -- "
             f"only \"during_call\"")
    if cb.get("reentry_policy") != "same_thread_only":
        _err(f"{fn_name}: callback reentry_policy {cb.get('reentry_policy')!r} is not "
             f"supported -- only \"same_thread_only\"")
    ret = cb.get("ret", {"kind": "void"})
    if ret.get("kind") not in ("void", "scalar"):
        _err(f"{fn_name}: callback return kind {ret.get('kind')!r} is not supported "
             f"(void/scalar only -- function_pointer results are unimplemented)")
    if ret.get("kind") == "scalar" and ret.get("scalar_type") not in CB_SCALAR_CTYPE:
        _err(f"{fn_name}: callback return scalar_type {ret.get('scalar_type')!r} unrecognized")
    for i, p in enumerate(cb.get("params", [])):
        if p.get("kind") == "scalar":
            if p.get("scalar_type") not in CB_SCALAR_CTYPE:
                _err(f"{fn_name}: callback param{i} scalar_type {p.get('scalar_type')!r} unrecognized")
        elif p.get("kind") == "ptr":
            if p.get("dir") not in ("in", "out", "inout"):
                _err(f"{fn_name}: callback param{i} has unrecognized dir {p.get('dir')!r}")
            sk = p.get("size_kind")
            if sk == "const":
                if not isinstance(p.get("const_size"), int) or p["const_size"] <= 0:
                    _err(f"{fn_name}: callback param{i} has invalid const_size")
            elif sk == "from_arg":
                sib = p.get("size_arg_index")
                params = cb.get("params", [])
                if (not isinstance(sib, int) or sib < 0 or sib >= len(params)
                        or params[sib].get("kind") != "scalar"
                        or params[sib].get("scalar_type") != "int32"):
                    _err(f"{fn_name}: callback param{i}'s from_arg size_arg_index {sib!r} "
                         f"does not name an int32 scalar sibling param")
            else:
                _err(f"{fn_name}: callback param{i} has size_kind {sk!r}, not yet "
                     f"supported by this generator (const/from_arg only)")
        else:
            _err(f"{fn_name}: callback param{i} has unrecognized kind {p.get('kind')!r}")


class CallbackAdapterEmitter(Emitter):
    def emit_callback_adapter(self, fn, manifest_version):
        """Return C declarations, export name, outer ABI types and callback spec."""
        name = fn["name"]
        args = fn.get("args", [])
        cb_idx, cb = find_callback_arg(fn)
        check_callback_contract(name, cb)
        cb_params = cb.get("params", [])
        cb_ret = cb.get("ret", {"kind": "void"})
        nullable = bool(cb.get("nullable", False))
        export_name = f"__lind_v2_adapter_{name}"

        # The dispatcher supplies callbacks as i32 proxy table indices.
        outer_ctypes = []
        for i, a in enumerate(args):
            outer_ctypes.append("int32_t" if i == cb_idx else wasm_scalar_ctype(a))
        ret = fn.get("ret", {"kind": "void"})
        ret_kind = ret.get("kind", "void")
        outer_ret_ctype = None if ret_kind == "void" else wasm_scalar_ctype(ret)

        # The library receives a typed function pointer in the callback slot.
        cb_param_ctypes = [
            "void *" if p["kind"] == "ptr" else CB_SCALAR_CTYPE[p["scalar_type"]]
            for p in cb_params
        ]
        cb_ret_ctype = "void" if cb_ret["kind"] == "void" else CB_SCALAR_CTYPE[cb_ret["scalar_type"]]
        cb_params_decl = ", ".join(cb_param_ctypes) or "void"
        cb_ptr_ctype = f"{cb_ret_ctype} (*)({cb_params_decl})"

        real_extern_ctypes = []
        for i, ct in enumerate(outer_ctypes):
            real_extern_ctypes.append(cb_ptr_ctype if i == cb_idx else
                                       ("void *" if ct == "uint32_t" else ct))
        real_ret_ctype = outer_ret_ctype if outer_ret_ctype else "void"
        extern_decl = (f"extern {real_ret_ctype} {name}"
                        f"({', '.join(real_extern_ctypes) if real_extern_ctypes else 'void'});")

        lines = [extern_decl, ""]

        # The callback ABI has no context parameter. Shared state requires
        # non-concurrent calls; the host guard rejects same-thread grate reentry.
        g_source_cage = f"g_{name}_source_cage"
        g_grate_cage = f"g_{name}_grate_cage"
        g_raw_cb = f"g_{name}_raw_cb"
        g_failed = f"g_{name}_marshal_failed"
        lines.append(f"static uint64_t {g_source_cage};")
        lines.append(f"static uint64_t {g_grate_cage};")
        lines.append(f"static int32_t {g_raw_cb};")
        lines.append(f"static int {g_failed};")
        lines.append("")

        trampoline_name = f"__lind_v2_trampoline_{name}"
        tramp_params = [f"{ct} p{i}" for i, ct in enumerate(cb_param_ctypes)]
        lines.append(f"static {cb_ret_ctype} {trampoline_name}({', '.join(tramp_params) or 'void'}) {{")
        lines.append(f"    uint64_t source_cage = {g_source_cage};")
        lines.append(f"    uint64_t grate_cage = {g_grate_cage};")

        n_cb = len(cb_params)
        raw_args_inits = []
        for i, p in enumerate(cb_params):
            if p["kind"] == "scalar":
                raw_args_inits.append(f"(uint64_t)(uint32_t)p{i}")
            else:
                raw_args_inits.append(f"(uint64_t)(uintptr_t)p{i}")
        if n_cb > 0:
            lines.append(f"    uint64_t raw_args_cb[{n_cb}] = {{ {', '.join(raw_args_inits)} }};")

        void_ret = cb_ret["kind"] == "void"
        fail_stmt = (f"{{ {g_failed} = 1; return; }}" if void_ret else
                     f"{{ {g_failed} = 1; return ({cb_ret_ctype})0; }}")

        # Each pointer gets a source-cage shadow and copies back to its original
        # library address. Regions are assumed non-overlapping.
        dest_vars = {}
        for i, p in enumerate(cb_params):
            if p["kind"] != "ptr":
                continue
            if p["size_kind"] == "const":
                size_expr_name = self.emit_extent_expr({"op": "constant", "value": p["const_size"]})
            else:
                sib = p["size_arg_index"]
                size_expr_name = self.emit_extent_expr(
                    {"op": "arg_value", "arg_index": sib, "leaf_type": "i32"})
            lines.append(f"    size_t len_{i} = _lind_eval_extent_expr(&{size_expr_name}, "
                         f"raw_args_cb, {n_cb}, grate_cage, grate_cage);")
            lines.append(f"    uint32_t dest_{i} = reserve_destination_buffer(source_cage, "
                         f"(uint64_t)len_{i}, 4);")
            lines.append(f"    if (dest_{i} == 0) {fail_stmt}")
            if p["dir"] in DIR_COPIES_IN:
                lines.append(f"    int32_t copy_in_{i} = copy_data_between_cages(grate_cage, "
                             f"grate_cage, (uint64_t)(uintptr_t)p{i}, grate_cage, "
                             f"(uint64_t)dest_{i}, source_cage, len_{i}, 0);")
                lines.append(f"    if (copy_in_{i} == {LIND_COPY_FAILED}) {fail_stmt}")
            dest_vars[i] = (f"dest_{i}", f"len_{i}")

        call_args = []
        for i, p in enumerate(cb_params):
            if p["kind"] == "ptr":
                call_args.append(f"(void *)(uintptr_t)dest_{i}")
            else:
                call_args.append(f"p{i}")
        call = (f"(({cb_ptr_ctype})(uintptr_t){g_raw_cb})"
                f"({', '.join(call_args)})")
        if void_ret:
            lines.append(f"    {call};")
        else:
            lines.append(f"    {cb_ret_ctype} cb_result = {call};")

        for i, p in enumerate(cb_params):
            if p["kind"] != "ptr" or p["dir"] not in DIR_COPIES_OUT:
                continue
            dest, length = dest_vars[i]
            lines.append(f"    int32_t copy_out_{i} = copy_data_between_cages(grate_cage, "
                         f"grate_cage, (uint64_t){dest}, source_cage, "
                         f"(uint64_t)(uintptr_t)p{i}, grate_cage, {length}, 0);")
            lines.append(f"    if (copy_out_{i} == {LIND_COPY_FAILED}) {fail_stmt}")

        if not void_ret:
            lines.append("    return cb_result;")
        lines.append("}")
        lines.append("")

        # Bind the trampoline, call the library, and report marshalling failures.
        # Nullable NULL callbacks pass through to the library unchanged.
        adapter_params = ["uint64_t source_cage", "uint64_t grate_cage"]
        for i, ct in enumerate(outer_ctypes):
            adapter_params.append(f"{ct} raw{i}")
        adapter_ret_ctype = outer_ret_ctype if outer_ret_ctype else "void"
        lines.append(f'__attribute__((export_name("{export_name}")))')
        lines.append(f"{adapter_ret_ctype} {export_name}({', '.join(adapter_params)}) {{")
        lines.append(f"    {g_failed} = 0;")
        lines.append(f"    {cb_ret_ctype} (*cb)({cb_params_decl}) = ")
        if nullable:
            lines.append(f"        (raw{cb_idx} == 0) ? ({cb_ptr_ctype})0 : {trampoline_name};")
        else:
            lines.append(f"        {trampoline_name};")
        lines.append(f"    if (raw{cb_idx} != 0) {{")
        lines.append(f"        {g_source_cage} = source_cage;")
        lines.append(f"        {g_grate_cage} = grate_cage;")
        lines.append(f"        {g_raw_cb} = raw{cb_idx};")
        lines.append("    }")
        lines.append("    (void)source_cage;")

        real_call_args = [f"({real_extern_ctypes[i]})raw{i}" if i != cb_idx else "cb"
                          for i in range(len(outer_ctypes))]
        real_call = f"{name}({', '.join(real_call_args)})"
        null_fail_stmt = "__builtin_trap();" if outer_ret_ctype is None else f"return {LIND_V2_GRATE_ERR};"
        if outer_ret_ctype is None:
            lines.append(f"    {real_call};")
            lines.append(f"    if ({g_failed}) {{ {null_fail_stmt} }}")
        else:
            lines.append(f"    {outer_ret_ctype} real_ret = ({outer_ret_ctype}){real_call};")
            lines.append(f"    if ({g_failed}) {{ {null_fail_stmt} }}")
            lines.append("    return real_ret;")
        lines.append("}")

        params_sig = "".join(
            "p" if p["kind"] == "ptr" else CB_SCALAR_SIGCHAR[p["scalar_type"]]
            for p in cb_params
        )
        ret_sig = "" if cb_ret["kind"] == "void" else CB_SCALAR_SIGCHAR[cb_ret["scalar_type"]]
        lifetime_char = "D"
        nullable_char = "1" if nullable else "0"
        cb_spec = (f"{cb_idx}@{params_sig}@{ret_sig}@{lifetime_char}@{nullable_char}@"
                   f"same_thread_only")

        return "\n".join(lines), export_name, outer_ctypes, outer_ret_ctype, cb_spec


GRATE_TEMPLATE = r'''// AUTO-GENERATED by tools/marshal-gen/gen_callback_adapter.py.
// Link the library implementations named by the extern declarations below.
// Requires non-concurrent calls and non-overlapping callback pointer regions.
//
// Compile:
//   lind-clang -s --compile-grate {lib_name}_v2_grate.c <real-impl>.c -- \
//       -Wl,--export-table -Wl,--growable-table -I<lind_marshal.h dir>
#include <lind_syscall.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "lind_marshal.h"

// --- per-extent-expression declarations ---
{specs}

// --- generated adapters ---
{adapters}

__attribute__((export_name("{manifest_version_export}")))
int {manifest_version_export}(void) {{ return {manifest_version}; }}

// Required by --compile-grate; all handlers use the V2 entry points.
int64_t pass_fptr_to_wt(uint64_t fn_ptr_uint, uint64_t cageid,
                    uint64_t arg1, uint64_t arg1cage,
                    uint64_t arg2, uint64_t arg2cage,
                    uint64_t arg3, uint64_t arg3cage,
                    uint64_t arg4, uint64_t arg4cage,
                    uint64_t arg5, uint64_t arg5cage,
                    uint64_t arg6, uint64_t arg6cage) {{
    (void)fn_ptr_uint; (void)cageid; (void)arg1; (void)arg1cage;
    (void)arg2; (void)arg2cage; (void)arg3; (void)arg3cage;
    (void)arg4; (void)arg4cage; (void)arg5; (void)arg5cage;
    (void)arg6; (void)arg6cage;
    fprintf(stderr, "[{lib_name}-cb-grate] FAIL: pass_fptr_to_wt reached (should be unreachable)\n");
    __builtin_trap();
}}

struct v2_reg_entry {{ const char *name; const char *adapter; const char *sig; }};
static struct v2_reg_entry g_table[] = {{
{table}
}};
#define G_TABLE_N ((int)(sizeof(g_table)/sizeof(g_table[0])))

int main(int argc, char *argv[]) {{
    if (argc < 2) {{ fprintf(stderr, "Usage: %s <app> [args...]\n", argv[0]); __builtin_trap(); }}
    int grateid = getpid();
    pid_t pid = fork();
    if (pid < 0) {{ perror("fork"); __builtin_trap(); }}
    if (pid == 0) {{
        int cageid = getpid();
        int ok = 0, fail = 0;
        for (int i = 0; i < G_TABLE_N; i++) {{
            int r = register_lib_handler_v2(cageid, "env", g_table[i].name,
                        grateid, g_table[i].adapter, g_table[i].sig);
            if (r == 0) ok++;
            else {{ fail++; fprintf(stderr, "[{lib_name}-cb-grate] register %s failed: %d\n",
                                    g_table[i].name, r); }}
        }}
        fprintf(stderr, "[{lib_name}-cb-grate] registered %d/%d handlers\n", ok, ok + fail);
        if (fail > 0) {{
            fprintf(stderr, "[{lib_name}-cb-grate] FATAL: %d/%d handler registrations failed\n",
                    fail, ok + fail);
            __builtin_trap();
        }}
        if (execv(argv[1], &argv[1]) == -1) {{ perror("execv"); __builtin_trap(); }}
    }}
    int status;
    while (wait(&status) > 0) {{}}
    int ce = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    fprintf(stderr, "[{lib_name}-cb-grate] app exited %d\n", ce);
    return ce == 0 ? 0 : 1;
}}
'''


def v2_signature_desc_with_callback(outer_ctypes, outer_ret_ctype, manifest_version, cb_idx, cb_spec):
    params = "".join(V2_SIG_CHAR[c] for c in outer_ctypes)
    results = "" if outer_ret_ctype is None else V2_SIG_CHAR[outer_ret_ctype]
    return f"{manifest_version}:{params}:{results}:{cb_spec}"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("json", help="<spec>.json, marshal.json-shaped, one callback-bearing function")
    ap.add_argument("--lib-name", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--manifest-version", type=int, default=DEFAULT_MANIFEST_VERSION)
    args = ap.parse_args()

    d = json.load(open(args.json))
    fns = [f for f in d["functions"] if f.get("decision") == "marshal"]
    if not fns:
        _err("zero decision=\"marshal\" functions in input")

    em = CallbackAdapterEmitter()
    adapters, export_names, table = [], [], []
    for f in fns:
        adapter_src, export_name, outer_ctypes, outer_ret_ctype, cb_spec = \
            em.emit_callback_adapter(f, args.manifest_version)
        adapters.append(adapter_src)
        export_names.append(export_name)
        cb_idx, _ = find_callback_arg(f)
        sig = v2_signature_desc_with_callback(
            outer_ctypes, outer_ret_ctype, args.manifest_version, cb_idx, cb_spec)
        table.append(f'    {{ "{f["name"]}", "{export_name}", "{sig}" }},')

    out = GRATE_TEMPLATE.format(
        lib_name=args.lib_name,
        specs="\n".join(em.decls),
        adapters="\n\n".join(adapters),
        manifest_version_export=MANIFEST_VERSION_EXPORT,
        manifest_version=args.manifest_version,
        table="\n".join(table),
    )
    with open(args.out, "w") as fh:
        fh.write(out)
    print(f"[gen_callback_adapter] {len(fns)} adapter(s) ({', '.join(export_names)})")
    print(f"[gen_callback_adapter] wrote {args.out}")


if __name__ == "__main__":
    main()
