// SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "ir_parser.h"
#include "lilycc_malloc.h"
#include "testcase.h"

static char const *const reg_names[] = {
    [0]  = "zero",
    [3]  = "scratch",
    [4]  = "result",
    [12] = "arg",
    [13] = "unavailable",
};
static backend_profile_t const profile = {.gpr_count = 13, .gpr_names = reg_names};

static tokenizer_t *tokenize(cctx_t *cctx, char const *source) {
    return ir_tkn_create(srcfile_create(cctx, "parser.lily_ir", source, strlen(source)));
}

static int valid() {
    char const         source[] = "\nssa_function <sample>\n"
                                  "var %a i32\n"
                                  "var %flag bool\n"
                                  "frame %frame i64'32 i64'8\n"
                                  "arg %a\n"
                                  "arg struct %frame\n"
                                  "entry %entry\n"
                                  "code %entry\n"
                                  "%a = add i32'-3, i32'7\n"
                                  "%a = comb %entry %a, %next i32'4, %other i32'?\n"
                                  "struct %frame, $arg = call (<callee>), struct %frame, $zero\n"
                                  "%a = load (i32 %frame - i64'8)\n"
                                  "%a = load (i32 i64'42)\n"
                                  "%a = load (%a + i64'4)\n"
                                  "mark_used true, false, i64'42\n"
                                  "return %a\n\n"
                                  "function <empty>\n";
    cctx_t            *cctx     = cctx_create();
    tokenizer_t       *from     = tokenize(cctx, source);
    ir_ast_function_t *func     = ir_parse_func(from, &profile);
    TEST_ASSERT(func);
    TEST_EXPECT_UINT(cctx->n_err, 0u);
    TEST_EXPECT_STR(func->name->name, "sample");
    TEST_EXPECT_BOOL(func->is_ssa, true);
    TEST_EXPECT_INT(func->keyword_pos.line, 1);
    TEST_EXPECT_INT(func->pos.line, 1);
    TEST_EXPECT_UINT(func->stmts->items.len, 15u);
    ir_ast_stmt_t **stmts = func->stmts->items.arr;
    TEST_ASSERT(stmts[0]->tag == IR_AST_TAG_STMT_VAR);
    TEST_ASSERT(stmts[0]->stmt_var->type == IR_PRIM_i32);
    TEST_EXPECT_INT(stmts[0]->stmt_var->type_pos.col, 7);
    TEST_ASSERT(stmts[2]->tag == IR_AST_TAG_STMT_FRAME);
    TEST_EXPECT_UINT(stmts[2]->stmt_frame->align->value.constl, 8u);
    TEST_ASSERT(stmts[4]->stmt_arg->value->tag == IR_AST_TAG_ARGOPERAND_STRUCT);
    ir_ast_insn_t *add = stmts[7]->stmt_insn;
    TEST_ASSERT(add->mnemonic == IR_KEYW_add);
    TEST_EXPECT_INT(add->mnemonic_pos.line, 9);
    TEST_EXPECT_UINT(add->returns->items.len, 1u);
    TEST_EXPECT_UINT(add->operands->items.len, 2u);
    TEST_EXPECT_UINT(add->operands->items.arr[0]->value->operand_value_constant->value.constl, (uint64_t)-3);
    ir_ast_insn_t *comb = stmts[8]->stmt_insn;
    TEST_ASSERT(!comb->operands);
    TEST_EXPECT_UINT(comb->bindings->items.len, 3u);
    TEST_ASSERT(comb->bindings->items.arr[2]->value->value->tag == IR_AST_TAG_OPERAND_UNDEF);
    ir_ast_insn_t *call = stmts[9]->stmt_insn;
    TEST_ASSERT(call->returns->items.arr[0]->tag == IR_AST_TAG_RETVAL_STRUCT);
    TEST_ASSERT(call->returns->items.arr[1]->tag == IR_AST_TAG_RETVAL_REG);
    TEST_EXPECT_UINT(call->returns->items.arr[1]->retval_regno, 12u);
    TEST_EXPECT_UINT(call->operands->items.arr[2]->value->operand_value_regno, 0u);
    TEST_EXPECT_STR(call->operands->items.arr[0]->value->operand_value_mem->base->membase_ident->name, "callee");
    ir_ast_memoperand_t *mem = stmts[10]->stmt_insn->operands->items.arr[0]->value->operand_value_mem;
    TEST_ASSERT(mem->type == IR_PRIM_i32);
    TEST_EXPECT_BOOL(mem->subtract, true);
    TEST_EXPECT_INT(mem->oper_pos.col, 22);
    TEST_EXPECT_UINT(mem->offset->value.constl, 8u);
    mem = stmts[11]->stmt_insn->operands->items.arr[0]->value->operand_value_mem;
    TEST_ASSERT(!mem->base);
    TEST_EXPECT_UINT(mem->offset->value.constl, 42u);
    mem = stmts[12]->stmt_insn->operands->items.arr[0]->value->operand_value_mem;
    TEST_ASSERT(mem->type == IR_N_PRIM);
    TEST_EXPECT_BOOL(mem->subtract, false);
    ir_const_t big = stmts[13]->stmt_insn->operands->items.arr[2]->value->operand_value_constant->value;
    TEST_EXPECT_UINT(big.consth, 0u);
    TEST_EXPECT_UINT(big.constl, 42u);
    ir_ast_function_delete(func);
    func = ir_parse_func(from, &profile);
    TEST_ASSERT(func);
    TEST_EXPECT_STR(func->name->name, "empty");
    TEST_EXPECT_UINT(func->stmts->items.len, 0u);
    TEST_ASSERT(tkn_peek(from).type == TOKENTYPE_EOF);
    ir_ast_function_delete(func);
    tkn_ctx_delete(from);
    cctx_delete(cctx);
    TEST_OK();
}

