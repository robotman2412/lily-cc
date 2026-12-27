
// SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "c_compile.h"

#include "arith128.h"
#include "c_ast.h"
#include "c_compile_expr.h"
#include "c_compile_stmt.h"
#include "c_ir.h"
#include "c_prim.h"
#include "c_tokenizer.h"
#include "c_types.h"
#include "compiler.h"
#include "ir_interpreter.h"
#include "ir_types.h"
#include "lilycc_malloc.h"
#include "map.h"
#include "set.h"
#include "unreachable.h"
#include "vec.h"

#include <assert.h>
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>



// Compile one entire C translation unit into C IR.
// Returns `NULL` if a a semantic error occurred (`-Werror` excluded).
cir_trans_unit_t *c_compile(c_compiler_t *cc, c_ast_def_list_t const *ast) {
    cir_scope_t   *global_scope = cir_scope_create(CIR_SCOPE_GLOBAL, NULL);
    vec_cir_unit_t units        = {0};

    for (size_t i = 0; i < ast->items.len; i++) {
        c_ast_def_t const *def = ast->items.arr[i];
        switch (def->tag) {
            case C_AST_TAG_DEFS: {
                c_type_t spec_qual_type = c_compile_spec_qual_list(cc, def->def_defs->spec_qual, global_scope);
                if (!c_type_is_valid(spec_qual_type)) {
                    break;
                }

                vec_c_ast_init_decl_t const *decls = &def->def_defs->decls->items;
                if (decls->len == 0 && spec_qual_type.prim < C_N_PRIM) {
                    cctx_diagnostic(cc->cctx, def->def_defs->pos, DIAG_WARN, "This statement declares nothing");
                }

                for (size_t i = 0; i < decls->len; i++) {
                    c_ast_init_decl_t const *decl = decls->arr[i];
                    c_ast_ident_t const     *name;
                    if (spec_qual_type.qual.s_typedef) {
                        c_type_t type
                            = c_compile_type(cc, global_scope, c_type_clone(spec_qual_type), decl->decl, &name);
                        if (!c_type_is_valid(type)) {
                            continue;
                        }
                        if (decl->init) {
                            cctx_diagnostic(cc->cctx, decl->init->pos, DIAG_ERR, "Cannot have initializer for typedef");
                        }
                        cir_scope_add_typedef(cc->cctx, global_scope, name->name, name->pos, type);
                    } else {
                        cir_unit_t *unit = c_compile_decl(cc, global_scope, c_type_clone(spec_qual_type), decl);
                        if (unit) {
                            vec_push(&units, unit);
                        }
                    }
                }
                c_type_delete(spec_qual_type);
            } break;

            case C_AST_TAG_DEF_FUNC: {
                cir_unit_t *unit = c_compile_func(cc, global_scope, def->def_func);
                if (unit) {
                    vec_push(&units, unit);
                }
            } break;

            case C_AST_TAG_DEF_STATIC_ASSERT: c_compile_static_assert(cc, global_scope, def->def_static_assert); break;

            case C_AST_TAG_DEF_GARBAGE: break;
        }
    }

    return cir_trans_unit_create(global_scope, units);
}


// Compile a static assertion unit.
void c_compile_static_assert(c_compiler_t *cc, cir_scope_t *scope, c_ast_def_static_assert_t *s_assert) {
    cir_expr_t *expr = c_compile_expr(cc, scope, s_assert->cond);
    if (!expr) {
        return;
    }

    char const *msg     = NULL;
    int         msg_len = 0; // Must be int due to printf.
    if (s_assert->message) {
        if (s_assert->message->tag != C_AST_TAG_EXPR_SCONST) {
            cctx_diagnostic(cc->cctx, expr->common.pos, DIAG_ERR, "Static assertion message must be a string literal");
        } else {
            msg = s_assert->message->expr_sconst->value.arr;
            if (s_assert->message->expr_sconst->value.len > INT_MAX) {
                msg_len = INT_MAX;
            } else {
                msg_len = (int)s_assert->message->expr_sconst->value.len;
            }
        }
    }

    if (expr->tag != CIR_EXPR_VALUE) {
        cctx_diagnostic(cc->cctx, expr->common.pos, DIAG_ERR, "Static assertion requires constant expression");
    } else {
        cir_value_t const *value = expr->value;
        switch (value->tag) {
            case CIR_VALUE_TMPVAL:
            case CIR_VALUE_SCOPE_VAL:
                cctx_diagnostic(cc->cctx, expr->common.pos, DIAG_ERR, "Static assertion requires constant expression");
                break;
            case CIR_VALUE_CONST:
                if (ir_calc1(IR_OP1_seqz, value->iconst->iconst).constl) {
                    if (msg) {
                        cctx_diagnostic(
                            cc->cctx,
                            expr->common.pos,
                            DIAG_ERR,
                            "Static assertion failed: %*s",
                            msg_len,
                            msg
                        );
                    } else {
                        cctx_diagnostic(cc->cctx, expr->common.pos, DIAG_ERR, "Static assertion failed");
                    }
                }
                break;
            case CIR_VALUE_COMP_CONST:
            case CIR_VALUE_COMP_VALUE:
                cctx_diagnostic(cc->cctx, expr->common.pos, DIAG_ERR, "Static assertion requires scalar expression");
                break;
        }
    }

    cir_expr_delete(expr);
}

