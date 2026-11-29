
// SPDX-FileCopyrightText: 2025 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "optimizer.h"

#include "arrays.h"
#include "passes/const_prop.h"
#include "passes/dead_code.h"
#include "passes/expr_fold.h"
#include "passes/mem2reg.h"
#include "passes/strength_reduce.h"
#include "passes/subexpr_merge.h"

#define OPT_MIN_3 (1 << OPT_LEVEL_3)
#define OPT_MIN_2 ((1 << OPT_LEVEL_2) | OPT_MIN_3)
#define OPT_MIN_1 ((1 << OPT_LEVEL_1) | OPT_MIN_2)

// Keep this array sorted by ID.
static opt_pass_t const passes[] = {
    (opt_pass_t){
        .opt_levels = OPT_MIN_1,
        .callback   = opt_const_prop,
        .id         = "const_prop",
        .name       = "Constant propagation",
        .brief      = "Compile-time calculation of constant expressions",
        .desc       = "Evaluates expressions with constant operands at compile time and propagates the results to "
                      "their uses. Removes redundant copies and casts, simplifies arithmetic identities and comparisons, "
                      "and collapses phi-nodes whose incoming values are identical.\n\n"
                      "Propagated constants can expose further simplifications, including constant branch conditions "
                      "that allow dead code elimination to remove unreachable paths.",
    },
    (opt_pass_t){
        .opt_levels = OPT_MIN_1,
        .callback   = opt_dead_code,
        .id         = "dead_code",
        .name       = "Dead code elimination",
        .brief      = "Removal of dead code paths, redundant branches, unused stack frames and variables",
        .desc       = "Removes unreachable code blocks and instructions after unconditional jumps or returns. "
                      "Simplifies branches with constant conditions and removes redundant branches by merging "
                      "blocks connected by a single predecessor and successor.\n\n"
                      "Also removes unused variables and the computations that produce their values while preserving "
                      "instructions with side effects. Deletes unreferenced stack frames that are not function "
                      "arguments, including frames left unused by other optimization passes.",
    },
    /*
    (opt_pass_t){
        .opt_levels = OPT_MIN_1,
        .callback   = opt_expr_fold,
        .id         = "expr_fold",
        .name       = "Expression folding",
        .brief      = "Combines expressions such as multiple additions into one",
        .desc       = "Combines the cumulative effect of repeated addition, bit-shifting and multiplications into "
                      "fewer instructions. For example, adding and subtracting the same quantity results in both being "
                      "removed (side-effects notwidthstanding). Adding or subtracting constants multiple times "
                      "in one chain is flattened into one constant addition at the end of the chain.",
    },
    */
    (opt_pass_t){
        .opt_levels = OPT_MIN_1,
        .callback   = opt_mem2reg,
        .id         = "mem2reg",
        .name       = "Memory to registers",
        .brief      = "Promotion of stack memory to IR variables",
        .desc       = "Promotes eligible stack memory to IR variables by replacing loads and stores with operations "
                      "on those variables. Partial accesses use shifts and masks to extract or update the relevant "
                      "bytes, and the resulting variables are converted to SSA form.\n\n"
                      "Promotion applies to non-argument stack frames accessed only through direct loads and stores, "
                      "with an accessed range that fits in a supported primitive type. Exposing these values as IR "
                      "variables enables constant propagation and unused variable elimination.",
    },
    (opt_pass_t){
        .opt_levels = OPT_MIN_1,
        .callback   = opt_strength_reduce,
        .id         = "strength_reduce",
        .name       = "Strength reduction",
        .brief      = "Replace expressions with cheaper equivalents",
        .desc       = "Replaces expensive integer arithmetic with cheaper equivalent operations when suitable constant "
                      "operands are available. For example, multiplication and unsigned division by powers of two "
                      "become shifts, and unsigned remainders by powers of two become bitwise masks.\n\n"
                      "Signed division and remainder by powers of two use shifts, masks, and corrections to preserve "
                      "rounding toward zero and the sign of the remainder. Suitable comparisons are also simplified "
                      "to tests for zero or nonzero values.",
    },
    /*
    (opt_pass_t){
        .opt_levels = OPT_MIN_2,
        .callback   = opt_subexpr_merge,
        .id         = "subexpr_merge",
        .name       = "Common subexpression elimination",
        .brief      = "Combines multiple chains of identical expressions into one",
        .desc       = "If the scheduling and side-effects permit, searches for expressions whose inputs and operands "
                      "are identical. It progressively folds these together by replacing the result of the copies with "
                      "the result of the original, then deleting the copies. To achieve this, this pass may reschedule "
                      "instructions to an earlier point (control-flow graph permitting).\n\n"
                      "The search for identical expressions works by creating a hash function that incorporates "
                      "the instruction type and operands (but not return value). References to instructions are stored "
                      "in an array, sorted by hash, and then the candidates with identical hashes are checked for "
                      "equivalence and eligibility (mainly due to side effects).",
    },
    */
};
static size_t const passes_len = sizeof(passes) / sizeof(opt_pass_t);



// Get all optimization passes.
opt_passes_t opt_pass_get_all(void) {
    return (opt_passes_t){
        .passes     = passes,
        .passes_len = passes_len,
    };
}

static int opt_pass_get_cmp(void const *a, void const *b) {
    char const *lhs = ((opt_pass_t const *)a)->id;
    char const *rhs = b;
    return strcmp(lhs, rhs);
}

// Get optimization pass by ID.
// Returns `NULL` if not found.
opt_pass_t const *opt_pass_get(char const *id) {
    array_binsearch_t res = array_binsearch(passes, sizeof(opt_pass_t), passes_len, id, opt_pass_get_cmp);
    if (!res.found) {
        return NULL;
    }
    return &passes[res.index];
}



// Run selected optimization passes in until no progress is made.
// Returns whether any code was changed.
bool opt_run_passes(opt_pass_t const *const *passes, size_t passes_len, ir_func_t *func) {
    bool changed  = false;
    bool progress = true;

    while (progress) {
        progress = false;
        for (size_t i = 0; i < passes_len; i++) {
            progress |= passes[i]->callback(func);
        }

        changed |= progress;
    }

    return changed;
}

// Run optimization passes for the given level until no progress is made.
// Returns whether any code was changed.
bool opt_run_level(opt_level_t level, ir_func_t *func) {
    bool changed  = false;
    bool progress = true;

    while (progress) {
        progress = false;
        for (size_t i = 0; i < passes_len; i++) {
            if (passes[i].opt_levels & (1 << level)) {
                progress |= passes[i].callback(func);
            }
        }

        changed |= progress;
    }

    return changed;
}