static int wide_constant() {
    cctx_t           *cctx    = cctx_create();
    tokenizer_t      *from    = tokenize(cctx, "i128'0x1000000000000002a");
    ir_ast_operand_t *operand = ir_parse_operand(from, NULL);
    TEST_ASSERT(operand && operand->value->tag == IR_AST_TAG_OPERAND_CONSTANT);
    TEST_EXPECT_UINT(operand->value->operand_value_constant->value.consth, 1u);
    TEST_EXPECT_UINT(operand->value->operand_value_constant->value.constl, 42u);
    TEST_EXPECT_UINT(cctx->diagnostics.len, 0u);
    ir_ast_operand_delete(operand);
    tkn_ctx_delete(from);
    cctx_delete(cctx);
    TEST_OK();
}

static int registers() {
    char const         source[] = "function <regs>\n$arg = mov $zero";
    cctx_t            *cctx     = cctx_create();
    tokenizer_t       *from     = tokenize(cctx, source);
    ir_ast_function_t *func     = ir_parse_func(from, &profile);
    TEST_ASSERT(func);
    ir_ast_insn_t *insn = func->stmts->items.arr[0]->stmt_insn;
    TEST_EXPECT_UINT(insn->returns->items.arr[0]->retval_regno, 12u);
    TEST_EXPECT_UINT(insn->operands->items.arr[0]->value->operand_value_regno, 0u);
    TEST_EXPECT_UINT(cctx->n_err, 0u);
    ir_ast_function_delete(func);
    tkn_ctx_delete(from);
    // The same spelling resolves through the selected profile, not a fixed table.
    char const *const       other_names[] = {"arg", "zero"};
    backend_profile_t const other         = {.gpr_count = 2, .gpr_names = other_names};
    from                                  = tokenize(cctx, source);
    func                                  = ir_parse_func(from, &other);
    TEST_ASSERT(func);
    insn = func->stmts->items.arr[0]->stmt_insn;
    TEST_EXPECT_UINT(insn->returns->items.arr[0]->retval_regno, 0u);
    TEST_EXPECT_UINT(insn->operands->items.arr[0]->value->operand_value_regno, 1u);
    ir_ast_function_delete(func);
    tkn_ctx_delete(from);
    cctx_delete(cctx);
    TEST_OK();
}