// Compile a declaration unit.
// Produces a function definition or variable definition depending on the type encoded.
cir_unit_t *
    c_compile_decl(c_compiler_t *cc, cir_scope_t *scope, c_type_t spec_qual_type, c_ast_init_decl_t const *ast) {
    // Compile decl type.
    c_ast_ident_t const *name;
    c_type_t             type = c_compile_type(cc, scope, spec_qual_type, ast->decl, &name);
    if (!c_type_is_valid(type)) {
        return NULL;
    }
    assert(name != NULL);

    uint64_t size, align;
    bool     complete = c_type_get_size(cc, type, &size, &align);

    // Compile initializer, if present.
    cir_expr_t *init = NULL;
    if (ast->init) {
        if (ast->init->tag == C_AST_TAG_INITVAL_COMPOUND) {
            // c_compile_compinit checks for type completeness and handles implied array lengths.
            init = c_compile_compinit(cc, scope, c_type_clone(type), ast->decl->pos, ast->init->initval_compound);
        } else {
            assert(ast->init->tag == C_AST_TAG_INITVAL_EXPR);
            init = c_compile_expr(cc, scope, ast->init->initval_expr);
        }

        if (init && type.prim == C_COMP_ARRAY && type.extra->length == -1
            && init->common.type.prim == C_COMP_ARRAY && init->common.type.extra->length >= 0
            && c_type_is_identical(type.extra->inner, init->common.type.extra->inner, false)) {
            c_qual_t qual = type.qual;
            c_type_delete(type);
            type      = c_type_clone(init->common.type);
            type.qual = qual;
        } else if (init) {
            if (!complete) {
                cir_expr_delete(init);
                goto incomplete_type;
            }
            if (type.prim == C_COMP_POINTER) {
                init = cir_array_decay(cc, init);
            }
            if (init && !c_type_is_identical(type, init->common.type, false)) {
                if (!c_type_is_compatible(type, init->common.type) || !c_type_is_castable(type, init->common.type)) {
                    cctx_diagnostic(cc->cctx, init->common.pos, DIAG_ERR, "Incompatible initializer type");
                    cir_expr_delete(init);
                    init = NULL;
                } else {
                    init = cir_raw_cast(cc, init->common.pos, c_type_clone(type), init);
                }
            }
        }
        // If `init == NULL`, we still want the decl to be created to avoid noisy error recovery.
    } else if (!complete && type.prim != C_COMP_FUNCTION) {
        goto incomplete_type;
    }

    cir_decl_t *decl = cir_decl_create(name->pos, type, lilycc_strdup(name->name), init);

    if (!cir_scope_add_decl(cc->cctx, scope, decl)) {
        cir_decl_delete(decl);
        return NULL;
    }

    return cir_unit_create_decl(decl);

incomplete_type:
    cctx_diagnostic(cc->cctx, ast->decl->pos, DIAG_ERR, "Usage of incomplete type");
    c_type_delete(type);
    return NULL;
}

