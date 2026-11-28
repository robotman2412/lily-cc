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
    TEST_ASSERT(stmts[4]->stmt_arg->value->tag == IR_AST_TAG_RETVAL_STRUCT);
    ir_ast_insn_t *add = stmts[7]->stmt_insn;
    TEST_ASSERT(add->mnemonic == IR_KEYW_add);
    TEST_EXPECT_INT(add->mnemonic_pos.line, 9);
    TEST_EXPECT_UINT(add->returns->items.len, 1u);
    TEST_EXPECT_UINT(add->operands->items.len, 2u);
    TEST_EXPECT_UINT(add->operands->items.arr[0]->operand_constant->value.constl, (uint64_t)-3);
    ir_ast_insn_t *comb = stmts[8]->stmt_insn;
    TEST_ASSERT(!comb->operands);
    TEST_EXPECT_UINT(comb->bindings->items.len, 3u);
    TEST_ASSERT(comb->bindings->items.arr[2]->value->tag == IR_AST_TAG_OPERAND_UNDEF);
    ir_ast_insn_t *call = stmts[9]->stmt_insn;
    TEST_ASSERT(call->returns->items.arr[0]->tag == IR_AST_TAG_RETVAL_STRUCT);
    TEST_ASSERT(call->returns->items.arr[1]->tag == IR_AST_TAG_RETVAL_REG);
    TEST_EXPECT_UINT(call->returns->items.arr[1]->retval_regno, 12u);
    TEST_EXPECT_UINT(call->operands->items.arr[2]->operand_regno, 0u);
    TEST_EXPECT_STR(call->operands->items.arr[0]->operand_mem->base->name, "callee");
    ir_ast_memoperand_t *mem = stmts[10]->stmt_insn->operands->items.arr[0]->operand_mem;
    TEST_ASSERT(mem->type == IR_PRIM_i32);
    TEST_EXPECT_BOOL(mem->subtract, true);
    TEST_EXPECT_INT(mem->oper_pos.col, 22);
    TEST_EXPECT_UINT(mem->offset->value.constl, 8u);
    mem = stmts[11]->stmt_insn->operands->items.arr[0]->operand_mem;
    TEST_ASSERT(!mem->base);
    TEST_EXPECT_UINT(mem->offset->value.constl, 42u);
    mem = stmts[12]->stmt_insn->operands->items.arr[0]->operand_mem;
    TEST_ASSERT(mem->type == IR_N_PRIM);
    TEST_EXPECT_BOOL(mem->subtract, false);
    ir_const_t big = stmts[13]->stmt_insn->operands->items.arr[2]->operand_constant->value;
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
    token_t           token   = {.type = TOKENTYPE_ICONST, .subtype = IR_PRIM_i128, .ival = 42, .ivalh = 1};
    tkn_array_t      *from    = tkn_array_create(&token, 1, (pos_t){0});
    ir_ast_operand_t *operand = ir_parse_operand(&from->base, NULL);
    TEST_ASSERT(operand && operand->tag == IR_AST_TAG_OPERAND_CONSTANT);
    TEST_EXPECT_UINT(operand->operand_constant->value.consth, 1u);
    TEST_EXPECT_UINT(operand->operand_constant->value.constl, 42u);
    ir_ast_operand_delete(operand);
    tkn_ctx_delete(&from->base);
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
    TEST_EXPECT_UINT(insn->operands->items.arr[0]->operand_regno, 0u);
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
    TEST_EXPECT_UINT(insn->operands->items.arr[0]->operand_regno, 1u);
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

static int invalid() {
    char const *cases[] = {
        "= mov %a\n",
        "var %a\n",
        "var <global> i32\n",
        "code\n",
        "entry i32\n",
        "arg struct\n",
        "arg i32'2\n",
        "frame %f i64'8\n",
        "%a = load (%base + )\n",
        "%a = load (%base i64'4)\n",
        "%a = load (i32'2\n",
        "%a = load ()\n",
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
    TEST_RETRHOW(wide_constant());
    TEST_RETRHOW(invalid());
#if !defined NDEBUG && defined __GNUC__
    TEST_EXPECT_UINT(lilycc_total_alloc, before);
#endif
    TEST_OK();
}