static int register_errors() {
    backend_profile_t const no_names     = {.gpr_count = 13};
    backend_profile_t const no_registers = {.gpr_names = reg_names};
    struct {
        char const              *source;
        backend_profile_t const *selected;
    } cases[] = {
        {"$missing", &profile},
        {"$scr", &profile},
        {"$Scratch", &profile},
        {"$3", &profile},
        {"$unavailable", &profile},
        {"$scratch", NULL},
        {"$scratch", &no_names},
        {"$zero", &no_registers},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
        cctx_t                  *cctx     = cctx_create();
        char const              *source   = cases[i].source;
        backend_profile_t const *selected = cases[i].selected;
        tokenizer_t             *from     = tokenize(cctx, source);
        TEST_ASSERT(!ir_parse_operand(from, selected), "%s", source);
        TEST_EXPECT_UINT(cctx->n_err, 1u);
        diagnostic_t const *diag = (diagnostic_t const *)cctx->diagnostics.head;
        TEST_EXPECT_INT(diag->pos.line, 0);
        TEST_EXPECT_INT(diag->pos.col, 0);
        tkn_ctx_delete(from);
        from = tokenize(cctx, source);
        TEST_ASSERT(!ir_parse_retval(from, selected), "%s", source);
        TEST_EXPECT_UINT(cctx->n_err, 2u);
        tkn_ctx_delete(from);
        char memory[128];
        snprintf(memory, sizeof(memory), "(i32 %s)", source);
        from = tokenize(cctx, memory);
        TEST_ASSERT(!ir_parse_memoperand(from, selected), "%s", memory);
        TEST_EXPECT_UINT(cctx->n_err, 3u);
        tkn_ctx_delete(from);
        cctx_delete(cctx);
    }
    // Target-independent IR remains parseable without a profile.
    cctx_t            *cctx = cctx_create();
    tokenizer_t       *from = tokenize(cctx, "function <portable>\nreturn i32'1");
    ir_ast_function_t *func = ir_parse_func(from, NULL);
    TEST_ASSERT(func);
    TEST_EXPECT_UINT(cctx->n_err, 0u);
    ir_ast_function_delete(func);
    tkn_ctx_delete(from);
    cctx_delete(cctx);
    TEST_OK();
}

static int trailing_comments() {
    struct {
        char const *comment;
        bool        valid;
    } const cases[] = {
        {"// no newline", true},
        {"// trailing backslash\\", true},
        {"// continued\\\ncomment", true},
        {"/* closed */", true},
        {"/* unterminated", false},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
        char source[256];
        snprintf(source, sizeof(source), "function <comments> // header\nreturn %s", cases[i].comment);
        cctx_t            *cctx = cctx_create();
        tokenizer_t       *from = tokenize(cctx, source);
        ir_ast_function_t *func = ir_parse_func(from, NULL);
        TEST_EXPECT_BOOL(func != NULL, cases[i].valid);
        TEST_EXPECT_UINT(cctx->n_err, (size_t)!cases[i].valid);
        if (func) {
            TEST_EXPECT_UINT(func->stmts->items.len, 1u);
            ir_ast_function_delete(func);
        }
        TEST_ASSERT(tkn_peek(from).type == TOKENTYPE_EOF);
        tkn_ctx_delete(from);
        cctx_delete(cctx);
    }
    TEST_OK();
}

static int argument_operands() {
    char const         source[] = "function <args>\narg %input\narg struct %frame\narg i32\n";
    cctx_t            *cctx     = cctx_create();
    tokenizer_t       *from     = tokenize(cctx, source);
    ir_ast_function_t *func     = ir_parse_func(from, NULL);
    TEST_ASSERT(func);
    TEST_EXPECT_UINT(func->stmts->items.len, 3u);
    ir_ast_argoperand_t const *value = func->stmts->items.arr[0]->stmt_arg->value;
    TEST_ASSERT(value->tag == IR_AST_TAG_ARGOPERAND_IDENT);
    TEST_EXPECT_STR(value->argoperand_ident->name, "input");
    TEST_EXPECT_INT(value->pos.line, 1);
    TEST_EXPECT_INT(value->pos.col, 4);
    TEST_EXPECT_INT(value->pos.len, 6);
    value = func->stmts->items.arr[1]->stmt_arg->value;
    TEST_ASSERT(value->tag == IR_AST_TAG_ARGOPERAND_STRUCT);
    TEST_EXPECT_STR(value->argoperand_struct->frame->name, "frame");
    TEST_EXPECT_INT(value->pos.line, 2);
    TEST_EXPECT_INT(value->pos.col, 4);
    TEST_EXPECT_INT(value->pos.len, 13);
    value = func->stmts->items.arr[2]->stmt_arg->value;
    TEST_ASSERT(value->tag == IR_AST_TAG_ARGOPERAND_IGNORED);
    TEST_ASSERT(value->argoperand_ignored == IR_PRIM_i32);
    TEST_EXPECT_INT(value->pos.line, 3);
    TEST_EXPECT_INT(value->pos.col, 4);
    TEST_EXPECT_INT(value->pos.len, 3);
    TEST_EXPECT_UINT(cctx->diagnostics.len, 0u);
    ir_ast_function_delete(func);
    tkn_ctx_delete(from);
    cctx_delete(cctx);
    TEST_OK();
}

