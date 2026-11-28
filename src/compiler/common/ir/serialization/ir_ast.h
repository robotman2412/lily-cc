
// SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#pragma once



#include "compiler.h"
#include "ir_tokenizer.h"
#include "ir_types.h"
#include "vec.h"



// Constructors take ownership of strings, children, and vector storage.
// Positions borrow their source files, which must outlive the AST.
// Deletion accepts NULL; optional children may be NULL.

// Needed a `char *` type but also for it to be one identifier.
typedef char *ir_ast_cstr_t;



// Union tags.
#define IR_AST_UNION_DEF(name, ...)                       typedef enum { __VA_ARGS__ } ir_ast_##name##_tag_t;
#define IR_AST_UNION_FIELD(parent, type, name, union_tag) IR_AST_TAG_##union_tag,
#include "ir_ast.inc"

// Forward declarations.
#define IR_AST_DEF(name) typedef struct ir_ast_##name ir_ast_##name##_t;
#include "ir_ast.inc"

// Vector definitions.
#define IR_AST_LIST_DEF(name) VEC_TYPE_DEF(vec_ir_ast_##name##_t, ir_ast_##name##_t *)
#include "ir_ast.inc"

// Struct declarations.
#define IR_AST_STRUCT_DEF(name, ...)                                                                                   \
    struct ir_ast_##name {                                                                                             \
        /* Combined AST node position. */                                                                              \
        pos_t pos;                                                                                                     \
        __VA_ARGS__                                                                                                    \
    };
#define IR_AST_STRUCT_FIELD(parent, type, name) type name;
#include "ir_ast.inc"

// Union declarations.
#define IR_AST_UNION_DEF(name, ...)                                                                                    \
    struct ir_ast_##name {                                                                                             \
        /* Combined AST node position. */                                                                              \
        pos_t                 pos;                                                                                     \
        /* Union tag. */                                                                                               \
        ir_ast_##name##_tag_t tag;                                                                                     \
        union {                                                                                                        \
            __VA_ARGS__                                                                                                \
        };                                                                                                             \
    };
#define IR_AST_UNION_FIELD(parent, type, name, union_tag) type parent##_##name;
#include "ir_ast.inc"

// List declarations.
#define IR_AST_LIST_DEF(name)                                                                                          \
    struct ir_ast_##name##_list {                                                                                      \
        /* Combined AST node position. */                                                                              \
        pos_t                 pos;                                                                                     \
        vec_ir_ast_##name##_t items;                                                                                   \
    };
#include "ir_ast.inc"



// Struct constructor functions.
#define IR_AST_STRUCT_DEF(name, ...)                                                                                   \
    /* Construct a struct AST node. */                                                                                 \
    ir_ast_##name##_t *ir_ast_##name##_create(pos_t pos __VA_ARGS__);
#define IR_AST_STRUCT_FIELD(parent, type, name) , type name
#include "ir_ast.inc"

// Union constructor functions.
#define IR_AST_UNION_DEF(name, ...) __VA_ARGS__
#define IR_AST_UNION_FIELD(parent, type, name, union_tag)                                                              \
    /* Construct a union AST node. */                                                                                  \
    ir_ast_##parent##_t *ir_ast_##parent##_create_##name(pos_t pos, type parent##_##name);
// Union constructor functions.
#define IR_AST_UNION_CHILD(parent, type, name, union_tag)                                                              \
    /* Construct a union AST node. */                                                                                  \
    ir_ast_##parent##_t *ir_ast_##parent##_create_##name(ir_ast_##type##_t *parent##_##name);
#include "ir_ast.inc"

// List constructor functions.
#define IR_AST_LIST_DEF(name)                                                                                          \
    /* Construct a list AST node. */                                                                                   \
    ir_ast_##name##_list_t *ir_ast_##name##_list_create(pos_t pos, vec_ir_ast_##name##_t items);
#include "ir_ast.inc"

// Common function declarations.
#define IR_AST_DEF(name)                                                                                               \
    /* Debug-print the given AST node. */                                                                              \
    void ir_ast_##name##_dbg(ir_ast_##name##_t const *ast, int indent, FILE *to);                                      \
    /* Destroy an AST node. */                                                                                         \
    void ir_ast_##name##_delete(ir_ast_##name##_t *ast);
#include "ir_ast.inc"
