
// SPDX-FileCopyrightText: 2024-2025 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "compiler.h"
#include "ir_tokenizer.h"
#include "ir_types.h"
#include "testcase.h"
#include "tokenizer.h"



// Check identifier contents and termination around successive buffer capacities.
static int identifier_boundaries() {
    size_t const lengths[] = {1, 31, 32, 33, 63, 64, 65, 127, 128, 129};
    struct {
        char const    *prefix;
        char const    *suffix;
        ir_identtype_t kind;
    } const forms[] = {
        {"", "", IR_IDENT_BARE},
        {"%", "", IR_IDENT_LOCAL},
        {"<", ">", IR_IDENT_GLOBAL},
        {"$", "", IR_IDENT_REG},
    };
    for (size_t i = 0; i < sizeof(lengths) / sizeof(*lengths); i++) {
        char name[130];
        memset(name, 'n', lengths[i]);
        name[lengths[i]] = 0;
        for (size_t j = 0; j < sizeof(forms) / sizeof(*forms); j++) {
            char source[160];
            snprintf(source, sizeof(source), "%s%s%s\nvar\n", forms[j].prefix, name, forms[j].suffix);
            cctx_t      *cctx = cctx_create();
            srcfile_t   *file = srcfile_create(cctx, "identifier.lily_ir", source, strlen(source));
            tokenizer_t *from = ir_tkn_create(file);
            token_t      tkn  = tkn_next(from);
            TEST_ASSERT(tkn.type == TOKENTYPE_IDENT);
            TEST_ASSERT(tkn.subtype == (int)forms[j].kind);
            TEST_EXPECT_UINT(tkn.strval_len, lengths[i]);
            TEST_EXPECT_STR(tkn.strval, name);
            TEST_EXPECT_INT(tkn.strval[lengths[i]], 0);
            TEST_EXPECT_UINT((size_t)tkn.pos.len, strlen(forms[j].prefix) + lengths[i] + strlen(forms[j].suffix));
            tkn_delete(tkn);
            tkn = tkn_next(from);
            TEST_ASSERT(tkn.type == TOKENTYPE_EOL);
            tkn_delete(tkn);
            tkn = tkn_next(from);
            TEST_ASSERT(tkn.type == TOKENTYPE_KEYWORD && tkn.subtype == IR_KEYW_var);
            tkn_delete(tkn);
            TEST_EXPECT_UINT(cctx->n_err, 0u);
            tkn_ctx_delete(from);
            cctx_delete(cctx);
        }
    }
    TEST_OK();
}

// Positive i128 literals use the full unsigned bit-pattern range.
static int integer_literal_boundaries() {
    struct {
        char const *text;
        uint64_t    hi, lo;
        bool        warning;
        char const *warning_hex;
    } const cases[] = {
        {"i128'0", 0, 0, false, NULL},
        {"i128'1", 0, 1, false, NULL},
        {"i128'18446744073709551615", 0, UINT64_MAX, false, NULL},
        {"i128'18446744073709551616", 1, 0, false, NULL},
        {"i128'170141183460469231731687303715884105727", INT64_MAX, UINT64_MAX, false, NULL},
        {"i128'170141183460469231731687303715884105728", UINT64_C(0x8000000000000000), 0, false, NULL},
        {"i128'340282366920938463463374607431768211455", UINT64_MAX, UINT64_MAX, false, NULL},
        {"i128'0xffffffffffffffffffffffffffffffff", UINT64_MAX, UINT64_MAX, false, NULL},
        {"i128'0x1000000000000002a", 1, 42, false, NULL},
        {"i128'0x1_00000000_0000002a", 1, 42, false, NULL},
        {"i128'0b10000000000000000000000000000000000000000000000000000000000000000", 1, 0, false, NULL},
        {"i128'0o2000000000000000000000", 1, 0, false, NULL},
        {"i128'-1", UINT64_MAX, UINT64_MAX, false, NULL},
        {"i128'-170141183460469231731687303715884105728", UINT64_C(0x8000000000000000), 0, false, NULL},
        {"i128'340282366920938463463374607431768211456", 0, 0, true, "(0x0)"},
        {"i128'340282366920938463463374607431768211498", 0, 42, true, "(0x2a)"},
        {"i128'-170141183460469231731687303715884105729",
         INT64_MAX,
         UINT64_MAX,
         true,
         "(0x7fffffffffffffffffffffffffffffff)"},
        {"i8'255", 0, 255, false, NULL},
        {"i8'256", 0, 0, true, "(0x0)"},
        {"i64'0xffffffffffffffff", 0, UINT64_MAX, false, NULL},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
        cctx_t      *cctx = cctx_create();
        srcfile_t   *file = srcfile_create(cctx, "literal.lily_ir", cases[i].text, strlen(cases[i].text));
        tokenizer_t *from = ir_tkn_create(file);
        token_t      tkn  = tkn_next(from);
        TEST_ASSERT(tkn.type == TOKENTYPE_ICONST, "%s", cases[i].text);
        TEST_EXPECT_UINT(tkn.ivalh, cases[i].hi, "%s", cases[i].text);
        TEST_EXPECT_UINT(tkn.ival, cases[i].lo, "%s", cases[i].text);
        TEST_EXPECT_UINT(cctx->n_err, 0u, "%s", cases[i].text);
        TEST_EXPECT_UINT(cctx->diagnostics.len, (size_t)cases[i].warning, "%s", cases[i].text);
        if (cases[i].warning) {
            diagnostic_t const *diag = (diagnostic_t const *)cctx->diagnostics.head;
            TEST_ASSERT(diag->lvl == DIAG_WARN);
            TEST_ASSERT(strstr(diag->msg, cases[i].warning_hex), "%s: %s", cases[i].text, diag->msg);
        }
        tkn_delete(tkn);
        tkn = tkn_next(from);
        TEST_ASSERT(tkn.type == TOKENTYPE_EOF, "%s", cases[i].text);
        tkn_delete(tkn);
        tkn_ctx_delete(from);
        cctx_delete(cctx);
    }
    TEST_OK();
}