static int return_types() {
    struct {
        char const *source;
        ir_prim_t   type;
        ir_sign_t   sign;
    } const cases[] = {
        {"rettype i8", IR_PRIM_i8, IR_SIGN_AGNOSTIC},
        {"rettype i16", IR_PRIM_i16, IR_SIGN_AGNOSTIC},
        {"rettype i32", IR_PRIM_i32, IR_SIGN_AGNOSTIC},
        {"rettype i64", IR_PRIM_i64, IR_SIGN_AGNOSTIC},
        {"rettype i128", IR_PRIM_i128, IR_SIGN_AGNOSTIC},
        {"rettype bool", IR_PRIM_bool, IR_SIGN_AGNOSTIC},
        {"rettype f32", IR_PRIM_f32, IR_SIGN_AGNOSTIC},
        {"rettype f64", IR_PRIM_f64, IR_SIGN_AGNOSTIC},
        {"rettype signext i8", IR_PRIM_i8, IR_SIGN_SIGNEXT},
        {"rettype zeroext bool", IR_PRIM_bool, IR_SIGN_ZEROEXT},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
        cctx_t           *cctx = cctx_create();
        tokenizer_t      *from = tokenize(cctx, cases[i].source);
        ir_ast_rettype_t *node = ir_parse_rettype(from, NULL);
        TEST_ASSERT(node && node->tag == IR_AST_TAG_RETTYPE_PRIM);
        TEST_ASSERT(node->rettype_prim->type == cases[i].type);
        TEST_ASSERT(node->rettype_prim->sign == cases[i].sign);
        TEST_EXPECT_UINT((size_t)node->pos.len, strlen(cases[i].source));
        TEST_EXPECT_UINT(
            (size_t)node->rettype_prim->type_pos.col,
            (size_t)(strstr(cases[i].source, ir_prim_name[cases[i].type]) - cases[i].source)
        );
        if (cases[i].sign != IR_SIGN_AGNOSTIC) {
            TEST_EXPECT_INT(node->rettype_prim->sign_pos.col, 8);
        }
        TEST_EXPECT_UINT(cctx->diagnostics.len, 0u);
        ir_ast_rettype_delete(node);
        tkn_ctx_delete(from);
        cctx_delete(cctx);
    }
    cctx_t            *cctx = cctx_create();
    tokenizer_t       *from = tokenize(cctx, "function <ret>\nrettype struct i64'16 i64'8");
    ir_ast_function_t *func = ir_parse_func(from, NULL);
    TEST_ASSERT(func);
    TEST_EXPECT_UINT(func->stmts->items.len, 1u);
    TEST_ASSERT(func->stmts->items.arr[0]->tag == IR_AST_TAG_STMT_RETTYPE);
    ir_ast_rettype_t const *node = func->stmts->items.arr[0]->stmt_rettype;
    TEST_ASSERT(node->tag == IR_AST_TAG_RETTYPE_STRUCT);
    TEST_EXPECT_INT(node->pos.line, 1);
    TEST_EXPECT_INT(node->pos.col, 0);
    TEST_EXPECT_INT(node->rettype_struct->size->pos.col, 15);
    TEST_EXPECT_UINT(node->rettype_struct->size->value.constl, 16u);
    TEST_EXPECT_UINT(node->rettype_struct->align->value.constl, 8u);
    TEST_EXPECT_UINT(cctx->diagnostics.len, 0u);
    ir_ast_function_delete(func);
    tkn_ctx_delete(from);
    cctx_delete(cctx);
    TEST_OK();
}

