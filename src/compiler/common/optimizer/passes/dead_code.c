
// SPDX-FileCopyrightText: 2025 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "dead_code.h"

#include "ir.h"
#include "optimizer.h"

#include <assert.h>
#include <stdbool.h>



static void mark_used_dfs(ir_var_t *var) {
    if (var->visited) {
        return;
    }
    var->visited = true;
    assert(var->assigned_at.len <= 1);
    if (var->assigned_at.len == 0) {
        return;
    }
    ir_insn_t *assign = set_next(&var->assigned_at, NULL)->value;

    if (assign->type != IR_INSN_COMBINATOR) {
        return;
    }

    for (size_t i = 0; i < assign->combinators_len; i++) {
        IR_FOR_OPERAND_VARS(assign->combinators[i].bind, var, mark_used_dfs(var););
    }
}

static void check_var_used(ir_var_t *var) {
    if (var->visited) {
        return;
    }

    set_foreach(ir_insn_t, insn, &var->assigned_at) {
        if (insn->flags & IR_INSN_FLAG_SIDE_EFFECTS) {
            mark_used_dfs(var);
            return;
        }
    }

    set_foreach(ir_insn_t, insn, &var->used_at) {
        if (insn->type != IR_INSN_COMBINATOR) {
            mark_used_dfs(var);
            return;
        }
    }
}

// Optimization: Delete all variables and assignments to them whose value is never read.
// Returns whether any variables were deleted.
bool opt_unused_vars(ir_func_t *func) {
    bool deleted = false, loop;

    do {
        loop = false;
        dlist_foreach_node(ir_var_t, var, &func->vars_list) {
            var->visited = false;
        }

        dlist_foreach_node(ir_var_t, var, &func->vars_list) {
            check_var_used(var);
        }

        ir_var_t *var = container_of(func->vars_list.head, ir_var_t, node);
        while (var) {
            ir_var_t *next = container_of(var->node.next, ir_var_t, node);
            if (!var->visited) {
                deleted = true;
                loop    = true;
                ir_var_delete(var);
            }
            var = next;
        }
    } while (loop);

    return deleted;
}

// Optimization: Delete unused stack frames.
// Returns whether any frames were deleted.
bool opt_unused_frames(ir_func_t *func) {
    bool        deleted = false;
    ir_frame_t *frame   = (ir_frame_t *)func->frames_list.head;
    while (frame) {
        ir_frame_t *next = (ir_frame_t *)frame->node.next;
        if (!frame->ref_at.len && frame->arg_index < 0 && frame != func->call_frame && frame != func->link_frame) {
            ir_frame_delete(frame);
            deleted = true;
        }
        frame = next;
    }

    return deleted;
}



// Combine two code blocks end-to-end.
static void merge_code(ir_code_t *first, ir_code_t *second) {
    // The very last instruction should be the one and only jump.
    ir_insn_t *last_jmp = container_of(first->insns.tail, ir_insn_t, node);
    assert(last_jmp);
    assert(last_jmp->type == IR_INSN_JUMP || last_jmp->type == IR_INSN_BRANCH);
    if (last_jmp->type == IR_INSN_JUMP) {
        assert(last_jmp->operands[0].mem.base_code == second);
    } else {
        assert(last_jmp->operands[0].mem.base_code == second);
        assert(last_jmp->operands[1].type == IR_OPERAND_TYPE_CONST);
        assert(last_jmp->operands[1].iconst.prim_type == IR_PRIM_bool);
        assert(last_jmp->operands[1].iconst.constl & 1);
    }
    ir_insn_delete(last_jmp);

    // Transfer all instructions from second to first.
    dlist_foreach_node(ir_insn_t, insn, &second->insns) {
        insn->code = first;
    }
    dlist_concat(&first->insns, &second->insns);

    // Update predecessor-successor relations.
    set_foreach(ir_code_t, succ, &second->succ) {
        set_remove(&succ->pred, second);
        set_add(&succ->pred, first);
    }
    set_clear(&first->succ);
    set_clear(&second->pred);
    first->succ  = second->succ;
    second->succ = PTR_SET_EMPTY;

    // Delete the now empty second node.
    ir_code_delete(second);
}

