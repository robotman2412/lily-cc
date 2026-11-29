
// SPDX-FileCopyrightText: 2025 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#pragma once

#include "optimizer.h"

bool opt_dead_code(ir_func_t *func);

// Internal cleanup helpers used during code generation.
bool opt_unused_vars(ir_func_t *func);
bool opt_unused_frames(ir_func_t *func);