static int memory_bases() {
    struct {
        char const *source;
        char const *name;
        size_t      regno;
        bool        absolute;
        bool        subtract;
        uint64_t    offset;
    } const cases[] = {
        {"(i32 i64'4096)", NULL, 0, true, false, 4096},
        {"(i32 <global> + i64'8)", "global", 0, false, false, 8},
        {"(i32 %frame - i64'8)", "frame", 0, false, true, 8},
        {"(i32 %code)", "code", 0, false, false, 0},
        {"(i32 %variable + i64'8)", "variable", 0, false, false, 8},
        {"(i32 $scratch + i64'8)", NULL, 3, false, false, 8},
        {"(i32 $scratch - i64'8)", NULL, 3, false, true, 8},
        {"(i32 $zero)", NULL, 0, false, false, 0},
        {"($scratch)", NULL, 3, false, false, 0},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
        cctx_t              *cctx = cctx_create();
        tokenizer_t         *from = tokenize(cctx, cases[i].source);
        ir_ast_memoperand_t *mem  = ir_parse_memoperand(from, &profile);
        TEST_ASSERT(mem, "%s", cases[i].source);
        TEST_EXPECT_UINT((size_t)mem->pos.len, strlen(cases[i].source));
        TEST_EXPECT_BOOL(mem->subtract, cases[i].subtract);
        TEST_EXPECT_UINT(mem->offset ? mem->offset->value.constl : 0, cases[i].offset);
        if (cases[i].absolute) {
            TEST_ASSERT(!mem->base);
        } else if (cases[i].name) {
            TEST_ASSERT(mem->base->tag == IR_AST_TAG_MEMBASE_IDENT);
            TEST_EXPECT_STR(mem->base->membase_ident->name, cases[i].name);
        } else {
            TEST_ASSERT(mem->base->tag == IR_AST_TAG_MEMBASE_REG);
            TEST_EXPECT_UINT(mem->base->membase_regno, cases[i].regno);
            TEST_EXPECT_INT(mem->base->pos.col, cases[i].source[1] == '$' ? 1 : 5);
        }
        TEST_EXPECT_UINT(cctx->diagnostics.len, 0u);
        ir_ast_memoperand_delete(mem);
        tkn_ctx_delete(from);
        cctx_delete(cctx);
    }
    TEST_OK();
}

static int operand_preferences() {
    struct {
        char const                *text;
        ir_ast_operand_value_tag_t tag;
    } const values[] = {
        {"%value", IR_AST_TAG_OPERAND_IDENT},
        {"$scratch", IR_AST_TAG_OPERAND_REG},
        {"i8'-1", IR_AST_TAG_OPERAND_CONSTANT},
        {"true", IR_AST_TAG_OPERAND_CONSTANT},
        {"false", IR_AST_TAG_OPERAND_CONSTANT},
        {"i8'?", IR_AST_TAG_OPERAND_UNDEF},
        {"(i8 $scratch + i64'4)", IR_AST_TAG_OPERAND_MEM},
        {"struct %frame", IR_AST_TAG_OPERAND_STRUCT},
    };
    struct {
        char const *prefix;
        ir_sign_t   sign;
    } const preferences[] = {
        {"", IR_SIGN_AGNOSTIC},
        {"signext ", IR_SIGN_SIGNEXT},
        {"zeroext ", IR_SIGN_ZEROEXT},
    };
    for (size_t i = 0; i < sizeof(values) / sizeof(*values); i++) {
        for (size_t j = 0; j < sizeof(preferences) / sizeof(*preferences); j++) {
            char source[128];
            snprintf(source, sizeof(source), "%s%s", preferences[j].prefix, values[i].text);
            cctx_t           *cctx    = cctx_create();
            tokenizer_t      *from    = tokenize(cctx, source);
            ir_ast_operand_t *operand = ir_parse_operand(from, &profile);
            TEST_ASSERT(operand && operand->value, "%s", source);
            TEST_ASSERT(operand->sign == preferences[j].sign);
            TEST_ASSERT(operand->value->tag == values[i].tag);
            TEST_EXPECT_INT(operand->pos.col, 0);
            TEST_EXPECT_UINT((size_t)operand->pos.len, strlen(source));
            TEST_EXPECT_UINT((size_t)operand->value->pos.col, strlen(preferences[j].prefix));
            TEST_EXPECT_UINT((size_t)operand->value->pos.len, strlen(values[i].text));
            TEST_ASSERT(tkn_peek(from).type == TOKENTYPE_EOF);
            TEST_EXPECT_UINT(cctx->diagnostics.len, 0u);
            ir_ast_operand_delete(operand);
            tkn_ctx_delete(from);
            cctx_delete(cctx);
        }
    }
    char const         source[] = "function <mnemonics>\n%wide = signext %small\n%wide = zeroext signext %small\n";
    cctx_t            *cctx     = cctx_create();
    tokenizer_t       *from     = tokenize(cctx, source);
    ir_ast_function_t *func     = ir_parse_func(from, NULL);
    TEST_ASSERT(func);
    TEST_EXPECT_UINT(func->stmts->items.len, 2u);
    ir_ast_insn_t const *first  = func->stmts->items.arr[0]->stmt_insn;
    ir_ast_insn_t const *second = func->stmts->items.arr[1]->stmt_insn;
    TEST_ASSERT(first->mnemonic == IR_KEYW_signext);
    TEST_ASSERT(first->operands->items.arr[0]->sign == IR_SIGN_AGNOSTIC);
    TEST_ASSERT(second->mnemonic == IR_KEYW_zeroext);
    TEST_ASSERT(second->operands->items.arr[0]->sign == IR_SIGN_SIGNEXT);
    TEST_EXPECT_UINT(cctx->diagnostics.len, 0u);
    ir_ast_function_delete(func);
    tkn_ctx_delete(from);
    cctx_delete(cctx);
    TEST_OK();
}

