
// SPDX-FileCopyrightText: 2025 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "const_prop.h"

#include "ir.h"
#include "ir_interpreter.h"



static inline bool const_prop_expr1(ir_insn_t *expr) {
#define operand       (expr->operands[0])
#define operand_var   (expr->operands[0].var)
#define p_operand     (pred->operands[0])
#define p_operand_var (pred->operands[0].var)
#define return_var    (expr->returns[0].dest_var)

    if (operand.type == IR_OPERAND_TYPE_CONST) {
        // Calculate unary expression at compile time.
        ir_const_t iconst;
        if (expr->op1 == IR_OP1_mov) {
            iconst = operand.iconst;
        } else if (expr->op1 == IR_OP1_bitcast) {
            iconst = ir_trim_const(operand.iconst, false);
            if (expr->returns[0].type == IR_RETVAL_TYPE_VAR) {
                iconst.prim_type = return_var->prim_type;
            }
        } else if (expr->op1 == IR_OP1_zeroext) {
            iconst = ir_cast(return_var->prim_type, operand.iconst, false);
        } else if (expr->op1 == IR_OP1_signext) {
            iconst = ir_cast(return_var->prim_type, operand.iconst, true);
        } else {
            iconst = ir_calc1(expr->op1, operand.iconst);
        }
        ir_var_replace(return_var, IR_OPERAND_CONST(iconst));
        ir_var_delete(return_var);
        return true;
    } else if (operand.type != IR_OPERAND_TYPE_VAR) {
        return false;
    }

    ir_insn_t *pred = NULL;
    if (operand_var->assigned_at.len == 1) {
        pred = set_next(&operand_var->assigned_at, NULL)->value;
    }

    if (expr->op1 == IR_OP1_snez && pred && pred->type == IR_INSN_EXPR1 && pred->op1 == IR_OP1_zeroext
        && p_operand.type == IR_OPERAND_TYPE_VAR && p_operand_var->prim_type == IR_PRIM_bool) {
        // Check for cast from bool to int and then back.
        // This optimization is specifically useful for the C frontend.
        ir_var_replace(return_var, p_operand);
        ir_var_delete(return_var);
        return true;

    } else if (
        (expr->op1 == IR_OP1_seqz || expr->op1 == IR_OP1_bneg) && pred && pred->type == IR_INSN_EXPR1
        && (pred->op1 == IR_OP1_seqz || pred->op1 == IR_OP1_snez)
    ) {
        // Negation of unary comparison.
        // Propagate inverse comparison into this instruction.
        expr->op1 = pred->op1 == IR_OP1_seqz ? IR_OP1_snez : IR_OP1_seqz;
        ir_insn_set_operand(expr, 0, p_operand);
        return true;

    } else if (
        (expr->op1 == IR_OP1_seqz || expr->op1 == IR_OP1_bneg) && operand_var->used_at.len == 1 && pred
        && pred->type == IR_INSN_EXPR2 && ir_op2_is_compare(pred->op2)
    ) {
        // Negation of binary comparison used only once.
        pred->op2 = ir_op2_compare_negate(pred->op2);
        ir_var_replace(return_var, IR_OPERAND_VAR(operand_var));
        ir_var_delete(return_var);
        return true;

    } else if (
        return_var->prim_type == operand_var->prim_type
        && (expr->op1 == IR_OP1_bitcast || expr->op1 == IR_OP1_zeroext || expr->op1 == IR_OP1_signext
            || expr->op1 == IR_OP1_mov
            // Second clause checks for casting bool to bool again.
            || (expr->op1 == IR_OP1_snez && return_var->prim_type == IR_PRIM_bool))
    ) {
        // Move between two variables of the same type; replace the destination.
        ir_var_replace(return_var, IR_OPERAND_VAR(operand_var));
        ir_var_delete(return_var);
        return true;
    }

    return false;

#undef operand
#undef operand_var
#undef p_operand
#undef p_operand_var
#undef return_var
}

