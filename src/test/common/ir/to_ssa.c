
// SPDX-FileCopyrightText: 2024-2025 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "ir.h"
#include "ir_serialization.h"
#include "ir_types.h"
#include "testcase.h"

#include <stddef.h>



static int existing_loop_comb(void) {
    char const src[] =
        "function <forgotten_comb>\n"
        "    entry %entry\n"
        "    var %cond bool\n"
        "    arg %cond\n"
        "    var %result bool\n"
        "code %entry\n"
        "    jump (%loop)\n"
        "code %loop\n"
        "    branch (%test), %cond\n"
        "    jump (%set)\n"
        "code %set\n"
        "    jump (%test)\n"
        "code %test\n"
        "    %result = comb %loop false, %set true\n"
        "    branch (%loop), %result\n"
        "    return %result\n";
    ir_func_t *func = ir_func_deserialize_str(src, sizeof(src) - 1, "loop.lily_ir", NULL);
    TEST_ASSERT(func);
    ir_func_to_ssa(func);

    ir_code_t *test = map_get(&func->code_by_name, "test");
    TEST_ASSERT(test);
    ir_insn_t *comb = (ir_insn_t *)test->insns.head;
    TEST_ASSERT(comb && comb->type == IR_INSN_COMBINATOR);
    TEST_EXPECT_UINT(comb->combinators_len, 2u);
    for (size_t i = 0; i < 2; i++) {
        ir_combinator_t binding = comb->combinators[i];
        TEST_ASSERT(binding.pred == map_get(&func->code_by_name, i ? "set" : "loop"));
        TEST_ASSERT(binding.bind.type == IR_OPERAND_TYPE_CONST);
        TEST_EXPECT_UINT(binding.bind.iconst.constl, i);
    }
    ir_func_delete(func);
    TEST_OK();
}

static int whitelist_conversion(void) {
    char const src[] =
        "function <partial>\n"
        "    entry %entry\n"
        "    var %a bool\n"
        "    var %b bool\n"
        "    var %unset bool\n"
        "    arg %a\n"
        "    arg %b\n"
        "code %entry\n"
        "    jump (%loop)\n"
        "code %loop\n"
        "    %a = bneg %a\n"
        "    %b = bneg %b\n"
        "    branch (%loop), %unset\n"
        "    return %a\n";
    ir_func_t *func = ir_func_deserialize_str(src, sizeof(src) - 1, "partial.lily_ir", NULL);
    TEST_ASSERT(func);
    ir_var_t *a     = map_get(&func->var_by_name, "a");
    ir_var_t *b     = map_get(&func->var_by_name, "b");
    ir_var_t *unset = map_get(&func->var_by_name, "unset");
    TEST_ASSERT(a && b && unset);

    set_t selected = PTR_SET_EMPTY;
    ir_func_to_ssa_whitelist(func, &selected);
    TEST_ASSERT(!func->enforce_ssa);
    TEST_EXPECT_UINT(func->vars_list.len, 3u);

    set_add(&selected, a);
    set_add(&selected, unset);
    ir_func_to_ssa_whitelist(func, &selected);
    TEST_ASSERT(!func->enforce_ssa);
    TEST_EXPECT_UINT(a->assigned_at.len, 0u);
    TEST_EXPECT_UINT(b->assigned_at.len, 1u);
    TEST_EXPECT_UINT(unset->used_at.len, 1u);
    TEST_EXPECT_UINT(func->vars_list.len, 5u);

    set_add(&selected, b);
    ir_func_to_ssa_whitelist(func, &selected);
    TEST_ASSERT(func->enforce_ssa != 0);
    TEST_EXPECT_UINT(b->assigned_at.len, 0u);
    TEST_EXPECT_UINT(func->vars_list.len, 7u);
    set_clear(&selected);
    ir_func_delete(func);
    TEST_OK();
}

int main() {
    TEST_RETRHOW(whitelist_conversion());
    TEST_RETRHOW(existing_loop_comb());
    ir_func_t *func = ir_func_create("ir_to_ssa", NULL, 0);

    ir_var_t *var0 = ir_var_create(func, IR_PRIM_i32, NULL);
    ir_var_t *var1 = ir_var_create(func, IR_PRIM_i32, NULL);
    ir_var_t *var2 = ir_var_create(func, IR_PRIM_bool, NULL);

    ir_code_t *code0 = container_of(func->code_list.head, ir_code_t, node);
    ir_code_t *code1 = ir_code_create(func, NULL);
    ir_code_t *code2 = ir_code_create(func, NULL);
    ir_code_t *code3 = ir_code_create(func, NULL);

    ir_add_expr1(
        IR_APPEND(code0),
        IR_RETVAL_VAR(var0),
        IR_OP1_mov,
        (ir_operand_t){.type = IR_OPERAND_TYPE_CONST, .iconst = {.prim_type = IR_PRIM_i32, .constl = 0xdeadbeef}}
    );
    ir_add_expr1(
        IR_APPEND(code0),
        IR_RETVAL_VAR(var1),
        IR_OP1_mov,
        (ir_operand_t){.type = IR_OPERAND_TYPE_CONST, .iconst = {.prim_type = IR_PRIM_i32, .constl = 0}}
    );
    ir_add_jump(IR_APPEND(code0), code1);

    ir_add_expr1(
        IR_APPEND(code1),
        IR_RETVAL_VAR(var2),
        IR_OP1_snez,
        (ir_operand_t){.type = IR_OPERAND_TYPE_VAR, .var = var1}
    );
    ir_add_branch(IR_APPEND(code1), (ir_operand_t){.type = IR_OPERAND_TYPE_VAR, .var = var2}, code2);
    ir_add_jump(IR_APPEND(code1), code3);

    ir_add_expr2(
        IR_APPEND(code2),
        IR_RETVAL_VAR(var0),
        IR_OP2_shrs,
        (ir_operand_t){.type = IR_OPERAND_TYPE_VAR, .var = var0},
        (ir_operand_t){.type = IR_OPERAND_TYPE_CONST, .iconst = {.prim_type = IR_PRIM_i32, .constl = 3}}
    );
    ir_add_jump(IR_APPEND(code2), code1);

    ir_add_return1(IR_APPEND(code3), (ir_operand_t){.type = IR_OPERAND_TYPE_VAR, .var = var0});

    ir_func_to_ssa(func);

    ir_func_delete(func);
    TEST_OK();
}
