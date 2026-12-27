
// SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "compiler.inc"

static char const fixed_source[] = "long convert(unsigned, char);\n"
                                   "char *find(char data[8], int key);\n"
                                   "void visit(int (*callback)(char)) {}\n"
                                   "void reset() {}\n";

static int check_function_types(cir_trans_unit_t const *cir) {
    TEST_EXPECT_UINT(cir->units.len, 4u);
    cir_unit_t *const *units = cir->units.arr;

    TEST_ASSERT(units[0]->tag == CIR_UNIT_DECL);
    TEST_EXPECT_INT(units[0]->decl->type.prim, C_COMP_FUNCTION);
    c_func_type_t const *convert = units[0]->decl->type.extra->func_type;
    TEST_EXPECT_INT(convert->returns.prim, C_PRIM_SLONG);
    TEST_EXPECT_UINT(convert->args.len, 2u);
    TEST_EXPECT_INT(convert->args.arr[0].type.prim, C_PRIM_UINT);
    TEST_EXPECT_INT(convert->args.arr[1].type.prim, C_PRIM_CHAR);
    TEST_ASSERT(!convert->args.arr[0].name && !convert->args.arr[1].name);

    // Array parameters adjust to pointers.
    TEST_ASSERT(units[1]->tag == CIR_UNIT_DECL);
    TEST_EXPECT_INT(units[1]->decl->type.prim, C_COMP_FUNCTION);
    c_func_type_t const *find = units[1]->decl->type.extra->func_type;
    TEST_EXPECT_INT(find->returns.prim, C_COMP_POINTER);
    TEST_EXPECT_INT(find->returns.extra->inner.prim, C_PRIM_CHAR);
    TEST_EXPECT_UINT(find->args.len, 2u);
    TEST_EXPECT_INT(find->args.arr[0].type.prim, C_COMP_POINTER);
    TEST_EXPECT_INT(find->args.arr[0].type.extra->inner.prim, C_PRIM_CHAR);
    TEST_EXPECT_INT(find->args.arr[1].type.prim, C_PRIM_SINT);

    TEST_ASSERT(units[2]->tag == CIR_UNIT_FUNC);
    TEST_EXPECT_INT(units[2]->func->type.prim, C_COMP_FUNCTION);
    c_func_type_t const *visit = units[2]->func->type.extra->func_type;
    TEST_EXPECT_INT(visit->returns.prim, C_PRIM_VOID);
    TEST_EXPECT_UINT(visit->args.len, 1u);
    TEST_EXPECT_STR(visit->args.arr[0].name, "callback");
    TEST_EXPECT_INT(visit->args.arr[0].type.prim, C_COMP_POINTER);
    c_type_t callback = visit->args.arr[0].type.extra->inner;
    TEST_EXPECT_INT(callback.prim, C_COMP_FUNCTION);
    TEST_EXPECT_INT(callback.extra->func_type->returns.prim, C_PRIM_SINT);
    TEST_EXPECT_UINT(callback.extra->func_type->args.len, 1u);
    TEST_EXPECT_INT(callback.extra->func_type->args.arr[0].type.prim, C_PRIM_CHAR);

    TEST_ASSERT(units[3]->tag == CIR_UNIT_FUNC);
    TEST_EXPECT_INT(units[3]->func->type.prim, C_COMP_FUNCTION);
    c_func_type_t const *reset = units[3]->func->type.extra->func_type;
    TEST_EXPECT_INT(reset->returns.prim, C_PRIM_VOID);
    TEST_EXPECT_UINT(reset->args.len, 0u);
    TEST_OK();
}

typedef struct {
    cir_unit_tag_t tag;
    bool           incomplete;
    size_t         count;
} signature_t;

