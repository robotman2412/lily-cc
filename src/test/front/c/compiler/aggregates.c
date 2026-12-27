
// SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "compiler.inc"

#include <inttypes.h>

static void dump_diff(uint8_t const *expected, uint8_t const *actual, uint64_t size) {
    fprintf(stderr, "Offset    Expected                   Actual\n");
    for (uint64_t i = 0; i < size; i += 8) {
        uint64_t n = size - i < 8 ? size - i : 8;
        if (!memcmp(expected + i, actual + i, n))
            continue;
        fprintf(stderr, "%08" PRIx64 "  ", i);
        for (uint64_t j = 0; j < 8; j++) {
            if (j < n)
                fprintf(stderr, "%02x ", expected[i + j]);
            else
                fprintf(stderr, "   ");
        }
        fprintf(stderr, " | ");
        for (uint64_t j = 0; j < n; j++) fprintf(stderr, "%02x ", actual[i + j]);
        fprintf(stderr, "\n");
    }
}

static int c_compiler_test_aggregates(
    char const *name, char const *source, uint64_t size, uint64_t align, uint8_t const *blob
) {
    cctx_t           *ctx    = cctx_create();
    srcfile_t        *src    = srcfile_create(ctx, name, source, strlen(source));
    c_compiler_t     *cc     = c_compiler_create(ctx, c_test_options);
    c_parser_t       *parser = c_parser_create(cc, c_tokenizer_create(cc, src, false));
    c_ast_def_list_t *ast    = c_parse(parser);
    cir_trans_unit_t *cir    = ctx->diagnostics.len ? NULL : c_compile(cc, ast);
    int               failed = 1;

    if (c_compiler_test_diagnostics_errors(ctx))
        goto done;
    if (!cir || cir->units.len != 1 || cir->units.arr[0]->tag != CIR_UNIT_DECL) {
        fprintf(stderr, "%s: expected one declaration\n", name);
        goto done;
    }
    cir_decl_t *decl = cir->units.arr[0]->decl;
    cir_expr_t *init = decl->init;
    if (!init || init->tag != CIR_EXPR_VALUE || init->value->tag != CIR_VALUE_COMP_CONST) {
        fprintf(stderr, "%s: expected a comp_const initializer\n", name);
        goto done;
    }
    uint64_t actual_size, actual_align;
    if (!c_type_get_size(cc, decl->type, &actual_size, &actual_align)) {
        fprintf(stderr, "%s: incomplete declaration type\n", name);
        goto done;
    }
    if (actual_size != size || actual_align != align) {
        fprintf(
            stderr,
            "%s: expected size %" PRIu64 " and alignment %" PRIu64 ", got %" PRIu64 " and %" PRIu64 "\n",
            name,
            size,
            align,
            actual_size,
            actual_align
        );
        goto done;
    }
    uint8_t const *actual = init->value->comp_const->blob;
    if (memcmp(blob, actual, size) != 0) {
        fprintf(stderr, "%s: initializer bytes differ\n", name);
        dump_diff(blob, actual, size);
        goto done;
    }
    failed = 0;

done:
    if (cir)
        cir_trans_unit_delete(cir);
    c_ast_def_list_delete(ast);
    c_parser_delete(parser);
    c_compiler_delete(cc);
    cctx_delete(ctx);
    return failed;
}

