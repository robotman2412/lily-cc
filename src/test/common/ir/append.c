
// SPDX-FileCopyrightText: 2024-2025 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "ir.h"
#include "ir_types.h"
#include "testcase.h"



int main() {
    ir_func_t *func              = ir_func_create("myfunc", "entry", 1);
    func->args[0].arg_type       = IR_FUNCARG_TYPE_VAR;
    func->args[0].var            = ir_var_create(func, IR_PRIM_f32, "myparam");
    func->args[0].var->arg_index = 0;
    ir_code_t *cur               = func->entry;
    ir_var_t  *var1              = ir_var_create(func, IR_PRIM_bool, "var1");

    ir_add_expr1(
        IR_APPEND(cur),
        IR_RETVAL_VAR(var1),
        IR_OP1_snez,
        (ir_operand_t){.type = IR_OPERAND_TYPE_VAR, .var = func->args[0].var}
    );

    ir_operand_t operands[] = {IR_OPERAND_VAR(var1), IR_OPERAND_MEM(IR_MEMREF(IR_N_PRIM, IR_BADDR_SYM("symbol")))};
    ir_insn_t   *marker     = ir_add_mark_used(IR_APPEND(cur), 2, operands);
    TEST_ASSERT(marker->type == IR_INSN_MARK_USED);
    TEST_EXPECT_UINT(marker->returns_len, 0u);
    TEST_ASSERT(set_contains(&var1->used_at, marker));
    TEST_EXPECT_STR(marker->operands[1].mem.base_sym, "symbol");
    ir_insn_t *variadic = ir_add_mark_used_va(IR_APPEND(cur), 1, IR_OPERAND_VAR(var1));
    TEST_ASSERT(variadic->type == IR_INSN_MARK_USED);
    TEST_ASSERT(set_contains(&var1->used_at, variadic));
    ir_insn_delete(marker);
    ir_insn_delete(variadic);
    TEST_EXPECT_UINT(var1->used_at.len, 0u);
    ir_add_alloca(IR_APPEND(cur), IR_RETVAL_REG(0), IR_OPERAND_CONST(IR_CONST_U64(16)));

    ir_func_delete(func);
    TEST_OK();
}