static int comments_at_eof() {
    struct {
        char const *source;
        bool        unterminated;
    } const cases[] = {
        {"//", false},
        {"// trailing comment", false},
        {"// trailing backslash\\", false},
        {"// continued\\\ncomment", false},
        {"// newline\n", false},
        {"/**/", false},
        {"/* closed comment */", false},
        {"/*", true},
        {"/*/", true},
        {"/* trailing star *", true},
        {"  /* multiline\ncomment", true},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
        cctx_t      *cctx = cctx_create();
        size_t       len  = strlen(cases[i].source);
        srcfile_t   *file = srcfile_create(cctx, "comment.lily_ir", cases[i].source, len);
        tokenizer_t *from = ir_tkn_create(file);
        token_t      tkn  = tkn_next(from);
        if (tkn.type == TOKENTYPE_EOL) {
            tkn_delete(tkn);
            tkn = tkn_next(from);
        }
        TEST_ASSERT(tkn.type == TOKENTYPE_EOF, "%s", cases[i].source);
        TEST_EXPECT_UINT((size_t)tkn.pos.off, len);
        tkn_delete(tkn);
        // Repeated EOF reads must remain finite and not repeat diagnostics.
        tkn = tkn_next(from);
        TEST_ASSERT(tkn.type == TOKENTYPE_EOF);
        tkn_delete(tkn);
        TEST_EXPECT_UINT(cctx->n_err, (size_t)cases[i].unterminated);
        TEST_EXPECT_UINT(cctx->diagnostics.len, (size_t)cases[i].unterminated);
        if (cases[i].unterminated) {
            diagnostic_t const *diag  = (diagnostic_t const *)cctx->diagnostics.head;
            size_t              start = (size_t)(strstr(cases[i].source, "/*") - cases[i].source);
            TEST_EXPECT_STR(diag->msg, "Unterminated block comment");
            TEST_EXPECT_UINT((size_t)diag->pos.off, start);
            TEST_EXPECT_UINT((size_t)diag->pos.len, len - start);
        }
        tkn_ctx_delete(from);
        cctx_delete(cctx);
    }
    TEST_OK();
}