static int check_array_literal(char const *source, int32_t length, size_t size, uint8_t const *expected) {
    cctx_t       *ctx    = cctx_create();
    srcfile_t    *src    = srcfile_create(ctx, "<array literal>", source, strlen(source));
    c_compiler_t *cc     = c_compiler_create(ctx, c_test_options);
    c_parser_t   *parser = c_parser_create(cc, c_tokenizer_create(cc, src, false));
    c_ast_expr_t *ast    = c_parse_expr(parser);
    cir_scope_t  *scope  = cir_scope_create(CIR_SCOPE_GLOBAL, NULL);
    cir_expr_t   *expr   = ctx->diagnostics.len ? NULL : c_compile_expr(cc, scope, ast);
    uint64_t      actual_size, align;
    int           failed = c_compiler_test_diagnostics(ctx) || !expr || expr->tag != CIR_EXPR_VALUE
                           || expr->value->tag != CIR_VALUE_COMP_CONST || expr->common.type.prim != C_COMP_ARRAY
                           || expr->common.type.extra->length != length
                           || !c_type_get_size(cc, expr->common.type, &actual_size, &align) || actual_size != size;
    if (failed) {
        fprintf(stderr, "Unexpected array literal type or value for %s\n", source);
    } else if (memcmp(expected, expr->value->comp_const->blob, size) != 0) {
        dump_diff(expected, expr->value->comp_const->blob, size);
        failed = 1;
    }
    if (expr)
        cir_expr_delete(expr);
    cir_scope_delete(scope);
    c_ast_expr_delete(ast);
    c_parser_delete(parser);
    c_compiler_delete(cc);
    cctx_delete(ctx);
    return failed;
}

static int check_decl_conversion(char const *source, bool expect_error) {
    cctx_t           *ctx    = cctx_create();
    srcfile_t        *src    = srcfile_create(ctx, "<conversion>", source, strlen(source));
    c_compiler_t     *cc     = c_compiler_create(ctx, c_test_options);
    c_parser_t       *parser = c_parser_create(cc, c_tokenizer_create(cc, src, false));
    c_ast_def_list_t *ast    = c_parse(parser);
    cir_trans_unit_t *cir    = ctx->diagnostics.len ? NULL : c_compile(cc, ast);
    bool              error  = false;
    dlist_foreach_node(diagnostic_t, diag, &ctx->diagnostics) {
        error |= diag->lvl == DIAG_ERR;
    }
    int failed = !cir || error != expect_error;
    if (!failed && !expect_error) {
        cir_decl_t *decl
            = cir->units.len == 1 && cir->units.arr[0]->tag == CIR_UNIT_DECL ? cir->units.arr[0]->decl : NULL;
        failed = !decl || !decl->init || !c_type_is_identical(decl->type, decl->init->common.type, false);
    }
    if (failed)
        fprintf(stderr, "Unexpected initializer conversion for %s\n", source);
    if (cir)
        cir_trans_unit_delete(cir);
    c_ast_def_list_delete(ast);
    c_parser_delete(parser);
    c_compiler_delete(cc);
    cctx_delete(ctx);
    return failed;
}

