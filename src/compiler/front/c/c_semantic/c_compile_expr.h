
// SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#pragma once

#include "arith128.h"
#include "c_ast.h"
#include "c_compiler.h"
#include "c_ir.h"



// Compile an expression.
// Returns `NULL` on semantic errors.
cir_expr_t *c_compile_expr(c_compiler_t *cc, cir_scope_t *scope, c_ast_expr_t const *expr);

bool c_is_const_expr(cir_expr_t const *expr);
bool c_is_int_const_expr(cir_expr_t const *expr);

// Convert an array expression to a pointer to its first element.
cir_expr_t *cir_array_decay(c_compiler_t *cc, cir_expr_t *val);

// Perform or const-propagate a cast.
// Transfers ownership of `type`.
cir_expr_t *cir_raw_cast(c_compiler_t *cc, pos_t pos, c_type_t type, cir_expr_t *val);

// Compile a ternary expression.
cir_expr_t *c_compile_expr_ternary(c_compiler_t *cc, cir_scope_t *scope, c_ast_expr_ternary_t const *expr);
// Compile an index expression.
cir_expr_t *c_compile_expr_index(c_compiler_t *cc, cir_scope_t *scope, c_ast_expr_index_t const *expr);
// Compile an infix expression.
cir_expr_t *c_compile_expr_infix(c_compiler_t *cc, cir_scope_t *scope, c_ast_expr_infix_t const *expr);
// Compile a prefix expression.
cir_expr_t *c_compile_expr_prefix(c_compiler_t *cc, cir_scope_t *scope, c_ast_expr_prefix_t const *expr);
// Compile a suffix expression.
cir_expr_t *c_compile_expr_suffix(c_compiler_t *cc, cir_scope_t *scope, c_ast_expr_suffix_t const *expr);
// Compile a cast expression.
cir_expr_t *c_compile_expr_cast(c_compiler_t *cc, cir_scope_t *scope, c_ast_expr_cast_t const *cast);
// Compile a call expression.
cir_expr_t *c_compile_expr_call(c_compiler_t *cc, cir_scope_t *scope, c_ast_expr_call_t const *call);
// Compile an identifier as part of an expression.
cir_expr_t *c_compile_expr_ident(c_compiler_t *cc, cir_scope_t *scope, c_ast_ident_t const *ident);
// Compile an integer constant as part of an expression.
cir_expr_t *c_compile_expr_iconst(c_compiler_t *cc, cir_scope_t *scope, c_ast_expr_iconst_t const *iconst);
// Compile a string constant as part of an expression.
cir_expr_t *c_compile_expr_sconst(c_compiler_t *cc, cir_scope_t *scope, c_ast_expr_sconst_t const *sconst);
// Compile a compound literal as part of an expression.
cir_expr_t *
    c_compile_expr_compliteral(c_compiler_t *cc, cir_scope_t *scope, c_ast_expr_compliteral_t const *compliteral);
// Compile an expression list.
cir_expr_t *c_compile_expr_exprs(c_compiler_t *cc, cir_scope_t *scope, c_ast_expr_list_t const *exprs);
// Compile a `sizeof` or `alignof` expression.
cir_expr_t *c_compile_expr_sizealign(c_compiler_t *cc, cir_scope_t *scope, c_ast_expr_sizealign_t const *sizealign);

// Convert a scalar initializer to its declared type.
cir_expr_t *c_compile_scalar_init(c_compiler_t *cc, cir_scope_t *scope, c_ast_initval_t const *val, c_prim_t prim);

// Compile a compound literal/initializer given a known target type.
cir_expr_t *c_compile_compinit(
    c_compiler_t *cc, cir_scope_t *scope, c_type_t type, pos_t type_pos, c_ast_init_list_t const *init
);
// Helper that creates a synthetic integer constant.
cir_expr_t *c_compile_synth_iconst(c_compiler_t *cc, pos_t pos, c_prim_t prim, i128_t value);
// Helper that converts bytes into a constant value.
// Unlike other functions, returning NULL is not an error but indicates this const-propagation is not possible.
// This function assumes that `type` is a complete type.
cir_expr_t *c_compile_const_from_bytes(c_compiler_t *cc, pos_t pos, c_type_ref_t type, uint8_t const *blob);