static int dotted_identifiers() {
    char const *names[] = {".", "..", ".leading", "trailing.", "inner.dot", "many..dots."};
    struct {
        char const    *prefix, *suffix;
        ir_identtype_t kind;
    } const forms[] = {
        {"%", "", IR_IDENT_LOCAL},
        {"<", ">", IR_IDENT_GLOBAL},
        {"$", "", IR_IDENT_REG},
        {"", "", IR_IDENT_BARE},
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(*names); i++) {
        for (size_t j = 0; j < sizeof(forms) / sizeof(*forms); j++) {
            char source[64];
            snprintf(source, sizeof(source), "%s%s%s", forms[j].prefix, names[i], forms[j].suffix);
            cctx_t      *cctx = cctx_create();
            tokenizer_t *from = ir_tkn_create(srcfile_create(cctx, "dots.lily_ir", source, strlen(source)));
            token_t      tkn  = tkn_next(from);
            TEST_ASSERT(tkn.type == TOKENTYPE_IDENT);
            TEST_ASSERT(tkn.subtype == (int)forms[j].kind);
            TEST_EXPECT_STR(tkn.strval, names[i]);
            TEST_EXPECT_UINT((size_t)tkn.pos.len, strlen(source));
            tkn_delete(tkn);
            tkn = tkn_next(from);
            TEST_ASSERT(tkn.type == TOKENTYPE_EOF);
            tkn_delete(tkn);
            TEST_EXPECT_UINT(cctx->n_err, 0u);
            tkn_ctx_delete(from);
            cctx_delete(cctx);
        }
    }
    char const *invalid[] = {"%\nvar", "$\nvar", "<\nvar", "<name\nvar", "%", "$", "<"};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); i++) {
        cctx_t      *cctx = cctx_create();
        tokenizer_t *from = ir_tkn_create(srcfile_create(cctx, "bad-name.lily_ir", invalid[i], strlen(invalid[i])));
        token_t      tkn  = tkn_next(from);
        TEST_ASSERT(tkn.type == TOKENTYPE_GARBAGE);
        tkn_delete(tkn);
        tkn = tkn_next(from);
        TEST_ASSERT(tkn.type == TOKENTYPE_EOL || tkn.type == TOKENTYPE_EOF);
        tkn_delete(tkn);
        TEST_EXPECT_UINT(cctx->n_err, 1u);
        tkn_ctx_delete(from);
        cctx_delete(cctx);
    }
    TEST_OK();
}