// Compile a function definition unit.
cir_unit_t *c_compile_func(c_compiler_t *cc, cir_scope_t *scope, c_ast_def_func_t const *def) {
    bool errors = false;

    // Compile decl type.
    c_type_t             type = c_compile_spec_qual_list(cc, def->spec_qual, scope);
    c_ast_ident_t const *name = NULL;
    if (c_type_is_valid(type)) {
        if (type.qual.s_typedef) {
            cctx_diagnostic(cc->cctx, def->spec_qual->pos, DIAG_ERR, "typedef not allowed here");
            errors = true;
        }
        type    = c_compile_type(cc, scope, type, def->declarator, &name);
        errors |= !c_type_is_valid(type);
    } else {
        errors = true;
    }

    // Make the function visible to recursive calls while compiling its body.
    cir_decl_t *implicit_decl = NULL;
    if (!errors) {
        implicit_decl = cir_decl_create(name->pos, c_type_clone(type), lilycc_strdup(name->name), NULL);
        if (!cir_scope_add_decl(cc->cctx, scope, implicit_decl)) {
            cir_decl_delete(implicit_decl);
            implicit_decl = NULL;
            errors        = true;
        }
    }

    cir_scope_t   *func_scope = cir_scope_create(CIR_SCOPE_FUNC, scope);
    vec_cir_stmt_t body       = {0};

    // Parameter decls are prepended to the function body to bring them in scope.
    if (c_type_is_valid(type)) {
        func_scope->nearest_return_type   = &type.extra->func_type->returns;
        vec_cir_unit_t          units     = {0};
        vec_c_func_arg_t const *type_args = &type.extra->func_type->args;
        for (size_t i = 0; i < type_args->len; i++) {
            c_func_arg_t const *arg = &type_args->arr[i];
            if (!arg->name) {
                continue;
            }
            cir_decl_t *decl = cir_decl_create(arg->name_pos, c_type_clone(arg->type), lilycc_strdup(arg->name), NULL);
            if (cir_scope_add_decl(cc->cctx, func_scope, decl)) {
                vec_push(&units, cir_unit_create_decl(decl));
            } else {
                cir_decl_delete(decl);
                errors = true;
            }
        }
        vec_push(&body, cir_stmt_create_units(cir_unit_list_create(def->pos, units)));
    }

    // Compile the body proper.
    vec_c_ast_stmt_t const *body_ast = &def->body->items;
    for (size_t i = 0; i < body_ast->len; i++) {
        cir_stmt_t *stmt = c_compile_stmt(cc, func_scope, body_ast->arr[i]);
        if (stmt) {
            vec_push(&body, stmt);
        } else {
            errors = true;
        }
    }

    if (!errors) {
        // We don't check if errors happened because if they did, a stale ref might have been added to scope.
        set_foreach(cir_goto_t const, s_goto, &func_scope->gotos) {
            if (map_get(&func_scope->labels, s_goto->label) == NULL) {
                cctx_diagnostic(cc->cctx, s_goto->pos, DIAG_ERR, "Use of undeclared label");
                errors = true;
            }
        }
    }

    if (errors) {
        for (size_t i = 0; i < body.len; i++) {
            cir_stmt_delete(body.arr[i]);
        }
        cir_scope_delete(func_scope);
        vec_clear(&body);

        c_type_delete(type);
        return implicit_decl ? cir_unit_create_decl(implicit_decl) : NULL;
    }

    cir_func_t *func = cir_func_create(name->pos, func_scope, type, lilycc_strdup(name->name), body);
    if (!cir_scope_add_func(cc->cctx, scope, func)) {
        cir_func_delete(func);
        return cir_unit_create_decl(implicit_decl);
    }
#ifndef NDEBUG
    cir_scope_val_t const *entry = cir_scope_lookup_value(scope, name->name);
    assert(entry && entry->tag == CIR_SCOPE_VAL_FUNC && entry->func == func);
#endif
    cir_decl_delete(implicit_decl);
    return cir_unit_create_func(func);
}



// Compile the body of an enum definition.
static void
    c_compile_enum_body(c_compiler_t *cc, c_ast_enum_spec_t const *spec, cir_scope_t *scope, c_enum_type_t *comp) {
    vec_c_ast_enumvar_t const *body    = &spec->definition->items;
    ir_prim_t const            ir_prim = cc->options.int32 ? IR_PRIM_i32 : IR_PRIM_i16;

    // TODO: Packed enums support.
    comp->prim = C_PRIM_SINT;

    int32_t cur = 0;
    for (size_t i = 0; i < body->len; i++, cur++) {
        c_ast_ident_t const *name  = body->arr[i]->name;
        c_ast_expr_t const  *value = body->arr[i]->value;
        if (value) {
            cir_expr_t *res = c_compile_expr(cc, scope, value);
            if (!res) {
                continue;
            }
            if (res->tag != CIR_EXPR_VALUE || res->value->tag != CIR_VALUE_CONST
                || res->common.type.prim >= C_PRIM_FLOAT) {
                cctx_diagnostic(cc->cctx, value->pos, DIAG_ERR, "Expected integer constant expression");
                cir_expr_delete(res);
                continue;
            }
            cur = (int32_t)ir_cast(IR_PRIM_i32, res->value->iconst->iconst, true).constl;
            cir_expr_delete(res);
        }
        if (map_get(&scope->values, name->name)) {
            cctx_diagnostic(cc->cctx, name->pos, DIAG_ERR, "Redefinition of %s", name->name);
            continue;
        } else {
            ir_const_t   ir_const = ir_cast(ir_prim, IR_CONST_S32(cur), true);
            cir_const_t *iconst   = cir_const_create(name->pos, C_PRIM_SINT, ir_const);
            cir_scope_add_enum_const(cc->cctx, scope, name->name, iconst);

            c_enumvar_t enumvar;
            enumvar.name    = lilycc_strdup(name->name);
            enumvar.ordinal = i128(cur);
            vec_push(&comp->variants, enumvar);
        }
    }
}

