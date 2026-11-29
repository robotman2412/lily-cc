
// SPDX-FileCopyrightText: 2025 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "strength_reduce.h"

#include "ir.h"
#include "ir_interpreter.h"



// Try to strength-reduce a single expression.
static bool strength_reduce_expr(ir_insn_t *expr) {
    if (expr->type != IR_INSN_EXPR2) {
        // The strength-reduced expressions are all binary exprs.
        return false;
    }

#define dest expr->returns[0].dest_var
#define prim expr->returns[0].dest_var->prim_type
#define lhs  expr->operands[0]
#define rhs  expr->operands[1]
#define oper expr->op2

    if (prim == IR_PRIM_f32 || prim == IR_PRIM_f64) {
        return false;
    }

    ir_const_t one = {
        .prim_type = prim,
        .const128  = ui128(1),
    };

    // RHS must be a constant operand.
    if (rhs.type != IR_OPERAND_TYPE_CONST) {
        ir_op2_type_t commuted = ir_op2_get_commuted(oper);
        if (commuted != IR_N_OP2 && lhs.type == IR_OPERAND_TYPE_CONST) {
            // Can commute operands to fix RHS.
            ir_operand_t tmp = lhs;
            lhs              = rhs;
            rhs              = tmp;
            oper             = commuted;
        } else {
            return false;
        }
    }

    ir_const_t p_rhs = ir_const_abs(rhs.iconst);
    if ((oper == IR_OP2_divs || oper == IR_OP2_rems) && ir_const_popcnt(p_rhs) == 1) {
        ir_func_t *func       = expr->code->func;
        ir_const_t mask       = {.prim_type = prim, .const128 = sub128(p_rhs.const128, ui128(1))};
        ir_const_t sign_shift = {.prim_type = prim, .const128 = ui128(ir_prim_bits(prim) - 1)};
        ir_const_t shift      = {.prim_type = prim, .const128 = ui128(ir_const_ctz(p_rhs))};
        ir_var_t  *sign       = ir_var_create(func, prim, NULL);
        ir_var_t  *bias       = ir_var_create(func, prim, NULL);
        ir_var_t  *biased     = ir_var_create(func, prim, NULL);

        // Bias negative dividends by |rhs| - 1 to truncate toward zero.
        ir_add_expr2(IR_BEFORE_INSN(expr), IR_RETVAL_VAR(sign), IR_OP2_shrs, lhs, IR_OPERAND_CONST(sign_shift));
        ir_add_expr2(
            IR_BEFORE_INSN(expr),
            IR_RETVAL_VAR(bias),
            IR_OP2_band,
            IR_OPERAND_VAR(sign),
            IR_OPERAND_CONST(mask)
        );
        ir_add_expr2(IR_BEFORE_INSN(expr), IR_RETVAL_VAR(biased), IR_OP2_add, lhs, IR_OPERAND_VAR(bias));

        if (oper == IR_OP2_rems) {
            // The remainder has the dividend's sign, independent of the divisor's sign.
            ir_var_t *masked = ir_var_create(func, prim, NULL);
            ir_add_expr2(
                IR_BEFORE_INSN(expr),
                IR_RETVAL_VAR(masked),
                IR_OP2_band,
                IR_OPERAND_VAR(biased),
                IR_OPERAND_CONST(mask)
            );
            ir_insn_set_operand(expr, 0, IR_OPERAND_VAR(masked));
            ir_insn_set_operand(expr, 1, IR_OPERAND_VAR(bias));
            oper = IR_OP2_sub;
        } else {
            bool negative = ir_const_is_negative(rhs.iconst);
            ir_insn_set_operand(expr, 0, IR_OPERAND_VAR(biased));
            ir_insn_set_operand(expr, 1, IR_OPERAND_CONST(shift));
            oper = IR_OP2_shrs;
            if (negative) {
                ir_retval_t tmpvar   = expr->returns[0];
                ir_var_t   *quotient = ir_var_create(func, prim, NULL);
                ir_insn_set_return(expr, 0, IR_RETVAL_VAR(quotient));
                ir_add_expr1(IR_AFTER_INSN(expr), tmpvar, IR_OP1_neg, IR_OPERAND_VAR(quotient));
            }
        }
        return true;

    } else if (oper == IR_OP2_divu && ir_const_popcnt(rhs.iconst) == 1) {
        // Replace a division with a right shift.
        rhs.iconst.constl = ir_const_ctz(rhs.iconst);
        rhs.iconst.consth = 0;
        oper              = IR_OP2_shru;
        return true;

    } else if (oper == IR_OP2_remu && ir_const_popcnt(rhs.iconst) == 1) {
        // Replace a modulo with a bitwise AND.
        rhs.iconst = ir_calc2(IR_OP2_sub, rhs.iconst, one);
        oper       = IR_OP2_band;
        return true;

    } else if (oper == IR_OP2_mul && ir_const_popcnt(rhs.iconst) == 1 && !ir_const_is_negative(rhs.iconst)) {
        // Replace multiplication with a left shift.
        rhs.iconst.constl = ir_const_ctz(rhs.iconst);
        rhs.iconst.consth = 0;
        oper              = IR_OP2_shl;
        return true;

    } else if (
        ((oper == IR_OP2_seq || oper == IR_OP2_sleu) && ir_calc1(IR_OP1_seqz, rhs.iconst).constl)
        || (oper == IR_OP2_sltu && ir_calc2(IR_OP2_seq, rhs.iconst, one).constl)
    ) {
        // Comparison equality to zero.
        ir_var_t *tmpvar = ir_var_create(expr->code->func, prim, NULL);
        ir_add_expr1(IR_AFTER_INSN(expr), IR_RETVAL_VAR(tmpvar), IR_OP1_seqz, lhs);
        ir_var_replace(dest, IR_OPERAND_VAR(tmpvar));
        ir_var_delete(dest);
        return true;

    } else if (
        ((oper == IR_OP2_sne || oper == IR_OP2_sgtu) && ir_calc1(IR_OP1_seqz, rhs.iconst).constl)
        || (oper == IR_OP2_sgeu && ir_calc2(IR_OP2_seq, rhs.iconst, one).constl)
    ) {
        // Comparison inequality to zero.
        ir_var_t *tmpvar = ir_var_create(expr->code->func, prim, NULL);
        ir_add_expr1(IR_AFTER_INSN(expr), IR_RETVAL_VAR(tmpvar), IR_OP1_snez, lhs);
        ir_var_replace(dest, IR_OPERAND_VAR(tmpvar));
        ir_var_delete(dest);
        return true;
    }

#undef dest
#undef prim
#undef lhs
#undef rhs
#undef oper

    return false;
}

// Optimization: Strength reduction; replaces expensive with cheaper arithmetic where available.
bool opt_strength_reduce(ir_func_t *func) {
    bool reduced = false, loop;
    do {
        loop          = false;
        ir_var_t *var = (ir_var_t *)func->vars_list.head;
        while (var) {
            ir_var_t *next = (ir_var_t *)var->node.next;
            if (var->assigned_at.len != 1) {
                var = next;
                continue;
            }
            ir_insn_t *insn  = set_next(&var->assigned_at, NULL)->value;
            loop            |= strength_reduce_expr(insn);
            reduced         |= loop;
            var              = next;
        }
    } while (loop);
    return reduced;
}