int main(void) {
    int failed = 0;

    failed += check_array_literal("(int[]){}", 0, 0, (uint8_t[]){});
    failed += check_array_literal("(int[][2]){}", 0, 0, (uint8_t[]){});
    failed += check_array_literal("(int[]){1, 2, 3}", 3, 12, (uint8_t[]){1, 0, 0, 0, 2, 0, 0, 0, 3, 0, 0, 0});
    failed += check_array_literal("(char[]){[3] = 4, 5, [1] = 2}", 5, 5, (uint8_t[]){0, 2, 0, 4, 5});
    failed += check_array_literal("(char[][2]){1, 2, 3}", 2, 4, (uint8_t[]){1, 2, 3, 0});

    failed += check_decl_conversion("short n = 42;", false);
    failed += check_decl_conversion("char *p = \"abc\";", false);
    failed += check_decl_conversion("int a[] = (short[]){1, 2};", true);
    failed += check_decl_conversion("int a[2] = 42;", true);

    failed += c_compiler_test_aggregates("<string>", "char s[] = \"abc\";", 4, 1, (uint8_t[]){'a', 'b', 'c', 0});
    failed += c_compiler_test_aggregates("<string utf-8>", "char s[] = \"\\u0100\";", 3, 1, (uint8_t[]){0xc4, 0x80, 0});
    failed += c_compiler_test_aggregates("<literal>", "short a[] = (short[]){1, 2};", 4, 2, (uint8_t[]){1, 0, 2, 0});
    failed += c_compiler_test_aggregates("<inferred>", "short a[] = {1, 2};", 4, 2, (uint8_t[]){1, 0, 2, 0});

    // Straight-forward initialization.
    failed += c_compiler_test_aggregates(
        "<straight-forward array>",
        "short a[3] = {0x1234, -2};",
        6,
        2,
        (uint8_t[]){0x34, 0x12, 0xfe, 0xff, 0, 0}
    );
    failed += c_compiler_test_aggregates(
        "<straight-forward struct>",
        "struct { short a; int b; short c; } s = {.a = 1, .b = 0x12345678, .c = 3};",
        12,
        4,
        (uint8_t[]){1, 0, 0, 0, 0x78, 0x56, 0x34, 0x12, 3, 0, 0, 0}
    );
    failed += c_compiler_test_aggregates(
        "<straight-forward union>",
        "union { short a; int b; } u = {0xabcd1234};",
        4,
        4,
        (uint8_t[]){0x34, 0x12, 0, 0}
    );

    failed += c_compiler_test_aggregates(
        "<nested positional struct>",
        "struct { int a; struct { int x; int y; } b; int c; } s = {1, 2, 3, 4};",
        16,
        4,
        (uint8_t[]){1, 0, 0, 0, 2, 0, 0, 0, 3, 0, 0, 0, 4, 0, 0, 0}
    );

    // Out-of-order initialization.
    failed += c_compiler_test_aggregates(
        "<out-of-order array>",
        "short a[3] = {[1] = -2, [0] = 0x1234};",
        6,
        2,
        (uint8_t[]){0x34, 0x12, 0xfe, 0xff, 0, 0}
    );
    failed += c_compiler_test_aggregates(
        "<out-of-order struct>",
        "struct { short a; int b; short c; } s = {.b = 0x12345678, .a = 1,  .c = 3};",
        12,
        4,
        (uint8_t[]){1, 0, 0, 0, 0x78, 0x56, 0x34, 0x12, 3, 0, 0, 0}
    );

    // If you ever do what this next case covers in the real world, shame on you.
    // clang-format off
    failed += c_compiler_test_aggregates(
        "<crime against struct>",
        "struct {\n"        // Offsets:
        "  int a;\n"        // 0-3
        "  struct {\n"
        "    char a;\n"     // 4     
        "    char b[2];\n"  // 5-6
        "  } b;\n"          // 4-6
        "  short c;\n"      // 8-9
        "  int d[2];\n"     // 12-19
        "  union {\n"
        "    _Bool a;\n"    // 20 or 22
        "    short b;\n"    // 20-21 or 22-23
        "  } e[2];\n"       // 20-23
        "  int f;\n"        // 24-27
        "} s = {\n"
        "  0xcafebabe,\n"
        "  .e[0].b = 0x3333,\n"
        "  .e[1].b = 0x4444,\n"
        "  .b.b[0] = 0xcc,\n"
        "  0xdd,\n"
        "  .d = {\n"
        "    0xf00dbabe,\n"
        "    0xdeadbeef,\n"
        "  },\n"
        "  9999999999999,\n"
        "};\n",
        28,
        4,
        (uint8_t[]){
            0xbe, 0xba, 0xfe, 0xca, // a
            0x00,                   // b.a
            0xcc,                   // b.b[0]
            0xdd,                   // b.b[1]
            0x00,                   // (padding)
            0x00, 0x00,             // c
            0x00, 0x00,             // (padding)
            0xbe, 0xba, 0x0d, 0xf0, // d[0]
            0xef, 0xbe, 0xad, 0xde, // d[1]
            0x01, 0x33,             // e[0]
            0x44, 0x44,             // e[1]
            0x00, 0x00, 0x00, 0x00, // f
        }
    );
    // clang-format on

    return failed;
}