// Field adding helper for `c_compile_struct_body`.
// Returns true on error.
static bool c_compile_struct_field(
    c_compiler_t *cc, c_struct_type_t *comp, pos_t pos, char const *name, c_type_t type, uint64_t target_size_max
) {
    uint64_t size, align;
    if (!c_type_get_size(cc, type, &size, &align)) {
        cctx_diagnostic(cc->cctx, pos, DIAG_ERR, "Use of incomplete type");
        c_type_delete(type);
        return true;
    }

    c_struct_field_t field;
    field.name     = lilycc_strdup(name);
    field.name_pos = pos;
    field.type     = type;
    if (comp->tag == C_COMP_TYPE_UNION) {
        field.offset = 0;
        if (comp->size < size) {
            comp->size = size;
        }
        if (comp->align < align) {
            comp->align = align;
        }
    } else {
        if (comp->size % align) {
            comp->size += align - comp->size % align;
        }
        field.offset = comp->size;
        if (comp->align < align) {
            comp->align = align;
        }
        if (comp->size > target_size_max / 2 - size) {
            cctx_diagnostic(
                cc->cctx,
                pos,
                DIAG_ERR,
                "Type size would exceed the size limit (%" PRIu64 ") due to this field",
                target_size_max / 2
            );
            c_type_delete(type);
            lilycc_free(field.name);
            return true;
        }
        comp->size += size;
    }

    vec_push(&comp->fields, field);

    return false;
}

// Compile the body of a struct/union definition.
static void c_compile_struct_body(
    c_compiler_t *cc, c_ast_struct_spec_t const *spec, cir_scope_t *scope, c_struct_type_t *comp
) {
    vec_c_ast_def_t const *body = &spec->definition->items;

    uint64_t target_size_max = c_target_size_max_64(cc);

    comp->size  = 0;
    comp->align = 1;
    bool errors = false;

    for (size_t i = 0; i < body->len; i++) {
        if (body->arr[i]->tag != C_AST_TAG_DEFS) {
            continue;
        }
        c_ast_defs_t const          *def   = body->arr[i]->def_defs;
        vec_c_ast_init_decl_t const *decls = &def->decls->items;

        c_type_opt_t inner = c_compile_spec_qual_list(cc, def->spec_qual, scope);
        if (!c_type_is_valid(inner)) {
            errors = true;
            continue;
        } else if (inner.qual.s_typedef) {
            cctx_diagnostic(cc->cctx, def->spec_qual->pos, DIAG_ERR, "typedef not allowed here");
            c_type_delete(inner);
            errors = true;
            continue;
        }

        if (
            decls->len == 0 && (inner.prim == C_COMP_STRUCT || inner.prim == C_COMP_UNION)
            && inner.extra->comp_type->name == NULL
            && inner.extra->comp_type->refcount == 1 // Refcount check excludes typedef'd names.
        ) {
            errors |= c_compile_struct_field(cc, comp, (pos_t){0}, NULL, inner, target_size_max);

        } else {
            // Normal field.
            for (size_t x = 0; x < decls->len; x++) {
                c_ast_ident_t const *name_ast = NULL;
                c_type_opt_t         field_type
                    = c_compile_type(cc, scope, c_type_clone(inner), decls->arr[x]->decl, &name_ast);
                if (!c_type_is_valid(field_type)) {
                    errors = true;
                    continue;
                }
                errors |= c_compile_struct_field(
                    cc,
                    comp,
                    decls->arr[x]->decl->pos,
                    name_ast->name,
                    field_type,
                    target_size_max
                );
            }
            c_type_delete(inner);
        }
    }

    if (errors) {
        comp->size  = 0;
        comp->align = 0;
    } else if (comp->size % comp->align) {
        comp->size += comp->align - comp->size % comp->align;
    }
}

