// SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "ir_ast.h"
#include "ir_parser.h"
#include "lilycc_malloc.h"
#include "testcase.h"

static pos_t const pos = {.line = 2, .col = 4, .len = 7};

static ir_ast_ident_t *local(char const *name) {
    return ir_ast_ident_create(pos, lilycc_strdup(name), IR_IDENT_LOCAL);
}

int main() {
#if !defined NDEBUG && defined __GNUC__
    size_t before = lilycc_total_alloc;
#endif
    vec_ir_ast_operand_t operands = VEC_INIT;
    ir_ast_memoperand_t *mem      = ir_ast_memoperand_create(
        pos,
        IR_N_PRIM,
        (pos_t){0},
        local("base"),
        ir_ast_constant_create(pos, IR_CONST_U128(i128_pack(1, 42))),
        true,
        pos
    );
    vec_push(&operands, ir_ast_operand_create_mem(mem));
    vec_push(&operands, ir_ast_operand_create_struct(ir_ast_struct_create(pos, local("frame"))));
    vec_push(&operands, ir_ast_operand_create_undef(pos, IR_PRIM_i32));
    vec_push(&operands, ir_ast_operand_create_constant(ir_ast_constant_create(pos, IR_CONST_TRUE)));
    vec_push(&operands, ir_ast_operand_create_garbage(ir_ast_garbage_create(pos)));

    vec_push(&operands, ir_ast_operand_create_regno(pos, SIZE_MAX));

    vec_ir_ast_retval_t returns = VEC_INIT;
    vec_push(&returns, ir_ast_retval_create_ident(local("result")));
    vec_push(&returns, ir_ast_retval_create_struct(ir_ast_struct_create(pos, local("result_frame"))));

    vec_push(&returns, ir_ast_retval_create_regno(pos, SIZE_MAX));

    vec_ir_ast_stmt_t stmts = VEC_INIT;
    ir_ast_insn_t    *insn  = ir_ast_insn_create(
        pos,
        ir_ast_retval_list_create(pos, returns),
        IR_KEYW_call,
        pos,
        ir_ast_operand_list_create(pos, operands),
        NULL
    );
    vec_push(&stmts, ir_ast_stmt_create_insn(insn));

    vec_ir_ast_bind_t bindings = VEC_INIT;
    vec_push(&bindings, ir_ast_bind_create(pos, local("entry"), ir_ast_operand_create_ident(local("value"))));
    vec_push(
        &stmts,
        ir_ast_stmt_create_insn(ir_ast_insn_create(
            pos,
            ir_ast_retval_list_create(pos, (vec_ir_ast_retval_t)VEC_INIT),
            IR_KEYW_comb,
            pos,
            NULL,
            ir_ast_bind_list_create(pos, bindings)
        ))
    );
    vec_push(&stmts, ir_ast_stmt_create_var(ir_ast_var_create(pos, local("value"), IR_PRIM_i32, pos)));
    vec_push(&stmts, ir_ast_stmt_create_code(ir_ast_code_create(pos, local("entry"))));
    vec_push(&stmts, ir_ast_stmt_create_arg(ir_ast_arg_create(pos, ir_ast_retval_create_ident(local("value")))));
    vec_push(
        &stmts,
        ir_ast_stmt_create_arg(
            ir_ast_arg_create(pos, ir_ast_retval_create_struct(ir_ast_struct_create(pos, local("frame"))))
        )
    );
    vec_push(&stmts, ir_ast_stmt_create_entry(ir_ast_entry_create(pos, local("entry"))));
    vec_push(
        &stmts,
        ir_ast_stmt_create_frame(ir_ast_frame_create(
            pos,
            local("frame"),
            ir_ast_constant_create(pos, IR_CONST_U64(32)),
            ir_ast_constant_create(pos, IR_CONST_U64(8))
        ))
    );
    vec_push(&stmts, ir_ast_stmt_create_garbage(ir_ast_garbage_create(pos)));

    ir_ast_function_t *func = ir_ast_function_create(
        pos,
        true,
        pos,
        ir_ast_ident_create(pos, lilycc_strdup("example"), IR_IDENT_GLOBAL),
        ir_ast_stmt_list_create(pos, stmts)
    );
    TEST_EXPECT_UINT(func->stmts->items.len, 9u);
    TEST_EXPECT_STR(func->name->name, "example");
    TEST_EXPECT_BOOL(func->is_ssa, true);
    TEST_ASSERT(stmts.arr[0]->tag == IR_AST_TAG_STMT_INSN);
    TEST_EXPECT_INT(stmts.arr[0]->pos.line, pos.line);
    TEST_ASSERT(operands.arr[0]->tag == IR_AST_TAG_OPERAND_MEM);
    TEST_EXPECT_INT(operands.arr[0]->pos.col, pos.col);
    TEST_ASSERT(operands.arr[1]->tag == IR_AST_TAG_OPERAND_STRUCT);
    TEST_ASSERT(insn->returns->items.arr[1]->tag == IR_AST_TAG_RETVAL_STRUCT);
    TEST_EXPECT_STR(insn->returns->items.arr[1]->retval_struct->frame->name, "result_frame");
    TEST_ASSERT(stmts.arr[5]->tag == IR_AST_TAG_STMT_ARG);
    TEST_ASSERT(stmts.arr[5]->stmt_arg->value->tag == IR_AST_TAG_RETVAL_STRUCT);
    TEST_ASSERT(operands.arr[5]->tag == IR_AST_TAG_OPERAND_REG);
    TEST_EXPECT_UINT(operands.arr[5]->operand_regno, SIZE_MAX);
    TEST_EXPECT_INT(operands.arr[5]->pos.col, pos.col);
    TEST_ASSERT(returns.arr[2]->tag == IR_AST_TAG_RETVAL_REG);
    TEST_EXPECT_UINT(returns.arr[2]->retval_regno, SIZE_MAX);
    TEST_EXPECT_INT(returns.arr[2]->pos.line, pos.line);
    TEST_EXPECT_BOOL(mem->subtract, true);
    TEST_EXPECT_UINT(mem->offset->value.consth, 1u);
    TEST_EXPECT_UINT(mem->offset->value.constl, 42u);
    TEST_EXPECT_INT(operands.arr[2]->operand_undef, IR_PRIM_i32);

    FILE *out = tmpfile();
    TEST_ASSERT(out);
    ir_ast_function_dbg(func, 0, out);
    TEST_ASSERT(!ferror(out));
    rewind(out);
    char   buffer[16384] = {0};
    size_t len           = fread(buffer, 1, sizeof(buffer) - 1, out);
    TEST_ASSERT(len > 0 && !ferror(out));
    TEST_ASSERT(strstr(buffer, "example\n"));
    TEST_ASSERT(strstr(buffer, "mnemonic: call\n"));
    TEST_ASSERT(strstr(buffer, "mnemonic: comb\n"));
    TEST_ASSERT(strstr(buffer, "18446744073709551658\n"));
    TEST_ASSERT(strstr(buffer, "inferred\n"));
    char regno_text[64];
    snprintf(regno_text, sizeof(regno_text), "operand_regno: %zu\n", SIZE_MAX);
    TEST_ASSERT(strstr(buffer, regno_text));
    snprintf(regno_text, sizeof(regno_text), "retval_regno: %zu\n", SIZE_MAX);
    TEST_ASSERT(strstr(buffer, regno_text));
    fclose(out);

    ir_ast_function_delete(func);
    ir_ast_function_delete(NULL);
    ir_ast_operand_list_delete(NULL);
    ir_ast_stmt_delete(NULL);
#if !defined NDEBUG && defined __GNUC__
    TEST_EXPECT_UINT(lilycc_total_alloc, before);
#endif
    TEST_OK();
}
