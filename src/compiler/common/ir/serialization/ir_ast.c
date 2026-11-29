
// SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "ir_ast.h"

#include "arith128.h"
#include "ir_tokenizer.h"
#include "lilycc_malloc.h"

#include <stdio.h>


// Struct constructor functions.
#define IR_AST_META_STRUCT_DEF(name)                                                                                   \
    IR_AST_STRUCT_DEF_##name(IR_AST_IMPL_FUNCSIG, IR_AST_IMPL_FUNCSIG_FIELD, IR_AST_IMPL_FUNCSIG_CHILD)                \
        IR_AST_STRUCT_DEF_##name(IR_AST_IMPL_FUNCBODY, IR_AST_IMPL_FUNCBODY_FIELD, IR_AST_IMPL_FUNCBODY_CHILD)
#define IR_AST_IMPL_FUNCSIG(name, ...)                                                                                 \
    /* Construct a struct AST node. */                                                                                 \
    ir_ast_##name##_t *ir_ast_##name##_create(pos_t pos __VA_ARGS__) /* NOLINT */
#define IR_AST_IMPL_FUNCSIG_FIELD(parent, type, name) , type name
#define IR_AST_IMPL_FUNCSIG_CHILD(parent, type, name) IR_AST_IMPL_FUNCSIG_FIELD(parent, ir_ast_##type##_t *, name)
#define IR_AST_IMPL_FUNCBODY(name, ...)                                                                                \
    {                                                                                                                  \
        ir_ast_##name##_t *ast = lilycc_malloc(sizeof(ir_ast_##name##_t));                                             \
        ast->pos               = pos;                                                                                  \
        __VA_ARGS__                                                                                                    \
        return ast;                                                                                                    \
    }
#define IR_AST_IMPL_FUNCBODY_FIELD(parent, type, name) ast->name = name;
#define IR_AST_IMPL_FUNCBODY_CHILD(parent, type, name) IR_AST_IMPL_FUNCBODY_FIELD(parent, ir_ast_##type##_t *, name)
#include "ir_ast.inc"

// Union constructor functions.
#define IR_AST_UNION_DEF(name, ...) __VA_ARGS__
#define IR_AST_UNION_FIELD(parent, type, name, union_tag)                                                              \
    /* Construct a union AST node. */                                                                                  \
    ir_ast_##parent##_t *ir_ast_##parent##_create_##name(pos_t pos, type parent##_##name) {                            \
        ir_ast_##parent##_t *ast = lilycc_malloc(sizeof(ir_ast_##parent##_t));                                         \
        ast->pos                 = pos;                                                                                \
        ast->tag                 = IR_AST_TAG_##union_tag;                                                             \
        ast->parent##_##name     = parent##_##name;                                                                    \
        return ast;                                                                                                    \
    }
// Union constructor functions.
#define IR_AST_UNION_CHILD(parent, type, name, union_tag)                                                              \
    /* Construct a union AST node. */                                                                                  \
    ir_ast_##parent##_t *ir_ast_##parent##_create_##name(ir_ast_##type##_t *parent##_##name) {                         \
        ir_ast_##parent##_t *ast = lilycc_malloc(sizeof(ir_ast_##parent##_t));                                         \
        ast->pos                 = parent##_##name->pos;                                                               \
        ast->tag                 = IR_AST_TAG_##union_tag;                                                             \
        ast->parent##_##name     = parent##_##name;                                                                    \
        return ast;                                                                                                    \
    }
#include "ir_ast.inc"

// List constructor functions.
#define IR_AST_LIST_DEF(name)                                                                                          \
    /* Construct a list AST node. */                                                                                   \
    ir_ast_##name##_list_t *ir_ast_##name##_list_create(pos_t pos, vec_ir_ast_##name##_t items) {                      \
        ir_ast_##name##_list_t *ast = lilycc_malloc(sizeof(ir_ast_##name##_list_t));                                   \
        ast->pos                    = pos;                                                                             \
        ast->items                  = items;                                                                           \
        return ast;                                                                                                    \
    }
#include "ir_ast.inc"



// Indentation printing helper.
static void pindent(int indent, FILE *to) {
    while (indent) {
        fputs("  ", to);
        indent--;
    }
}

// String printing helper.
static void pir_ast_cstr_t(ir_ast_cstr_t const *value, int indent, FILE *to) {
    (void)indent;
    fputs(*value, to);
    fputc('\n', to);
}

// Position printing helper.
static void ppos_t(pos_t const *pos, int indent, FILE *to) {
    (void)indent;
    if (pos->srcfile) {
        fputs(pos->srcfile->path, to);
    } else {
        fputs("???", to);
    }
    fprintf(to, ":%d:%d (%lld bytes)\n", pos->line + 1, pos->col + 1, (long long)pos->len);
}