// Compile a C enum/struct/union specification.
static c_comp_type_t *c_compile_comp_spec(c_compiler_t *cc, c_ast_spec_qual_t const *comp_spec, cir_scope_t *scope) {
    // What tag type this specifier has.
    c_comp_type_tag_t    tag;
    c_ast_ident_t const *name;
    if (comp_spec->tag == C_AST_TAG_SPEC_QUAL_ENUM) {
        name = comp_spec->spec_qual_enum->name;
        tag  = C_COMP_TYPE_ENUM;
    } else {
        assert(comp_spec->tag == C_AST_TAG_SPEC_QUAL_STRUCT);
        name = comp_spec->spec_qual_struct->name;
        tag  = comp_spec->spec_qual_struct->is_union ? C_COMP_TYPE_UNION : C_COMP_TYPE_STRUCT;
    }

    // Get or create the compound type.
    c_comp_type_t *comp = NULL;
    if (name) {
        comp = cir_scope_lookup_tag(scope, name->name);
    }
    if (!comp) {
        comp       = lilycc_calloc(1, sizeof(c_comp_type_t));
        comp->name = name ? lilycc_strdup(name->name) : NULL;
        if (name) {
            comp->pos = name->pos;
        } else if (comp_spec->tag == C_AST_TAG_SPEC_QUAL_ENUM) {
            comp->pos = comp_spec->spec_qual_struct->keyw_pos;
        } else {
            assert(comp_spec->tag == C_AST_TAG_SPEC_QUAL_STRUCT);
            comp->pos = comp_spec->spec_qual_enum->keyw_pos;
        }
        comp->tag      = tag;
        comp->refcount = 1;
        if (name) {
            comp->refcount = 2;
            cir_scope_add_tag(cc->cctx, scope, comp);
        }
    } else {
        comp->refcount++;
    }

    // Assert that the tag type matches.
    if (comp->tag != tag) {
        static char const *const names[] = {
            [C_COMP_TYPE_ENUM]   = "an enum",
            [C_COMP_TYPE_STRUCT] = "a struct",
            [C_COMP_TYPE_UNION]  = "a union",
        };
        cctx_diagnostic(
            cc->cctx,
            name->pos, // Non-NULL because it's impossible to get this error with anonymous structs
            DIAG_ERR,
            "Use of %s (which is %s) as %s",
            name->name,
            names[comp->tag],
            names[tag]
        );
        c_comp_type_delete(comp);
        return NULL;
    }

    // Finally compile the body with the appropriate type.
    if (tag == C_COMP_TYPE_ENUM) {
        c_ast_enum_spec_t const *enum_spec = comp_spec->spec_qual_enum;
        if (enum_spec->definition) {
            c_compile_enum_body(cc, enum_spec, scope, &comp->enum_type);
        }
    } else {
        c_ast_struct_spec_t const *struct_spec = comp_spec->spec_qual_struct;
        if (struct_spec->definition) {
            c_compile_struct_body(cc, struct_spec, scope, &comp->struct_type);
        }
    }

    return comp;
}

