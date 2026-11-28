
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

int main() {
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