static inline bool const_prop_expr2(ir_insn_t *expr) {
    if (expr->operands[0].type == IR_OPERAND_TYPE_CONST && expr->operands[1].type == IR_OPERAND_TYPE_CONST) {
        // Calculate binary expression at compile time.
        ir_const_t iconst = ir_calc2(expr->op2, expr->operands[0].iconst, expr->operands[1].iconst);
        ir_var_replace(expr->returns[0].dest_var, IR_OPERAND_CONST(iconst));
        ir_var_delete(expr->returns[0].dest_var);
        return true;
    } else if (
        expr->op2 == IR_OP2_mul
        && ((expr->operands[1].type == IR_OPERAND_TYPE_CONST && expr->operands[1].iconst.consth == 0
             && expr->operands[1].iconst.constl == 0)
            || (expr->operands[0].type == IR_OPERAND_TYPE_CONST && expr->operands[0].iconst.consth == 0
                && expr->operands[0].iconst.constl == 0))
    ) {
        // Multiply by zero; replace with constant zero.
        ir_var_replace(
            expr->returns[0].dest_var,
            (ir_operand_t){
                .type   = IR_OPERAND_TYPE_CONST,
                .iconst = {
                    .prim_type = expr->returns[0].dest_var->prim_type,
                    .constl    = 0,
                    .consth    = 0,
                },
            }
        );
        ir_var_delete(expr->returns[0].dest_var);
        return true;
    } else if (
        (expr->op2 == IR_OP2_mul || expr->op2 == IR_OP2_divu) && expr->operands[1].type == IR_OPERAND_TYPE_CONST
        && expr->operands[1].iconst.consth == 0 && expr->operands[1].iconst.constl == 1
    ) {
        // Multiply / divide by one (rhs version); replace with variable.
        ir_var_replace(expr->returns[0].dest_var, expr->operands[0]);
        ir_var_delete(expr->returns[0].dest_var);
        return true;
    } else if (
        expr->op2 == IR_OP2_mul && expr->operands[0].type == IR_OPERAND_TYPE_CONST
        && expr->operands[0].iconst.consth == 0 && expr->operands[0].iconst.constl == 1
    ) {
        // Multiply by one (lhs version); replace with variable.
        ir_var_replace(expr->returns[0].dest_var, expr->operands[1]);
        ir_var_delete(expr->returns[0].dest_var);
        return true;
    }

    return false;
}

// Try to constant-propagate a single expression.
static bool const_prop_expr(ir_insn_t *expr) {
    if (expr->type == IR_INSN_COMBINATOR) {
        // Flatten phi-nodes with only a single predecessor or all identical bindings.
        for (size_t i = 1; i < expr->combinators_len; i++) {
            if (!ir_operand_identical(expr->combinators[0].bind, expr->combinators[i].bind)) {
                return false;
            }
        }
        ir_var_replace(expr->returns[0].dest_var, expr->combinators[0].bind);
        ir_var_delete(expr->returns[0].dest_var);
        return true;
    }

    if (expr->returns[0].type != IR_RETVAL_TYPE_VAR) {
        return false;
    }
    for (size_t i = 0; i < expr->operands_len; i++) {
        if (expr->operands[i].type != IR_OPERAND_TYPE_CONST && expr->operands[i].type != IR_OPERAND_TYPE_VAR) {
            return false;
        }
    }

    if (expr->type == IR_INSN_EXPR1) {
        return const_prop_expr1(expr);
    } else if (expr->type == IR_INSN_EXPR2) {
        return const_prop_expr2(expr);
    } else {
        return false;
    }
}

// Optimization: Propagate constants and useless copies.
// Returns whether any code was changed.
bool opt_const_prop(ir_func_t *func) {
    bool propagated = false, loop;
    do {
        loop          = false;
        ir_var_t *var = container_of(func->vars_list.head, ir_var_t, node);
        while (var) {
            ir_var_t *next = container_of(var->node.next, ir_var_t, node);
            if (var->assigned_at.len != 1) {
                var = next;
                continue;
            }
            set_ent_t const *ent  = set_next(&var->assigned_at, NULL);
            loop                 |= const_prop_expr(ent->value);
            propagated           |= loop;
            var                   = next;
        }
    } while (loop);
    return propagated;
}