// Create a C type from a specifier-qualifer list.
// Returns a refcount pointer of `c_type_t`.
c_type_opt_t c_compile_spec_qual_list(c_compiler_t *cc, c_ast_spec_qual_list_t const *list, cir_scope_t *scope) {
    // A typedef'd name.
    c_ast_ident_t const     *typedef_name = NULL;
    // An enum/struct/union spec.
    c_ast_spec_qual_t const *comp         = NULL;

    int n_long     = 0;
    int n_int      = 0;
    int n_short    = 0;
    int n_char     = 0;
    int n_float    = 0;
    int n_double   = 0;
    int n_void     = 0;
    int n_bool     = 0;
    int n_unsigned = 0;
    int n_signed   = 0;
    int n_int128   = 0;

    c_type_t type = C_TYPE_INVALID;

    // Turn the list into a more manageable format.
    for (size_t i = 0; i < list->items.len; i++) {
        c_ast_spec_qual_t const *param = list->items.arr[i];
        if (param->tag == C_AST_TAG_SPEC_QUAL_KEYW) {
            c_keyw_t keyw = param->spec_qual_keyw;
            switch (keyw) {
                case C_KEYW_inline: type.qual.s_inline = true; break;
                case C_KEYW_typedef: type.qual.s_typedef = true; break;
                case C_KEYW_auto: type.qual.s_auto = true; break;
                case C_KEYW_constexpr: type.qual.s_constexpr = true; break;
                case C_KEYW_extern: type.qual.s_extern = true; break;
                case C_KEYW_register: type.qual.s_register = true; break;
                case C_KEYW_static: type.qual.s_static = true; break;
                case C_KEYW__Thread_local:
                case C_KEYW_thread_local: type.qual.s_thread_local = true; break;
                case C_KEYW_restrict: type.qual.q_restrict = true; break;
                case C_KEYW__Atomic: type.qual.q_atomic = true; break;
                case C_KEYW_volatile: type.qual.q_volatile = true; break;
                case C_KEYW_const: type.qual.q_const = true; break;
                case C_KEYW_int: n_int++; break;
                case C_KEYW_short: n_short++; break;
                case C_KEYW_long: n_long++; break;
                case C_KEYW_char: n_char++; break;
                case C_KEYW_float: n_float++; break;
                case C_KEYW_double: n_double++; break;
                case C_KEYW_void: n_void++; break;
                case C_KEYW__Bool:
                case C_KEYW_bool: n_bool++; break;
                case C_KEYW_signed: n_signed++; break;
                case C_KEYW_unsigned: n_unsigned++; break;
                case C_KEYW___int128: n_int128++; break;
                default:
                    fprintf(stderr, "BUG: Unhandled specifier-qualifier keyword %s\n", c_keyw_name[keyw]);
                    abort();
                    break;
            }
        } else if (typedef_name || comp) {
            pos_t pos;
            if (typedef_name) {
                pos = typedef_name->pos;
            } else {
                assert(comp);
                if (comp->tag == C_AST_TAG_SPEC_QUAL_ENUM) {
                    pos = comp->spec_qual_enum->keyw_pos;
                } else {
                    assert(comp->tag == C_AST_TAG_SPEC_QUAL_STRUCT);
                    pos = comp->spec_qual_struct->keyw_pos;
                }
            }
            cctx_diagnostic(cc->cctx, param->pos, DIAG_ERR, "Multiple types in specifier-qualifier list");
            cctx_diagnostic(cc->cctx, pos, DIAG_INFO, "Previous type in this list");
        } else if (param->tag == C_AST_TAG_SPEC_QUAL_ENUM || param->tag == C_AST_TAG_SPEC_QUAL_STRUCT) {
            comp = param;
        } else {
            assert(param->tag == C_AST_TAG_SPEC_QUAL_TYPEDEF);
            typedef_name = param->spec_qual_typedef;
        }
    }

    if (n_signed && n_unsigned) {
        cctx_diagnostic(cc->cctx, list->pos, DIAG_ERR, "Invalid combination of type specifiers");
        return C_TYPE_INVALID;
    }

    // C type parsing is messy, can't do much about that.
    if (comp) {
        c_comp_type_t *inner = c_compile_comp_spec(cc, comp, scope);
        if (!inner) {
            return C_TYPE_INVALID;
        }
        switch (comp->tag) {
            case C_AST_TAG_SPEC_QUAL_ENUM: type.prim = C_COMP_ENUM; break;
            case C_AST_TAG_SPEC_QUAL_STRUCT:
                type.prim = comp->spec_qual_struct->is_union ? C_COMP_UNION : C_COMP_STRUCT;
                break;
            case C_AST_TAG_SPEC_QUAL_KEYW:
            case C_AST_TAG_SPEC_QUAL_TYPEDEF: UNREACHABLE();
        }
        type.extra            = lilycc_calloc(1, sizeof(c_bigtype_t));
        type.extra->refcount  = 1;
        type.extra->comp_type = inner;

    } else if (typedef_name) {
        cir_typedef_t const *inner = cir_scope_lookup_typedef(scope, typedef_name->name);
        if (!inner) {
            if (cir_scope_lookup_value(scope, typedef_name->name)) {
                cctx_diagnostic(cc->cctx, typedef_name->pos, DIAG_ERR, "expected a typedef name");
            } else {
                cctx_diagnostic(cc->cctx, typedef_name->pos, DIAG_ERR, "use of undeclared identifier");
            }
            return C_TYPE_INVALID;
        }
        if (type.qual.val & inner->type.qual.val) {
            cctx_diagnostic(cc->cctx, list->pos, DIAG_WARN, "redundant items in specifier-qualifier list");
        }
        type.qual.val |= inner->type.qual.val;

        if (inner->type.extra) {
            atomic_fetch_add_explicit(&inner->type.extra->refcount, 1, memory_order_release);
        }
        type.extra = inner->type.extra;
        type.prim  = inner->type.prim;

    } else if (n_char) {
        if (n_unsigned) {
            type.prim = C_PRIM_UCHAR;
        } else if (n_signed) {
            type.prim = C_PRIM_SCHAR;
        } else {
            type.prim = C_PRIM_CHAR;
        }
        n_char--;
        if (n_signed) {
            n_signed--;
        }
        if (n_unsigned) {
            n_unsigned--;
        }
    } else if (n_short) {
        if (n_unsigned) {
            type.prim = C_PRIM_USHORT;
        } else {
            type.prim = C_PRIM_SSHORT;
        }
        n_short--;
        if (n_signed) {
            n_signed--;
        }
        if (n_unsigned) {
            n_unsigned--;
        }
        if (n_int) {
            n_int--;
        }
    } else if (n_int128) {
        if (n_unsigned) {
            type.prim = C_PRIM_U128;
        } else {
            type.prim = C_PRIM_S128;
        }
        n_int128--;
        if (n_signed) {
            n_signed--;
        }
        if (n_unsigned) {
            n_unsigned--;
        }
    } else if (n_long == 2) {
        if (n_unsigned) {
            type.prim = C_PRIM_ULLONG;
        } else {
            type.prim = C_PRIM_SLLONG;
        }
        n_long = 0;
        if (n_signed) {
            n_signed--;
        }
        if (n_unsigned) {
            n_unsigned--;
        }
        if (n_int) {
            n_int--;
        }
    } else if (n_long == 1) {
        if (n_unsigned) {
            type.prim = C_PRIM_ULONG;
        } else {
            type.prim = C_PRIM_SLONG;
        }
        n_long = 0;
        if (n_signed) {
            n_signed--;
        }
        if (n_unsigned) {
            n_unsigned--;
        }
        if (n_int) {
            n_int--;
        }
    } else if (n_int || n_unsigned || n_signed) {
        if (n_unsigned) {
            type.prim = C_PRIM_UINT;
        } else {
            type.prim = C_PRIM_SINT;
        }
        if (n_int) {
            n_int--;
        }
        if (n_signed) {
            n_signed--;
        }
        if (n_unsigned) {
            n_unsigned--;
        }
    } else if (n_float) {
        type.prim = C_PRIM_FLOAT;
        n_float--;
    } else if (n_double) {
        if (n_long) {
            type.prim = C_PRIM_LDOUBLE;
        } else {
            type.prim = C_PRIM_DOUBLE;
        }
        n_double--;
        n_long--;
    } else if (n_bool) {
        type.prim = C_PRIM_BOOL;
        n_bool--;
    } else if (n_void) {
        type.prim = C_PRIM_VOID;
        n_void--;
    } else {
        type.prim = C_PRIM_SINT;
    }

    if (n_long || n_int || n_short || n_char || n_float || n_double || n_void || n_bool || n_unsigned || n_signed
        || n_int128) {
        cctx_diagnostic(cc->cctx, list->pos, DIAG_ERR, "Invalid combination of type specifiers");
    }

    return type;
}