static int invalid() {
    char const *cases[] = {
        "= mov %a\n",
        "rettype\n",
        "rettype %value\n",
        "rettype $scratch\n",
        "rettype true\n",
        "rettype i32'1\n",
        "rettype struct\n",
        "rettype struct i64'16\n",
        "rettype struct i64'16 i64'?\n",
        "rettype signext\n",
        "rettype zeroext struct i64'16 i64'8\n",
        "rettype i32 garbage\n",
        "var %a\n",
        "var <global> i32\n",
        "code\n",
        "entry i32\n",
        "arg struct\n",
        "arg $scratch\n",
        "arg true\n",
        "arg i32'?\n",
        "arg i32'2\n",
        "frame %f i64'8\n",
        "%a = load (%base + )\n",
        "%a = load (%base i64'4)\n",
        "%a = load (i32'2\n",
        "%a = load ()\n",
        "%a = load ($missing)\n",
        "%a = load ($scratch + )\n",
        "%a = load ($scratch - i64'?)\n",
        "%a = load ($scratch + i64'8\n",
        "%a = add i32'1 i32'2\n",
        "%a = add i32'1,\n",
        "%a add i32'1, i32'2\n",
        "%a = nonsense %x\n",
        "i32'3 = mov %x\n",
        "struct %f\n",
        "%a = mov struct\n",
        "%a = comb %pred (%addr)\n",
        "%a = comb %pred $scratch\n",
        "$not_a_number = mov $zero\n",
        "$99999999999999999999999999999999 = mov $zero\n",
        "%a = mov $99999999999999999999999999999999\n",
        "return %a =\n",
        "return %a,\n",
        "return signext\n",
        "return zeroext\n",
        "return signext zeroext %a\n",
        "return zeroext zeroext %a\n",
        "return signext , i8'0\n",
        "return zeroext struct\n",
        "return zeroext $missing\n",
        "return signext ($scratch + )\n",
        "%a = call (<f>), zeroext\n",
        "%a = comb %pred signext\n",
        "epilogue garbage\n",
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
        char source[512];
        snprintf(source, sizeof(source), "function <bad>\n%sfunction <next>\nreturn", cases[i]);
        cctx_t            *cctx = cctx_create();
        tokenizer_t       *from = tokenize(cctx, source);
        ir_ast_function_t *func = ir_parse_func(from, &profile);
        TEST_ASSERT(!func, "%s", cases[i]);
        TEST_ASSERT(cctx->n_err > 0, "%s", cases[i]);
        func = ir_parse_func(from, &profile);
        TEST_ASSERT(func, "Recovery lost next function: %s", cases[i]);
        TEST_EXPECT_STR(func->name->name, "next");
        ir_ast_function_delete(func);
        tkn_ctx_delete(from);
        cctx_delete(cctx);
    }
    TEST_OK();
}

int main() {
#if !defined NDEBUG && defined __GNUC__
    size_t before = lilycc_total_alloc;
#endif
    TEST_RETRHOW(valid());
    TEST_RETRHOW(registers());
    TEST_RETRHOW(register_errors());
    TEST_RETRHOW(trailing_comments());
    TEST_RETRHOW(wide_constant());
    TEST_RETRHOW(argument_operands());
    TEST_RETRHOW(return_types());
    TEST_RETRHOW(memory_bases());
    TEST_RETRHOW(operand_preferences());
    TEST_RETRHOW(invalid());
#if !defined NDEBUG && defined __GNUC__
    TEST_EXPECT_UINT(lilycc_total_alloc, before);
#endif
    TEST_OK();
}