// Depth-first search function that optimizes branches.
// Returns whether any code was changed.
static bool branch_opt_dfs(ir_code_t *code) {
    if (code->visited) {
        return false;
    }
    code->visited = true;

    bool changed = false;
    while (code->succ.len == 1) {
        ir_code_t *succ = set_next(&code->succ, NULL)->value;
        if (succ != code && succ->pred.len == 1) {
            // If this is a 1:1 link, combine into one block.
            merge_code(code, succ);
            changed = true;
        } else {
            // Cannot merge here.
            break;
        }
    }

    set_foreach(ir_code_t, succ, &code->succ) {
        // Recursively check successors.
        changed |= branch_opt_dfs(succ);
    }

    return changed;
}

// Optimization: Remove redundant branches.
// Returns whether any code was changed.
bool opt_branches(ir_func_t *func) {
    dlist_foreach_node(ir_code_t, code, &func->code_list) {
        code->visited = false;
    }
    return branch_opt_dfs(container_of(func->code_list.head, ir_code_t, node));
}



// Dead code optimization depth-first search.
// Returns whether any code was changed or removed.
static bool dead_code_dfs(ir_code_t *code) {
    if (code->visited) {
        return false;
    }
    code->visited = true;

    // Walk instructions in this code block.
    bool       dead = false, changed = false;
    ir_insn_t *insn = container_of(code->insns.head, ir_insn_t, node);
    while (insn) {
        ir_insn_t *next = container_of(insn->node.next, ir_insn_t, node);
        if (dead) {
            // If we're in dead code, delete all instructions.
            changed = true;
            ir_insn_delete(insn);
        } else if (insn->type == IR_INSN_JUMP) {
            // If this is a jump, all following instructions will be dead.
            dead     = true;
            changed |= dead_code_dfs(insn->operands[0].mem.base_code);
        } else if (insn->type == IR_INSN_RETURN) {
            // If this is a return, all following instructions will be dead.
            dead = true;
        } else if (insn->type == IR_INSN_BRANCH) {
            if (insn->operands[1].type == IR_OPERAND_TYPE_CONST) {
                if (insn->operands[1].iconst.constl & 1) {
                    // If this is a branch with constant condition true, all following instructions will be dead.
                    dead     = true;
                    changed |= dead_code_dfs(insn->operands[0].mem.base_code);
                } else {
                    // If this is a branch with constant condition false, delete it.
                    ir_insn_delete(insn);
                    changed = true;
                }
            } else {
                // Check the potential branch target.
                changed |= dead_code_dfs(insn->operands[0].mem.base_code);
            }
        }

        insn = next;
    }

    return changed;
}

// Optimization: Delete code from dead paths.
// Returns whether any code was changed or removed.
bool opt_dead_code(ir_func_t *func) {
    bool changed  = false;
    changed      |= opt_dead_code_simple(func);
    changed      |= opt_branches(func);
    changed      |= opt_unused_frames(func);
    changed      |= opt_unused_vars(func);
    return changed;
}

// Eliminate only dead code blocks, but not variables, frames, etc.
bool opt_dead_code_simple(ir_func_t *func) {
    bool changed = false, loop;
    do {
        // Mark code as not reachable.
        dlist_foreach_node(ir_code_t, code, &func->code_list) {
            code->visited = false;
        }

        // Walk the code for reachability.
        loop = dead_code_dfs(func->entry);

        // Delete all unreachable code blocks.
        ir_code_t *code = (ir_code_t *)func->code_list.head;
        while (code) {
            ir_code_t *next = (ir_code_t *)code->node.next;
            if (!code->visited) {
                ir_code_delete(code);
                loop = true;
            }
            code = next;
        }

        // Recalculate predecessors and successors of the remaining graph.
        ir_func_recalc_flow(func);
        changed |= loop;
    } while (loop);
    return changed;
}
