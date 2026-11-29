
# SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
# SPDX-FileType: SOURCE
# SPDX-License-Identifier: MIT

common_srcs = [
    'back/asm_print.c',
    'back/backend.c',
    'back/codegen.c',
    'back/regalloc.c',
    'back/insn_proto.c',
    'front/compiler.c',
    'front/tokenizer.c',
    'ir/serialization/ir_ast.c',
    'ir/serialization/ir_parser.c',
    'ir/serialization/ir_serialization.c',
    'ir/serialization/ir_tokenizer.c',
    'ir/ir_interpreter.c',
    'ir/ir_types.c',
    'ir/ir.c',
    'optimizer/passes/const_prop.c',
    'optimizer/passes/dead_code.c',
    'optimizer/passes/expr_fold.c',
    'optimizer/passes/mem2reg.c',
    'optimizer/passes/strength_reduce.c',
    'optimizer/passes/subexpr_merge.c',
    'optimizer/optimizer.c',
]

common_include = [
    'back',
    'front',
    'ir',
    'ir/serialization',
    'optimizer',
]
common_private_include = [
    'optimizer/passes',
]

common_target = shared_library(
    'lilycc',
    common_srcs,
    install: true,
    include_directories: common_include + common_private_include,
    dependencies: [ util_dep ],
)

common_dep = declare_dependency(
    link_with: common_target,
    dependencies: [ util_headers_dep ],
    include_directories: common_include,
)
common_private_dep = declare_dependency(
    dependencies: [ common_dep ],
    include_directories: common_private_include,
)