int main() {
    TEST_RETRHOW(dotted_identifiers());
    TEST_RETRHOW(comments_at_eof());
    TEST_RETRHOW(integer_literal_boundaries());
    TEST_RETRHOW(identifier_boundaries());
    // clang-format off
    char const src[] =
    "function var\n"
    "i32'0xcafebabe\n"
    "// Line comment things\n"
    "/*\n"
    "Block comment things\n"
    "*/\n"
    "%localname\n"
    "varnota_keyword\n"
    "<globalname>\n"
    ",\n"
    "(\n"
    ")\n"
    "bool'?\n"
    ;
    // clang-format on

    // Create tokenizer context.
    cctx_t      *cctx    = cctx_create();
    srcfile_t   *srcfile = srcfile_create(cctx, "<test_ir_deserialize>.lily_ir", src, sizeof(src) - 1);
    tokenizer_t *tctx    = ir_tkn_create(srcfile);
    token_t      tkn;

#define ASSERT_TYPE(tokentype) TEST_ASSERT(tkn.type == tokentype, "%s", tokentype_name[tkn.type]) // NOLINT

#define EXPECT_EOL_TKN()                                                                                               \
    {                                                                                                                  \
        tkn = tkn_next(tctx);                                                                                          \
        ASSERT_TYPE(TOKENTYPE_EOL);                                                                                    \
        tkn_delete(tkn);                                                                                               \
        while (tkn_peek(tctx).type == TOKENTYPE_EOL) {                                                                 \
            tkn_delete(tkn_next(tctx));                                                                                \
        }                                                                                                              \
    }


    tkn = tkn_next(tctx); // function
    TEST_EXPECT_INT(tkn.pos.line, 0);
    TEST_EXPECT_INT(tkn.pos.col, 0);
    ASSERT_TYPE(TOKENTYPE_KEYWORD);
    TEST_EXPECT_INT(tkn.pos.len, 8);
    TEST_EXPECT_INT(tkn.subtype, IR_KEYW_function);
    tkn_delete(tkn);

    tkn = tkn_next(tctx); // var
    TEST_EXPECT_INT(tkn.pos.line, 0);
    TEST_EXPECT_INT(tkn.pos.col, 9);
    ASSERT_TYPE(TOKENTYPE_KEYWORD);
    TEST_EXPECT_INT(tkn.pos.len, 3);
    TEST_EXPECT_INT(tkn.subtype, IR_KEYW_var);
    tkn_delete(tkn);
    EXPECT_EOL_TKN();

    tkn = tkn_next(tctx); // i32'0xcafebabe
    TEST_EXPECT_INT(tkn.pos.line, 1);
    TEST_EXPECT_INT(tkn.pos.col, 0);
    ASSERT_TYPE(TOKENTYPE_ICONST);
    TEST_EXPECT_INT(tkn.pos.len, 14);
    TEST_EXPECT_INT(tkn.subtype, IR_PRIM_i32);
    TEST_EXPECT_INT((int)tkn.ival, (int)0xcafebabe);
    tkn_delete(tkn);
    EXPECT_EOL_TKN();

    tkn = tkn_next(tctx); // %localname
    TEST_EXPECT_INT(tkn.pos.line, 6);
    TEST_EXPECT_INT(tkn.pos.col, 0);
    ASSERT_TYPE(TOKENTYPE_IDENT);
    TEST_EXPECT_INT(tkn.pos.len, 10);
    TEST_EXPECT_INT(tkn.subtype, IR_IDENT_LOCAL);
    TEST_EXPECT_STR_L(tkn.strval, tkn.strval_len, "localname", 9u);
    tkn_delete(tkn);
    EXPECT_EOL_TKN();

    tkn = tkn_next(tctx); // varnota_keyword
    TEST_EXPECT_INT(tkn.pos.line, 7);
    TEST_EXPECT_INT(tkn.pos.col, 0);
    ASSERT_TYPE(TOKENTYPE_IDENT);
    TEST_EXPECT_INT(tkn.pos.len, 15);
    TEST_EXPECT_INT(tkn.subtype, IR_IDENT_BARE);
    TEST_EXPECT_STR_L(tkn.strval, tkn.strval_len, "varnota_keyword", 15u);
    tkn_delete(tkn);
    EXPECT_EOL_TKN();

    tkn = tkn_next(tctx); // <globalname>
    TEST_EXPECT_INT(tkn.pos.line, 8);
    TEST_EXPECT_INT(tkn.pos.col, 0);
    ASSERT_TYPE(TOKENTYPE_IDENT);
    TEST_EXPECT_INT(tkn.pos.len, 12);
    TEST_EXPECT_INT(tkn.subtype, IR_IDENT_GLOBAL);
    TEST_EXPECT_STR_L(tkn.strval, tkn.strval_len, "globalname", 10u);
    tkn_delete(tkn);
    EXPECT_EOL_TKN();

    tkn = tkn_next(tctx); // ,
    TEST_EXPECT_INT(tkn.pos.line, 9);
    TEST_EXPECT_INT(tkn.pos.col, 0);
    ASSERT_TYPE(TOKENTYPE_OTHER);
    TEST_EXPECT_INT(tkn.pos.len, 1);
    TEST_EXPECT_INT(tkn.subtype, IR_TKN_COMMA);
    tkn_delete(tkn);
    EXPECT_EOL_TKN();

    tkn = tkn_next(tctx); // (
    TEST_EXPECT_INT(tkn.pos.line, 10);
    TEST_EXPECT_INT(tkn.pos.col, 0);
    ASSERT_TYPE(TOKENTYPE_OTHER);
    TEST_EXPECT_INT(tkn.pos.len, 1);
    TEST_EXPECT_INT(tkn.subtype, IR_TKN_LPAR);
    tkn_delete(tkn);
    EXPECT_EOL_TKN();

    tkn = tkn_next(tctx); // )
    TEST_EXPECT_INT(tkn.pos.line, 11);
    TEST_EXPECT_INT(tkn.pos.col, 0);
    ASSERT_TYPE(TOKENTYPE_OTHER);
    TEST_EXPECT_INT(tkn.pos.len, 1);
    TEST_EXPECT_INT(tkn.subtype, IR_TKN_RPAR);
    tkn_delete(tkn);
    EXPECT_EOL_TKN();

    tkn = tkn_next(tctx); // bool'?
    TEST_EXPECT_INT(tkn.pos.line, 12);
    TEST_EXPECT_INT(tkn.pos.col, 0);
    ASSERT_TYPE(TOKENTYPE_OTHER);
    TEST_EXPECT_INT(tkn.pos.len, 6);
    TEST_EXPECT_INT(tkn.subtype, IR_TKN_UNDEF);
    TEST_ASSERT(tkn.ival == IR_PRIM_bool, "%s", ir_prim_name[tkn.ival]);
    tkn_delete(tkn);
    EXPECT_EOL_TKN();


    // Clean up.
    tkn_ctx_delete(tctx);
    cctx_delete(cctx);

    TEST_OK();
}
