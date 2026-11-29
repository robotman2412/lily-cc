// SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "ir_ast.h"
#include "lilycc_malloc.h"
#include "testcase.h"

#include <stdio.h>

static pos_t const pos = {.line = 2, .col = 4, .len = 7};

static ir_ast_ident_t *local(char const *name) {
    return ir_ast_ident_create(pos, lilycc_strdup(name), IR_IDENT_LOCAL);
}

static ir_ast_operand_t *operand(ir_ast_operand_value_t *value) {
    return ir_ast_operand_create(value->pos, IR_SIGN_AGNOSTIC, value);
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
        ir_ast_membase_create_ident(local("base")),
        ir_ast_constant_create(pos, IR_CONST_U128(i128_pack(1, 42))),
        true,
        pos
    );
    vec_push(&operands, operand(ir_ast_operand_value_create_mem(mem)));
    vec_push(&operands, operand(ir_ast_operand_value_create_struct(ir_ast_struct_create(pos, local("frame")))));
    vec_push(&operands, operand(ir_ast_operand_value_create_undef(pos, IR_PRIM_i32)));
    vec_push(&operands, operand(ir_ast_operand_value_create_constant(ir_ast_constant_create(pos, IR_CONST_TRUE))));
    vec_push(&operands, operand(ir_ast_operand_value_create_garbage(ir_ast_garbage_create(pos))));

    vec_push(&operands, operand(ir_ast_operand_value_create_regno(pos, SIZE_MAX)));

    ir_ast_memoperand_t *reg_mem
        = ir_ast_memoperand_create(pos, IR_PRIM_i32, pos, ir_ast_membase_create_regno(pos, 0), NULL, false, (pos_t){0});
    vec_push(&operands, operand(ir_ast_operand_value_create_mem(reg_mem)));
    TEST_ASSERT(reg_mem->base->tag == IR_AST_TAG_MEMBASE_REG);
    TEST_EXPECT_UINT(reg_mem->base->membase_regno, 0u);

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
    vec_push(
        &bindings,
        ir_ast_bind_create(pos, local("entry"), operand(ir_ast_operand_value_create_ident(local("value"))))
    );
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
    vec_push(&stmts, ir_ast_stmt_create_arg(ir_ast_arg_create(pos, ir_ast_argoperand_create_ident(local("value")))));
    vec_push(
        &stmts,
        ir_ast_stmt_create_arg(
            ir_ast_arg_create(pos, ir_ast_argoperand_create_struct(ir_ast_struct_create(pos, local("frame"))))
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

    vec_push(
        &stmts,
        ir_ast_stmt_create_arg(ir_ast_arg_create(pos, ir_ast_argoperand_create_ignored(pos, IR_PRIM_i32)))
    );

    vec_push(
        &stmts,
        ir_ast_stmt_create_rettype(
            ir_ast_rettype_create_prim(ir_ast_rettype_prim_create(pos, IR_PRIM_i8, pos, IR_SIGN_SIGNEXT, pos))
        )
    );
    vec_push(
        &stmts,
        ir_ast_stmt_create_rettype(ir_ast_rettype_create_struct(ir_ast_struct_type_create(
            pos,
            ir_ast_constant_create(pos, IR_CONST_U64(16)),
            ir_ast_constant_create(pos, IR_CONST_U64(8))
        )))
    );

    ir_ast_function_t *func = ir_ast_function_create(
        pos,
        true,
        pos,
        ir_ast_ident_create(pos, lilycc_strdup("example"), IR_IDENT_GLOBAL),
        ir_ast_stmt_list_create(pos, stmts)
    );
    TEST_EXPECT_UINT(func->stmts->items.len, 12u);
    TEST_EXPECT_STR(func->name->name, "example");
    TEST_EXPECT_BOOL(func->is_ssa, true);
    TEST_ASSERT(stmts.arr[0]->tag == IR_AST_TAG_STMT_INSN);
    TEST_EXPECT_INT(stmts.arr[0]->pos.line, pos.line);
    TEST_ASSERT(operands.arr[0]->value->tag == IR_AST_TAG_OPERAND_MEM);
    TEST_EXPECT_INT(operands.arr[0]->pos.col, pos.col);
    TEST_ASSERT(operands.arr[1]->value->tag == IR_AST_TAG_OPERAND_STRUCT);
    TEST_ASSERT(insn->returns->items.arr[1]->tag == IR_AST_TAG_RETVAL_STRUCT);
    TEST_EXPECT_STR(insn->returns->items.arr[1]->retval_struct->frame->name, "result_frame");
    TEST_ASSERT(stmts.arr[5]->tag == IR_AST_TAG_STMT_ARG);
    TEST_ASSERT(stmts.arr[5]->stmt_arg->value->tag == IR_AST_TAG_ARGOPERAND_STRUCT);
    TEST_ASSERT(stmts.arr[4]->stmt_arg->value->tag == IR_AST_TAG_ARGOPERAND_IDENT);
    TEST_EXPECT_STR(stmts.arr[4]->stmt_arg->value->argoperand_ident->name, "value");
    TEST_ASSERT(stmts.arr[9]->stmt_arg->value->tag == IR_AST_TAG_ARGOPERAND_IGNORED);
    TEST_ASSERT(stmts.arr[9]->stmt_arg->value->argoperand_ignored == IR_PRIM_i32);
    TEST_ASSERT(stmts.arr[10]->tag == IR_AST_TAG_STMT_RETTYPE);
    TEST_ASSERT(stmts.arr[10]->stmt_rettype->tag == IR_AST_TAG_RETTYPE_PRIM);
    TEST_ASSERT(stmts.arr[10]->stmt_rettype->rettype_prim->sign == IR_SIGN_SIGNEXT);
    TEST_ASSERT(stmts.arr[11]->stmt_rettype->tag == IR_AST_TAG_RETTYPE_STRUCT);
    TEST_EXPECT_UINT(stmts.arr[11]->stmt_rettype->rettype_struct->size->value.constl, 16u);
    TEST_ASSERT(operands.arr[5]->value->tag == IR_AST_TAG_OPERAND_REG);
    TEST_EXPECT_UINT(operands.arr[5]->value->operand_value_regno, SIZE_MAX);
    TEST_EXPECT_INT(operands.arr[5]->pos.col, pos.col);
    TEST_ASSERT(returns.arr[2]->tag == IR_AST_TAG_RETVAL_REG);
    TEST_EXPECT_UINT(returns.arr[2]->retval_regno, SIZE_MAX);
    TEST_EXPECT_INT(returns.arr[2]->pos.line, pos.line);
    TEST_EXPECT_BOOL(mem->subtract, true);
    TEST_EXPECT_UINT(mem->offset->value.consth, 1u);
    TEST_EXPECT_UINT(mem->offset->value.constl, 42u);
    TEST_EXPECT_INT(operands.arr[2]->value->operand_value_undef, IR_PRIM_i32);

    FILE *out = tmpfile();
    TEST_ASSERT(out);
    ir_ast_function_dbg(func, 0, out);
    TEST_ASSERT(!ferror(out));
    fseek(out, 0, SEEK_SET);
    char   buffer[16384] = {0};
    size_t len           = fread(buffer, 1, sizeof(buffer) - 1, out);
    TEST_ASSERT(len > 0 && !ferror(out));
    TEST_ASSERT(strstr(buffer, "example\n"));
    TEST_ASSERT(strstr(buffer, "mnemonic: call\n"));
    TEST_ASSERT(strstr(buffer, "mnemonic: comb\n"));
    TEST_ASSERT(strstr(buffer, "18446744073709551658\n"));
    TEST_ASSERT(strstr(buffer, "inferred\n"));
    TEST_ASSERT(strstr(buffer, "membase_regno: 0\n"));
    TEST_ASSERT(strstr(buffer, "argoperand_ignored: i32\n"));
    TEST_ASSERT(strstr(buffer, "sign: signext\n"));
    TEST_ASSERT(strstr(buffer, "rettype struct_type\n"));
    char regno_text[64];
    snprintf(regno_text, sizeof(regno_text), "operand_value_regno: %zu\n", SIZE_MAX);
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