// IR primitive type printing helper.
static void pir_prim_t(ir_prim_t const *value, int indent, FILE *to) {
    (void)indent;
    fprintf(to, "%s\n", *value == IR_N_PRIM ? "inferred" : ir_prim_name[*value]);
}

// ABI extension preference printing helper.
static void pir_sign_t(ir_sign_t const *value, int indent, FILE *to) {
    (void)indent;
    switch (*value) {
        case IR_SIGN_AGNOSTIC: fputs("agnostic\n", to); break;
        case IR_SIGN_ZEROEXT: fputs("zeroext\n", to); break;
        case IR_SIGN_SIGNEXT: fputs("signext\n", to); break;
    }
}

// IR keyword printing helper.
static void pir_keyw_t(ir_keyw_t const *value, int indent, FILE *to) {
    (void)indent;
    fprintf(to, "%s\n", ir_keywords[*value]);
}

// Identifier kind printing helper.
static void pir_identtype_t(ir_identtype_t const *value, int indent, FILE *to) {
    (void)indent;
    switch (*value) {
        case IR_IDENT_GLOBAL: fputs("global\n", to); break;
        case IR_IDENT_LOCAL: fputs("local\n", to); break;
        case IR_IDENT_BARE: fputs("bare\n", to); break;
        case IR_IDENT_REG: fputs("register\n", to); break;
    }
}

// IR constant printing helper.
static void pir_const_t(ir_const_t const *value, int indent, FILE *to) {
    (void)indent;
    fprintf(to, "%s'", ir_prim_name[value->prim_type]);
    if (value->prim_type == IR_PRIM_f32) {
        fprintf(to, "%g\n", (double)value->constf32);
    } else if (value->prim_type == IR_PRIM_f64) {
        fprintf(to, "%g\n", value->constf64);
    } else {
        char buf[40];
        itoa128(value->const128, 0, buf);
        fprintf(to, "%s\n", buf);
    }
}

// Register number printing helper.
static void psize_t(size_t const *value, int indent, FILE *to) {
    (void)indent;
    fprintf(to, "%zu\n", *value);
}

// Bool printing helper.
static void pbool(bool const *value, int indent, FILE *to) {
    (void)indent;
    fputs(*value ? "true\n" : "false\n", to);
}

// Struct printing functions.
#define IR_AST_STRUCT_DEF(name, ...)                                                                                   \
    /* Debug-print the given AST node. */                                                                              \
    void ir_ast_##name##_dbg(ir_ast_##name##_t const *ast, int indent, FILE *to) {                                     \
        if (!ast) {                                                                                                    \
            fputs("NULL\n", to);                                                                                       \
            return;                                                                                                    \
        }                                                                                                              \
        indent++;                                                                                                      \
        fputs(#name "\n", to);                                                                                         \
        pindent(indent, to);                                                                                           \
        fputs("pos: ", to);                                                                                            \
        ppos_t(&ast->pos, indent, to);                                                                                 \
        __VA_ARGS__                                                                                                    \
    }