// Compile the type encoded by a declaration or type name.
// Returns a refcount ptr of `c_type_t` if successful.
c_type_opt_t c_compile_type(
    c_compiler_t         *cc,
    cir_scope_t          *scope,
    c_type_t              spec_qual_type,
    c_ast_decl_t const   *decl,
    c_ast_ident_t const **name_out
) {
    spec_qual_type.qual.s_typedef = 0;

    c_type_t cur = spec_qual_type;
    if (name_out) {
        *name_out = NULL;
    }

    while (1) {
        if (!decl) {
            return cur;

        } else if (decl->tag == C_AST_TAG_DECL_IDENT) {
            if (name_out) {
                *name_out = decl->decl_ident;
            }
            return cur;

        } else if (decl->tag == C_AST_TAG_DECL_FUNC) {
            c_func_type_t *func = lilycc_calloc(1, sizeof(c_func_type_t));
            func->returns       = cur;
            c_bigtype_t *extra  = lilycc_calloc(1, sizeof(c_bigtype_t));
            extra->refcount     = 1;
            extra->func_type    = func;
            c_type_t next       = {
                .extra = extra,
                .prim  = C_COMP_FUNCTION,
                .qual  = {.val = 0},
            };

            bool errors = false;
            for (size_t i = 0; i < decl->decl_func->params->items.len; i++) {
                c_ast_arg_def_t const *def  = decl->decl_func->params->items.arr[i];
                c_ast_ident_t const   *name = NULL;
                c_type_opt_t           type = c_compile_spec_qual_list(cc, def->spec_qual, scope);
                if (!c_type_is_valid(type)) {
                    errors = true;
                    continue;
                }
                if (type.qual.s_typedef) {
                    cctx_diagnostic(cc->cctx, def->spec_qual->pos, DIAG_ERR, "typedef not allowed here");
                    errors = true;
                }
                if (def->decl) {
                    // TODO: Parameter types declared this way actually need their own scope, as in standard C,
                    // declaring a struct or enum type in here will make it visible only inside a function.
                    // This quirk will be left in for the time being as standard C cannot meaningfully use such
                    // functions, as the type declared there cannot meaningfully be named.
                    type = c_compile_type(cc, scope, type, def->decl, &name);
                    if (!c_type_is_valid(type)) {
                        errors = true;
                        continue;
                    }
                    // In function parameter typess, arrays decay into pointers.
                    if (type.prim == C_COMP_ARRAY) {
                        type.prim = C_COMP_POINTER;
                    }
                }
                c_func_arg_t arg = {0};
                arg.type         = type;
                if (name) {
                    arg.name     = name->name;
                    arg.name_pos = name->pos;
                }
                vec_push(&func->args, arg);
            }

            if (func->args.len == 0 && cc->options.c_std < C_STD_C23) {
                next.extra->func_type->args_incomplete = true;
            } else if (func->args.len == 1 && func->args.arr[0].type.prim == C_PRIM_VOID) {
                if (func->args.arr[0].type.qual.val != 0) {
                    cctx_diagnostic(
                        cc->cctx,
                        decl->decl_func->params->items.arr[0]->pos,
                        DIAG_ERR,
                        "Qualifiers not allowed here"
                    );
                }
                c_type_delete(func->args.arr[0].type);
                vec_clear(&func->args);
            }

            for (size_t i = 0; i < func->args.len; i++) {
                if (func->args.arr[i].type.prim == C_PRIM_VOID) {
                    cctx_diagnostic(
                        cc->cctx,
                        decl->decl_func->params->items.arr[i]->pos,
                        DIAG_ERR,
                        "Argument type must not be void"
                    );
                    errors = true;
                }
            }

            if (errors) {
                for (size_t i = 0; i < func->args.len; i++) {
                    c_type_delete(func->args.arr[i].type);
                }
                c_type_delete(cur);
                return C_TYPE_INVALID;
            }

            decl = decl->decl_func->inner;
            cur  = next;

        } else if (decl->tag == C_AST_TAG_DECL_ARRAY) {
            uint64_t inner_size, inner_align;
            if (!c_type_get_size(cc, cur, &inner_size, &inner_align)) {
                cctx_diagnostic(cc->cctx, decl->pos, DIAG_ERR, "Array has incomplete element type");
                c_type_delete(cur);
                return C_TYPE_INVALID;
            }

            c_bigtype_t *extra = lilycc_calloc(1, sizeof(c_bigtype_t));
            extra->refcount    = 1;
            extra->inner       = cur;
            c_type_t next      = {
                .extra = extra,
                .prim  = C_COMP_ARRAY,
                .qual  = {.val = 0},
            };

            if (decl->decl_array->size) {
                // Compile constant expression.
                cir_expr_t *res = c_compile_expr(cc, scope, decl->decl_array->size);
                if (!res) {
                    c_type_delete(cur);
                    return C_TYPE_INVALID;
                }
                if (res->tag != CIR_EXPR_VALUE || res->value->tag != CIR_VALUE_CONST
                    || res->common.type.prim >= C_PRIM_FLOAT) {
                    cctx_diagnostic(
                        cc->cctx,
                        decl->decl_array->size->pos,
                        DIAG_ERR,
                        "Expected integer constant expression"
                    );
                    cir_expr_delete(res);
                    c_type_delete(cur);
                    return C_TYPE_INVALID;
                }

                // Check length bounds.
                bool       length_sign = c_prim_is_sint(cc->options.char_is_signed, res->common.type.prim);
                ir_const_t length      = ir_trim_const(res->value->iconst->iconst, length_sign);
                cir_expr_delete(res);
                if (length_sign
                    && ir_calc2(IR_OP2_slts, length, (ir_const_t){.prim_type = length.prim_type, .const128 = I128_ZERO})
                           .constl) {
                    char buf[40];
                    itoa128(neg128(length.const128), 0, buf);
                    cctx_diagnostic(
                        cc->cctx,
                        decl->decl_array->size->pos,
                        DIAG_ERR,
                        "Array length -%s is negative",
                        buf
                    );
                    c_type_delete(cur);
                    return C_TYPE_INVALID;
                } else if (
                    length.prim_type >= IR_PRIM_i32
                    && ir_calc2(
                           IR_OP2_sgtu,
                           length,
                           (ir_const_t){.prim_type = length.prim_type, .const128 = i128(INT32_MAX)}
                    )
                           .constl
                ) {
                    char buf[40];
                    itoa128(length.const128, 0, buf);
                    cctx_diagnostic(
                        cc->cctx,
                        decl->decl_array->size->pos,
                        DIAG_ERR,
                        "Array length %s exceeds implementation limits (%" PRId32 ")",
                        buf,
                        INT32_MAX
                    );
                    c_type_delete(cur);
                    return C_TYPE_INVALID;
                }

                extra->length = (int32_t)ir_cast(IR_PRIM_i32, length, false).constl;
            } else {
                extra->length = -1;
            }

            decl = decl->decl_array->inner;
            cur  = next;

        } else if (decl->tag == C_AST_TAG_DECL_PTR) {
            c_bigtype_t *extra = lilycc_calloc(1, sizeof(c_bigtype_t));
            extra->refcount    = 1;
            extra->inner       = cur;
            c_type_t next      = {
                .extra = extra,
                .prim  = C_COMP_POINTER,
                .qual  = {.val = 0},
            };

            // Add specifiers to pointer.
            vec_c_ast_spec_qual_t const *list = &decl->decl_ptr->spec_qual->items;
            for (size_t i = 0; i < list->len; i++) {
                assert(list->arr[i]->tag == C_AST_TAG_SPEC_QUAL_KEYW);
                if (list->arr[i]->spec_qual_keyw == C_KEYW_volatile) {
                    next.qual.q_volatile = true;
                } else if (list->arr[i]->spec_qual_keyw == C_KEYW_const) {
                    next.qual.q_const = true;
                } else if (list->arr[i]->spec_qual_keyw == C_KEYW__Atomic) {
                    next.qual.q_atomic = true;
                } else if (list->arr[i]->spec_qual_keyw == C_KEYW_restrict) {
                    next.qual.q_restrict = true;
                } else {
                    fprintf(stderr, "BUG: Unhandled pointer qualifier %s\n", c_keyw_name[list->arr[i]->spec_qual_keyw]);
                    abort();
                }
            }

            decl = decl->decl_ptr->inner;
            cur  = next;

        } else if (decl->tag == C_AST_TAG_DECL_GARBAGE) {
            c_type_delete(cur);
            return C_TYPE_INVALID;

        } else {
            abort();
        }
    }
}
