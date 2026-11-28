
# SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
# SPDX-FileType: SOURCE
# SPDX-License-Identifier: MIT

lilycc_target = executable(
    'lilycc',
    'main.c',
    install: true,
    dependencies: [ front_c_dep, back_riscv_dep, common_dep ],
)

executable(
    'lily-cpp',
    'cpp.c',
    install: true,
    dependencies: [ front_c_dep ],
)

executable(
    'lily-explainer',
    'explainer.c',
    install: true,
    dependencies: [ front_c_dep ],
)