static int check_signature(cir_trans_unit_t const *cir, signature_t expected) {
    TEST_EXPECT_UINT(cir->units.len, 1u);
    cir_unit_t const *unit = cir->units.arr[0];
    TEST_EXPECT_INT(unit->tag, expected.tag);
    c_type_t type = expected.tag == CIR_UNIT_FUNC ? unit->func->type : unit->decl->type;
    TEST_EXPECT_INT(type.prim, C_COMP_FUNCTION);
    c_func_type_t const *func = type.extra->func_type;
    TEST_EXPECT_INT(func->returns.prim, C_PRIM_VOID);
    TEST_EXPECT_BOOL(func->args_incomplete, expected.incomplete);
    TEST_EXPECT_UINT(func->args.len, expected.count);
    if (expected.count) {
        TEST_EXPECT_INT(func->args.arr[0].type.prim, C_PRIM_SINT);
    }
    TEST_OK();
}

static int check_source(char const *source, long standard, signature_t const *expected) {
    c_options_t options  = c_test_options;
    options.c_std        = standard;
    cctx_t       *cctx   = cctx_create();
    srcfile_t    *src    = srcfile_create(cctx, "<function_types>", source, strlen(source));
    c_compiler_t *cc     = c_compiler_create(cctx, options);
    tokenizer_t  *tkn    = c_tokenizer_create(cc, src, false);
    c_parser_t   *parser = c_parser_create(cc, tkn);
    int           res    = 1;

    c_ast_def_list_t *ast = c_parse(parser);
    if (!c_compiler_test_diagnostics(cctx)) {
        cir_trans_unit_t *cir = c_compile(cc, ast);
        if (!c_compiler_test_diagnostics(cctx) && cir) {
            res = expected ? check_signature(cir, *expected) : check_function_types(cir);
        }
        if (cir) {
            cir_trans_unit_delete(cir);
        }
    }

    c_ast_def_list_delete(ast);
    c_parser_delete(parser);
    c_compiler_delete(cc);
    cctx_delete(cctx);
    if (res) {
        fprintf(stderr, "Failed under %ld: %s\n", standard, source);
    }
    return res;
}

static int check_failed_definition(void) {
    char const             source[] = "void f(void) { goto missing; }";
    cctx_t                *ctx      = cctx_create();
    srcfile_t             *src      = srcfile_create(ctx, "<failed definition>", source, strlen(source));
    c_compiler_t          *cc       = c_compiler_create(ctx, c_test_options);
    c_parser_t            *parser   = c_parser_create(cc, c_tokenizer_create(cc, src, false));
    c_ast_def_list_t      *ast      = c_parse(parser);
    cir_trans_unit_t      *cir      = ctx->diagnostics.len ? NULL : c_compile(cc, ast);
    cir_scope_val_t const *entry    = cir ? cir_scope_lookup_value(cir->scope, "f") : NULL;
    int failed = ctx->diagnostics.len != 1 || !entry || entry->tag != CIR_SCOPE_VAL_DECL || cir->units.len != 1
                 || cir->units.arr[0]->tag != CIR_UNIT_DECL || entry->decl != cir->units.arr[0]->decl
                 || entry->decl->type.extra->refcount != 1;
    if (failed)
        fprintf(stderr, "Failed definition did not retain its declaration\n");
    if (cir)
        cir_trans_unit_delete(cir);
    c_ast_def_list_delete(ast);
    c_parser_delete(parser);
    c_compiler_delete(cc);
    cctx_delete(ctx);
    return failed;
}

int main() {
    int failed = check_source(fixed_source, C_STD_C23, NULL);

    signature_t decl = {.tag = CIR_UNIT_DECL};
    signature_t def  = {.tag = CIR_UNIT_FUNC};

    // Empty declarations leave parameters unspecified before C23.
    decl.incomplete  = true;
    failed          += check_source("void f();", C_STD_C17, &decl);
    decl.incomplete  = false;
    failed          += check_source("void f();", C_STD_C23, &decl);
    failed          += check_source("void f(void);", C_STD_C17, &decl);
    failed          += check_source("void f(void) {}", C_STD_C17, &def);

    failed += check_source("void f(void) { f(); }", C_STD_C23, &def);
    failed += check_failed_definition();

    return failed;
}
