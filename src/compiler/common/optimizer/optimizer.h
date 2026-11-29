
// SPDX-FileCopyrightText: 2025 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#pragma once

#include "ir_types.h"
#include "vec.h"

#include <stdbool.h>
#include <stdint.h>

/*
    To preserve ABI compatibility if optimization passes change,
    only a curated set of information is exposed via functions.
*/



// Optimization levels.
typedef enum {
    // Custom set of optimization passes.
    OPT_LEVEL_CUSTOM,
    // Optimizer turned off.
    OPT_LEVEL_0,
    // Simple optimizations.
    OPT_LEVEL_1,
    // Balanced set of optimizations.
    OPT_LEVEL_2,
    // All available optimizations.
    OPT_LEVEL_3,
    // Optimize for fast compile time.
    OPT_LEVEL_FAST,
    // Basic code-size oriented optimizations.
    OPT_LEVEL_SIZE,
    // Aggressive code-size optimizations.
    OPT_LEVEL_AGGRESSIVE_SIZE,
    // Debugging-oriented experience optimizations.
    OPT_LEVEL_DEBUG,
} opt_level_t;

// Optimization pass callback.
// Returns whether any code was changed.
typedef bool (*opt_func_t)(ir_func_t *func);

// Information about an optimization pass.
typedef struct {
    // Bitmap of which optimization levels have this enabled.
    uint32_t    opt_levels;
    // Optimization pass callback.
    // Returns whether any code was changed.
    opt_func_t  callback;
    // Internal optimization ID.
    char const *id;
    // Optimization name.
    char const *name;
    // Brief description.
    char const *brief;
    // Longer description.
    char const *desc;
} opt_pass_t;

VEC_TYPE_DEF(vec_opt_pass_t, opt_pass_t const *);

// Array of opt_pass_t.
typedef struct {
    size_t            passes_len;
    opt_pass_t const *passes;
} opt_passes_t;



// Eliminate only dead code blocks, but not variables, frames, etc.
bool opt_dead_code_simple(ir_func_t *func);

// Get all optimization passes.
opt_passes_t      opt_pass_get_all(void);
// Get optimization passes by level.
void              opt_pass_get_level(opt_level_t level, vec_opt_pass_t *out_passes);
// Get optimization pass by ID.
// Returns `NULL` if not found.
opt_pass_t const *opt_pass_get(char const *id);

// Run selected optimization passes in until no progress is made.
// Returns whether any code was changed.
bool opt_run_passes(opt_pass_t const *const *passes, size_t passes_len, ir_func_t *func);
// Run optimization passes for the given level until no progress is made.
// Returns whether any code was changed.
bool opt_run_level(opt_level_t level, ir_func_t *func);
