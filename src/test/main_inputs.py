# SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
# SPDX-FileType: SOURCE
# SPDX-License-Identifier: MIT

"""Exercise the compiler CLI through C/IR round trips and input failures."""

from pathlib import Path
import subprocess
import sys
import tempfile


compiler = str(Path(sys.argv[1]).resolve())


def run(*args, success=True):
    result = subprocess.run(
        [compiler, *map(str, args)], capture_output=True, text=True, timeout=10
    )
    assert (result.returncode == 0) == success, (
        args, result.returncode, result.stdout, result.stderr
    )
    if success:
        assert not result.stderr, result.stderr
    return result


def functions(output):
    # Discard the input filename comment when comparing serialized functions.
    return output[output.index("function <"):]


# Queries work without input files and expose registry metadata.
listing = run("--list-passes").stdout
for pass_id in ("const_prop", "dead_code", "mem2reg", "strength_reduce"):
    assert pass_id in listing
    info = run("--pass-info=" + pass_id).stdout
    assert pass_id in info
    assert "Enabled at: -O1 -O2 -O3" in info
assert "Constant propagation" in run("--help").stdout
run("--pass-info=missing", success=False)
run("--pass-info", success=False)
run("-Ounknown", success=False)
for selection in ("", ",mem2reg", "mem2reg,", "mem2reg,,dead_code", "missing"):
    run("--passes=" + selection, success=False)

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    source = root / "input.c"
    source.write_text(
        "int add(int a, int b) { return a + b; }\n"
        "int choose(int a) { if (a) return 1; else return 0; }\n"
    )
    ir = root / "input.ir"
    original = run("--emit-ir", source).stdout
    ir.write_text(original + "\n// trailing comment\n\n")
    assert functions(run("--emit-ir", ir).stdout) == functions(original)
    assert "add:" in run(ir).stdout
    assert "choose:" in run("-O", ir).stdout
    mixed = run("--emit-ir", source, ir).stdout
    assert mixed.count("function <add>") == 2
    assert mixed.count("function <choose>") == 2

    for flags in [("--ssa",), ("--passes=mem2reg,const_prop",), ("-O",)]:
        optimized = run(*flags, "--emit-ir", source).stdout
        ir.write_text(optimized)
        assert functions(run("--emit-ir", ir).stdout) == functions(optimized)
        run(ir)

    assert functions(run("-O0", "--emit-ir", source).stdout) == functions(original)
    for level in ("1", "2", "3", "fast", "s", "z", "g"):
        run("-O" + level, "--emit-ir", source)
        run("--optimize=" + level, "--emit-ir", source)
    assert functions(run("-O", "--emit-ir", source).stdout) == functions(
        run("-O2", "--emit-ir", source).stdout
    )
    selected = run("--passes=mem2reg,const_prop", "--emit-ir", source).stdout
    repeated = run(
        "--passes=const_prop", "--passes=mem2reg,const_prop", "--emit-ir", source
    ).stdout
    assert functions(selected) == functions(repeated)
    # A complete pipeline must revisit earlier passes after mem2reg exposes constants.
    constant = root / "constant.c"
    constant.write_text("int constant(int ignored) { int x = 3; return x + 4; }\n")
    for flag in ("-O", "--passes=const_prop,dead_code,mem2reg,strength_reduce"):
        optimized = run(flag, "--emit-ir", constant).stdout
        optimized_ir = root / "optimized.ir"
        optimized_ir.write_text(optimized)
        assert functions(run(flag, "--emit-ir", optimized_ir).stdout) == functions(optimized)

    # Explicit language selection accepts IR snapshots with arbitrary suffixes.
    snapshot = root / "snapshot.ssa"
    snapshot.write_text(ir.read_text())
    run("-x", "ir", "--emit-ir", snapshot)
    run("--input-language=ir", "--emit-ir", snapshot)
    lily_ir = root / "input.lily_ir"
    lily_ir.write_text(ir.read_text())
    run("-x", "auto", "--emit-ir", lily_ir)
    source_with_ir_extension = root / "source.ir"
    source_with_ir_extension.write_text(source.read_text())
    run("-x", "c", "--emit-ir", source_with_ir_extension)

    empty = root / "empty.ir"
    empty.write_text("// comments only\n\n")
    run("--emit-ir", empty)
    bad = root / "bad.ir"
    bad.write_text("this is not a function\n")
    assert "error:" in run(bad, success=False).stderr
    run(root / "missing.c", success=False)
    run("-x", "unknown", source, success=False)
    run("-x", success=False)
    run("--passes", success=False)
    run("--optimize", "--passes=mem2reg", ir, success=False)