#define IR_AST_STRUCT_FIELD(parent, type, name)                                                                        \
    pindent(indent, to);                                                                                               \
    fputs(#name ": ", to);                                                                                             \
    p##type(&ast->name, indent, to);
#define IR_AST_STRUCT_CHILD(parent, type, name)                                                                        \
    if (ast->name) {                                                                                                   \
        pindent(indent, to);                                                                                           \
        fputs(#name ": ", to);                                                                                         \
        ir_ast_##type##_dbg(ast->name, indent, to);                                                                    \
    }
#include "ir_ast.inc"

// Union printing helpers.
#define IR_AST_UNION_DEF(name, ...)                                                                                    \
    /* Debug-print the given AST node. */                                                                              \
    void ir_ast_##name##_dbg(ir_ast_##name##_t const *ast, int indent, FILE *to) {                                     \
        if (!ast) {                                                                                                    \
            fputs("NULL\n", to);                                                                                       \
            return;                                                                                                    \
        }                                                                                                              \
        fputs(#name, to);                                                                                              \
        switch (ast->tag) { __VA_ARGS__ }                                                                              \
    }
#define IR_AST_UNION_FIELD(parent, type, name, union_tag)                                                              \
    case IR_AST_TAG_##union_tag:                                                                                       \
        indent++;                                                                                                      \
        fputc('\n', to);                                                                                               \
        pindent(indent, to);                                                                                           \
        fputs("pos: ", to);                                                                                            \
        ppos_t(&ast->pos, indent, to);                                                                                 \
        pindent(indent, to);                                                                                           \
        fputs(#parent "_" #name ": ", to);                                                                             \
        p##type(&ast->parent##_##name, indent, to);                                                                    \
        break;
#define IR_AST_UNION_CHILD(parent, type, name, union_tag)                                                              \
    case IR_AST_TAG_##union_tag:                                                                                       \
        fputc(' ', to);                                                                                                \
        ir_ast_##type##_dbg(ast->parent##_##name, indent, to);                                                         \
        break;
#include "ir_ast.inc"

// List printing helpers.
#define IR_AST_LIST_DEF(name)                                                                                          \
    /* Debug-print the given AST node. */                                                                              \
    void ir_ast_##name##_list_dbg(ir_ast_##name##_list_t const *ast, int indent, FILE *to) {                           \
        indent++;                                                                                                      \
        if (!ast) {                                                                                                    \
            fputs("NULL\n", to);                                                                                       \
            return;                                                                                                    \
        }                                                                                                              \
        fputs(#name "_list\n", to);                                                                                    \
        pindent(indent, to);                                                                                           \
        fputs("pos: ", to);                                                                                            \
        ppos_t(&ast->pos, indent, to);                                                                                 \
        for (size_t i = 0; i < ast->items.len; i++) {                                                                  \
            pindent(indent, to);                                                                                       \
            fprintf(to, "%zu: ", i);                                                                                   \
            ir_ast_##name##_dbg(ast->items.arr[i], indent, to);                                                        \
        }                                                                                                              \
    }
#include "ir_ast.inc"



// String deletion helper.
static void delir_ast_cstr_t(ir_ast_cstr_t value) {
    lilycc_free(value);
}

static void delpos_t(pos_t value) {
    (void)value;
}
static void delsize_t(size_t value) {
    (void)value;
}
static void delir_prim_t(ir_prim_t value) {
    (void)value;
}
static void delir_sign_t(ir_sign_t value) {
    (void)value;
}
static void delir_keyw_t(ir_keyw_t value) {
    (void)value;
}
static void delir_identtype_t(ir_identtype_t value) {
    (void)value;
}
static void delir_const_t(ir_const_t value) {
    (void)value;
}
static void delbool(bool value) {
    (void)value;
}

// Struct deletion functions.
#define IR_AST_STRUCT_DEF(name, ...)                                                                                   \
    /* Destroy an AST node. */                                                                                         \
    void ir_ast_##name##_delete(ir_ast_##name##_t *ast) {                                                              \
        if (!ast) {                                                                                                    \
            return;                                                                                                    \
        }                                                                                                              \
        __VA_ARGS__                                                                                                    \
        lilycc_free(ast);                                                                                              \
    }
#define IR_AST_STRUCT_FIELD(parent, type, name) del##type(ast->name);
#define IR_AST_STRUCT_CHILD(parent, type, name)                                                                        \
    if (ast->name) {                                                                                                   \
        ir_ast_##type##_delete(ast->name);                                                                             \
    }
#include "ir_ast.inc"

// Union deletion functions.
#define IR_AST_UNION_DEF(name, ...)                                                                                    \
    /* Destroy an AST node. */                                                                                         \
    void ir_ast_##name##_delete(ir_ast_##name##_t *ast) {                                                              \
        if (!ast) {                                                                                                    \
            return;                                                                                                    \
        }                                                                                                              \
        switch (ast->tag) { __VA_ARGS__ }                                                                              \
        lilycc_free(ast);                                                                                              \
    }
#define IR_AST_UNION_FIELD(parent, type, name, union_tag)                                                              \
    case IR_AST_TAG_##union_tag: del##type(ast->parent##_##name); break;
#define IR_AST_UNION_CHILD(parent, type, name, union_tag)                                                              \
    case IR_AST_TAG_##union_tag: ir_ast_##type##_delete(ast->parent##_##name); break;
#include "ir_ast.inc"

// List deletion functions.
#define IR_AST_LIST_DEF(name)                                                                                          \
    /* Destroy an AST node. */                                                                                         \
    void ir_ast_##name##_list_delete(ir_ast_##name##_list_t *ast) {                                                    \
        if (!ast) {                                                                                                    \
            return;                                                                                                    \
        }                                                                                                              \
        for (size_t i = 0; i < ast->items.len; i++) {                                                                  \
            ir_ast_##name##_delete(ast->items.arr[i]);                                                                 \
        }                                                                                                              \
        vec_clear(&ast->items);                                                                                        \
        lilycc_free(ast);                                                                                              \
    }
#include "ir_ast.inc"
