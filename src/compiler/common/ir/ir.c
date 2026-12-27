
// SPDX-FileCopyrightText: 2025 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "ir.h"

#include "arith128.h"
#include "arrays.h"
#include "bitops.h"
#include "insn_proto.h"
#include "ir_types.h"
#include "lilycc_malloc.h"
#include "list.h"
#include "map.h"
#include "optimizer.h"
#include "set.h"
#include "unreachable.h"

#include <assert.h>
#include <complex.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>



#pragma region func

// Helper function that marks an operand as not used by an instruction.
static void ir_unmark_used(ir_operand_t operand, ir_insn_t *insn) {
    IR_FOR_OPERAND_VARS(operand, var, set_remove(&var->used_at, insn););
    if (operand.type == IR_OPERAND_TYPE_STRUCT) {
        set_remove(&operand.struct_frame->ref_at, insn);
    } else if (operand.type == IR_OPERAND_TYPE_MEM && operand.mem.base_type == IR_MEMBASE_FRAME) {
        set_remove(&operand.mem.base_frame->ref_at, insn);
    }
}

// Helper function that marks an operand as used by an instruction.
static void ir_mark_used(ir_operand_t operand, ir_insn_t *insn) {
    IR_FOR_OPERAND_VARS(operand, var, set_add(&var->used_at, insn););
    if (operand.type == IR_OPERAND_TYPE_STRUCT) {
        set_add(&operand.struct_frame->ref_at, insn);
    } else if (operand.type == IR_OPERAND_TYPE_MEM && operand.mem.base_type == IR_MEMBASE_FRAME) {
        set_add(&operand.mem.base_frame->ref_at, insn);
    }
}

// Create a new IR function.
// Function argument types are IR_PRIM_i32 by default.
ir_func_t *ir_func_create(char const *name, char const *entry_name, size_t args_len) {
    ir_func_t *func = ir_func_create_empty(name);
    func->args      = lilycc_calloc(args_len, sizeof(ir_funcarg_t));
    func->args_len  = args_len;
    for (size_t i = 0; i < args_len; i++) {
        func->args[i].arg_type     = IR_FUNCARG_TYPE_IGNORED;
        func->args[i].ignored_prim = IR_PRIM_i32;
    }
    func->entry        = ir_code_create(func, entry_name);
    func->rettype.type = IR_FUNCRET_NONE;
    return func;
}

// Create an IR function without operands nor code.
ir_func_t *ir_func_create_empty(char const *name) {
    ir_func_t *func     = lilycc_calloc(1, sizeof(ir_func_t));
    func->name          = lilycc_strdup(name);
    func->code_by_name  = STR_MAP_EMPTY;
    func->var_by_name   = STR_MAP_EMPTY;
    func->frame_by_name = STR_MAP_EMPTY;
    func->rettype.type  = IR_FUNCRET_NONE;
    return func;
}

// Delete an IR function.
void ir_func_delete(ir_func_t *func) {
    while (func->code_list.len) {
        ir_code_t *code = (ir_code_t *)func->code_list.head;
        ir_code_delete(code);
    }

    while (func->vars_list.len) {
        ir_var_t *var = (ir_var_t *)func->vars_list.head;
        assert(var->used_at.len == 0);
        assert(var->assigned_at.len == 0);
        ir_var_delete(var);
    }

    while (func->frames_list.len) {
        // TODO: This should be its own function.
        ir_frame_t *frame = (ir_frame_t *)dlist_pop_front(&func->frames_list);
        map_remove(&func->frame_by_name, frame->name);
        lilycc_free(frame->name);
        lilycc_free(frame);
    }

    lilycc_free(func->args);
    lilycc_free(func->name);
    lilycc_free(func);
}

#pragma endregion func

#pragma region ssa

// Extra temporary data used while building dominance tree.
typedef struct {
    // Pointer to the code that this concerns.
    ir_code_t *code;
    // Parent in the depth-first search tree.
    size_t     parent;
    // ?
    size_t     ancestor;
    // Semidominator.
    size_t     semi;
    // Immediate dominator.
    size_t     idom;
    // Best link.
    size_t     best;
    // Set of nodes whose semidominator this is.
    set_t      bucket;
    // Frontier where this node's dominance ends.
    set_t      frontier;
    // Whether this node uses the variable being analyzed.
    bool       uses_var;
} dom_node_t;

// Depth-first search function.
static void dom_node_dfs(ir_code_t *code, dom_node_t *nodes, ir_func_t *func, size_t *ctr, size_t parent) {
    if (code->visited) {
        return;
    }
    code->visited      = true;
    code->dfs_index    = *ctr;
    nodes[*ctr].code   = code;
    nodes[*ctr].parent = parent;
    parent             = *ctr;
    ++*ctr;
    set_foreach(ir_code_t, succ, &code->succ) {
        dom_node_dfs(succ, nodes, func, ctr, parent);
    }
}

// Compression function for the algorithm of Lengauer and Tarjan.
static void dom_node_compress(dom_node_t *nodes, size_t v) {
    size_t a = nodes[v].ancestor;

    if (a == (size_t)-1) {
        return;
    }

    dom_node_compress(nodes, a);

    if (nodes[nodes[v].best].semi > nodes[nodes[a].best].semi) {
        nodes[v].best = nodes[a].best;
    }

    nodes[v].ancestor = nodes[a].ancestor;
}

// Evaluation function for the algorithm of Lengauer and Tarjan.
static size_t dom_node_eval(dom_node_t *nodes, size_t v) {
    if (nodes[v].ancestor == (size_t)-1) {
        return v;
    } else {
        dom_node_compress(nodes, v);
        return nodes[v].best;
    }
}

// Compute the dominance relations between nodes.
static void compute_dominance(ir_func_t *func, size_t nodes_len, dom_node_t *nodes) {
    // Clear visited flag.
    dlist_foreach_node(ir_code_t, code, &func->code_list) {
        code->visited = false;
    }

    // Do a depth-first search.
    for (size_t i = 0; i < nodes_len; i++) {
        nodes[i].semi     = i;
        nodes[i].best     = i;
        nodes[i].bucket   = PTR_SET_EMPTY;
        nodes[i].ancestor = -1;
        nodes[i].frontier = PTR_SET_EMPTY;
    }
    {
        size_t ctr = 0;
        dom_node_dfs(container_of(func->code_list.head, ir_code_t, node), nodes, func, &ctr, -1);
    }

    for (size_t w = nodes_len - 1; w >= 1; w--) {
        size_t p = nodes[w].parent;

        set_foreach(ir_code_t, pred, &nodes[w].code->pred) {
            size_t v = pred->dfs_index;
            size_t u = dom_node_eval(nodes, v);
            if (nodes[w].semi > nodes[u].semi) {
                nodes[w].semi = nodes[u].semi;
            }
            set_add(&nodes[nodes[w].semi].bucket, (void *)w);
            // Called link in the algorithm:
            nodes[w].ancestor = p;
        }

        set_foreach(void, v0, &nodes[p].bucket) {
            size_t v      = (size_t)v0;
            size_t u      = dom_node_eval(nodes, v);
            nodes[v].idom = nodes[u].semi < nodes[v].semi ? u : nodes[w].parent;
        }
    }

    for (size_t w = 1; w < nodes_len; w++) {
        if (nodes[w].idom != nodes[w].semi) {
            nodes[w].idom = nodes[nodes[w].idom].idom;
        }
    }
    nodes[0].idom = -1;

    // Compute dominance frontiers.
    for (size_t i = 1; i < nodes_len; i++) {
        if (nodes[i].code->pred.len < 2) {
            continue;
        }
        set_foreach(ir_code_t, code, &nodes[i].code->pred) {
            size_t runner = code->dfs_index;
            while (runner != (size_t)-1 && runner != nodes[i].idom) {
                set_add(&nodes[runner].frontier, (void *)i);
                runner = nodes[runner].idom;
            }
        }
    }
}

// Insert a combinator function for `var` into the beginning of `code`.
static void update_or_create_combinator(ir_code_t *code, ir_var_t *dest) {
    ir_insn_t *existing = NULL;
    dlist_foreach_node(ir_insn_t, insn, &code->insns) {
        if (insn->type == IR_INSN_COMBINATOR && insn->returns[0].dest_var == dest) {
            existing = insn;
            return;
        }
    }

    ir_insn_t *comb   = lilycc_calloc(1, sizeof(ir_insn_t));
    comb->type        = IR_INSN_COMBINATOR;
    comb->code        = code;
    comb->combinators = lilycc_calloc(1, code->pred.len * sizeof(ir_combinator_t));
    comb->returns     = lilycc_malloc(sizeof(ir_retval_t));
    comb->returns[0]  = IR_RETVAL_VAR(dest);
    comb->returns_len = 1;

    comb->combinators_len = 0;
    set_foreach(ir_code_t, pred, &code->pred) {
        comb->combinators[comb->combinators_len++] = (ir_combinator_t){
            .bind = IR_OPERAND_VAR(dest),
            .pred = pred,
        };
    }
    set_add(&dest->used_at, comb);

    if (existing) {
        for (size_t i = 0; i < comb->combinators_len; i++) {
            for (size_t x = 0; x < existing->combinators_len; x++) {
                if (existing->combinators[x].pred == comb->combinators[i].pred) {
                    ir_insn_set_operand(comb, i, existing->combinators[x].bind);
                    break;
                }
            }
        }
    }

    set_add(&dest->assigned_at, comb);
    dlist_prepend(&code->insns, &comb->node);

    if (existing) {
        ir_insn_delete(existing);
    }
}

// Search successor nodes depth-first looking for variable usage.
static bool var_usage_dfs(ir_code_t *code, dom_node_t *nodes) {
    if (code->visited) {
        return nodes[code->dfs_index].uses_var;
    }
    code->visited = true;

    bool uses_var = nodes[code->dfs_index].uses_var;
    set_foreach(ir_code_t, succ, &code->succ) {
        uses_var |= var_usage_dfs(succ, nodes);
    }

    nodes[code->dfs_index].uses_var = uses_var;
    return uses_var;
}

// Insert combinator functions.
static void insert_combinators(ir_func_t *func, ir_var_t *var, size_t nodes_len, dom_node_t *nodes) {
    // Nodes at which a phi function is to be inserted.
    set_t frontier = PTR_SET_EMPTY;

    // Mark as not checked for variable usage.
    for (size_t i = 0; i < nodes_len; i++) {
        nodes[i].uses_var = false;
    }
    dlist_foreach_node(ir_code_t, code, &func->code_list) {
        code->visited = false;
    }
    set_foreach(ir_insn_t, insn, &var->used_at) {
        nodes[insn->code->dfs_index].uses_var = true;
    }
    set_foreach(ir_insn_t, expr, &var->assigned_at) {
        // The search starts at each definition so that anything before won't be marked as using it.
        nodes[expr->code->dfs_index].uses_var = true;
        var_usage_dfs(expr->code, nodes);
    }

    // Mark as not having a combinator function.
    dlist_foreach_node(ir_code_t, code, &func->code_list) {
        code->visited = false;
    }
    set_foreach(ir_insn_t, expr, &var->assigned_at) {
        set_addall(&frontier, &nodes[expr->code->dfs_index].frontier);
    }

    bool changed = true;
    while (changed) {
        changed = false;
        set_foreach(void, index0, &frontier) {
            size_t     index = (size_t)index0;
            ir_code_t *code  = nodes[index].code;
            if (code->visited || !nodes[index].uses_var) {
                continue;
            }
            changed       = true;
            code->visited = true;
            update_or_create_combinator(code, var);
            set_addall(&frontier, &nodes[index].frontier);
            break;
        }
    }

    set_clear(&frontier);
}

// Replace variables in an instruction unless it is a phi instruction.
static void replace_insn_var(ir_insn_t *insn, ir_var_t *from, ir_var_t *to) {
    for (size_t i = 0; i < insn->operands_len; i++) {
        ir_operand_t *operand = &insn->operands[i];
        if (operand->type == IR_OPERAND_TYPE_VAR && operand->var == from) {
            operand->var = to;
            set_add(&to->used_at, insn);
        } else if (operand->type == IR_OPERAND_TYPE_MEM) {
            if (operand->mem.base_type == IR_MEMBASE_VAR && operand->mem.base_var == from) {
                operand->mem.base_var = to;
                set_add(&to->used_at, insn);
            }
        }
    }
    set_remove(&from->used_at, insn);
}

// A phi binding uses the value reaching its predecessor, regardless of the phi destination.
static void replace_phi_vars(ir_code_t *pred, ir_code_t *code, ir_var_t *from, ir_var_t *to) {
    dlist_foreach_node(ir_insn_t, insn, &code->insns) {
        if (insn->type != IR_INSN_COMBINATOR) {
            continue;
        }
        for (size_t i = 0; i < insn->combinators_len; i++) {
            ir_combinator_t *binding = &insn->combinators[i];
            if (binding->pred == pred && binding->bind.type == IR_OPERAND_TYPE_VAR && binding->bind.var == from) {
                ir_operand_t value = binding->bind;
                value.var          = to;
                ir_insn_set_operand(insn, i, value);
            }
        }
    }
}

// Rename variables assigned more than once.
static void rename_assignments(ir_func_t *func, ir_code_t *code, ir_var_t *from, ir_var_t *to) {
    if (code->visited) {
        return;
    }
    code->visited = true;

    dlist_foreach_node(ir_insn_t, insn, &code->insns) {
        if (to && insn->type != IR_INSN_COMBINATOR) {
            replace_insn_var(insn, from, to);
        }
        for (size_t i = 0; i < insn->returns_len; i++) {
            if (insn->returns[i].type != IR_RETVAL_TYPE_VAR || insn->returns[i].dest_var != from) {
                continue;
            }
            to = ir_var_create(func, from->prim_type, NULL);
            set_remove(&insn->returns[i].dest_var->assigned_at, insn);
            set_add(&to->assigned_at, insn);
            insn->returns[i].dest_var = to;
        }
    }
    if (to) {
        set_foreach(ir_code_t, succ, &code->succ) {
            replace_phi_vars(code, succ, from, to);
        }
    }
    set_foreach(ir_code_t, succ, &code->succ) {
        rename_assignments(func, succ, from, to);
    }
}

// Convert non-SSA to SSA form.
void ir_func_to_ssa(ir_func_t *func) {
    ir_func_to_ssa_whitelist(func, NULL);
}

void ir_func_to_ssa_whitelist(ir_func_t *func, set_t const *whitelist) {
    if (func->enforce_ssa) {
        return;
    }

    // Converting to SSA form requires deleting trivially unreachable code.
    opt_dead_code_simple(func);

    size_t      nodes_len = func->code_list.len;
    dom_node_t *nodes     = lilycc_calloc(nodes_len, sizeof(dom_node_t));

    compute_dominance(func, nodes_len, nodes);

    bool      complete = true;
    size_t    limit    = func->vars_list.len;
    ir_var_t *var      = (ir_var_t *)func->vars_list.head;
    for (size_t i = 0; i < limit; i++, var = (ir_var_t *)var->node.next) {
        size_t definitions = var->assigned_at.len + (var->arg_index >= 0);
        if (!definitions) {
            continue;
        }
        if (whitelist && !set_contains(whitelist, var)) {
            complete &= definitions <= 1;
            continue;
        }

        // Insert phi functions.
        insert_combinators(func, var, nodes_len, nodes);

        // Rename variable definitions.
        dlist_foreach_node(ir_code_t, code, &func->code_list) {
            code->visited = false;
        }
        rename_assignments(func, (ir_code_t *)func->code_list.head, var, NULL);
    }

    for (size_t i = 0; i < nodes_len; i++) {
        set_clear(&nodes[i].bucket);
        set_clear(&nodes[i].frontier);
    }
    lilycc_free(nodes);
    func->enforce_ssa = complete;
}

#pragma endregion ssa

// Recalculate the predecessors and successors for code blocks.
void ir_func_recalc_flow(ir_func_t *func) {
    dlist_foreach_node(ir_code_t, code, &func->code_list) {
        set_clear(&code->pred);
        set_clear(&code->succ);
    }
    dlist_foreach_node(ir_code_t, code, &func->code_list) {
        dlist_foreach_node(ir_insn_t, insn, &code->insns) {
            if (insn->type == IR_INSN_JUMP || insn->type == IR_INSN_BRANCH) {
                ir_code_t *target = insn->operands[0].mem.base_code;
                set_add(&target->pred, code);
                set_add(&code->succ, target);
            }
        }
    }
}

static bool name_in_use(ir_func_t *func, char const *name) {
    return map_get(&func->code_by_name, name) || map_get(&func->var_by_name, name)
           || map_get(&func->frame_by_name, name);
}

// Generate a new unique name given some prefix.
static char *unique_name(ir_func_t *func, char const *prefix, size_t *counter) {
    char name[64];
    do {
        snprintf(name, sizeof(name), "%s%zu", prefix, (*counter)++);
    } while (name_in_use(func, name));
    return lilycc_strdup(name);
}

// Check that a name isn't already in use.
static void name_free_assert(ir_func_t *func, char *name) {
    if (name_in_use(func, name)) {
        fprintf(stderr, "BUG: The name %%%s is already in use\n", name);
        abort();
    }
}

#pragma region frames

// Create a new stack frame.
// If `name` is `NULL`, its name will be `frame%zu` where `%zu` is a number.
ir_frame_t *ir_frame_create(ir_func_t *func, uint64_t size, uint64_t align, char const *name) {
    if (!align || align & (align - 1)) {
        fprintf(stderr, "BUG: Stack frame does not have power-of-2 alignment\n");
        abort();
    }
    if (size & (align - 1)) {
        fprintf(stderr, "BUG: Stack frame size is not an integer multiple of alignment\n");
        abort();
    }
    ir_frame_t *frame = lilycc_calloc(1, sizeof(ir_frame_t));
    if (name) {
        frame->name = lilycc_strdup(name);
    } else {
        frame->name = unique_name(func, ".frame", &func->frame_name_ctr);
    }
    frame->node      = DLIST_NODE_EMPTY;
    frame->ref_at    = PTR_SET_EMPTY;
    frame->arg_index = -1;
    frame->func      = func;
    frame->size      = size;
    frame->align     = align;
    frame->offset    = 0;
    name_free_assert(func, frame->name);
    map_set(&func->frame_by_name, frame->name, frame);
    dlist_append(&func->frames_list, &frame->node);
    return frame;
}

// Delete an IR stack frame.
void ir_frame_delete(ir_frame_t *frame) {
    set_clear(&frame->ref_at);
    map_remove(&frame->func->frame_by_name, frame->name);
    dlist_remove(&frame->func->frames_list, &frame->node);
    lilycc_free(frame->name);
    lilycc_free(frame);
}

#pragma endregion frames

#pragma region vars

// Create a new variable.
// If `name` is `NULL`, its name will be `var%zu` where `%zu` is a number.
ir_var_t *ir_var_create(ir_func_t *func, ir_prim_t type, char const *name) {
    assert(type < IR_N_PRIM);
    ir_var_t *var = lilycc_calloc(1, sizeof(ir_var_t));
    if (name) {
        var->name = lilycc_strdup(name);
    } else {
        var->name = unique_name(func, ".var", &func->var_name_ctr);
    }
    name_free_assert(func, var->name);
    var->prim_type      = type;
    var->orig_prim_type = type;
    var->func           = func;
    var->assigned_at    = PTR_SET_EMPTY;
    var->used_at        = PTR_SET_EMPTY;
    var->node           = DLIST_NODE_EMPTY;
    var->arg_index      = -1;

    // Intentionally reversed; causes range to be calculated properly when assigned.
    var->range_minu = ir_prim_max(type, false);
    var->range_maxu = UI128_ZERO;
    var->range_minu = ir_prim_max(type, true);
    var->range_maxu = ir_prim_min(type, true);

    dlist_append(&func->vars_list, &var->node);
    map_set(&func->var_by_name, var->name, var);
    return var;
}

// Delete an IR variable, removing all assignments and references in the process.
// TODO: A variant is needed that only deletes if it would not have side effects.
void ir_var_delete(ir_var_t *var) {
    // Delete variable's usages.
    set_t to_delete = PTR_SET_EMPTY;
    set_addall(&to_delete, &var->used_at);
    set_addall(&to_delete, &var->assigned_at);
    set_foreach(ir_insn_t, insn, &to_delete) {
        ir_insn_delete(insn);
    }
    set_clear(&to_delete);

    if (var->arg_index >= 0) {
        // Turn function arg into variable-less.
        var->func->args[var->arg_index].arg_type     = IR_FUNCARG_TYPE_IGNORED;
        var->func->args[var->arg_index].ignored_prim = var->prim_type;
    }
#ifndef NDEBUG
    for (size_t i = 0; i < var->func->args_len; i++) {
        if (var->func->args[i].arg_type == IR_FUNCARG_TYPE_VAR) {
            assert(var->func->args[i].var != var);
        }
    }
#endif

    // Delete the variable itself.
    map_remove(&var->func->var_by_name, var->name);
    dlist_remove(&var->func->vars_list, &var->node);
    lilycc_free(var->name);
    lilycc_free(var);
}

// Replace all references to a variable with a constant.
// Does not replace assignments, nor does it delete the variable.
void ir_var_replace(ir_var_t *var, ir_operand_t value) {
    assert(value.type != IR_OPERAND_TYPE_MEM);
    if (value.type == IR_OPERAND_TYPE_VAR && value.var == var) {
        return;
    }
    for (set_ent_t const *ent; (ent = set_next(&var->used_at, NULL));) {
        ir_insn_t *insn = ent->value;
        for (size_t i = 0; i < insn->combinators_len; i++) {
            ir_operand_t const *operand
                = insn->type == IR_INSN_COMBINATOR ? &insn->combinators[i].bind : &insn->operands[i];
            if (operand->type == IR_OPERAND_TYPE_VAR && operand->var == var) {
                ir_insn_set_operand(insn, i, value);
            } else if (
                operand->type == IR_OPERAND_TYPE_MEM && operand->mem.base_type == IR_MEMBASE_VAR
                && operand->mem.base_var == var
            ) {
                ir_prim_t data_type = operand->mem.data_type;
                switch (value.type) {
                    case IR_OPERAND_TYPE_CONST:
                        // Make it absolute and add the constant to the offset.
                        ir_insn_set_operand(
                            insn,
                            i,
                            IR_OPERAND_MEM(IR_MEMREF(
                                data_type,
                                IR_BADDR_ABS(),
                                .offset = operand->mem.offset + (int64_t)value.iconst.constl
                            ))
                        );
                        break;

                    case IR_OPERAND_TYPE_UNDEF:
                        // Since there's no undefined address base, make this a null deref instead.
                        ir_insn_set_operand(insn, i, IR_OPERAND_MEM(IR_MEMREF(data_type, IR_BADDR_ABS(), .offset = 0)));
                        break;

                    case IR_OPERAND_TYPE_VAR:
                        // Simply replace the variable.
                        ir_insn_set_operand(
                            insn,
                            i,
                            IR_OPERAND_MEM(IR_MEMREF(data_type, IR_BADDR_VAR(value.var), .offset = operand->mem.offset))
                        );
                        break;

                    case IR_OPERAND_TYPE_REG:
                        // Simply replace the variable.
                        ir_insn_set_operand(
                            insn,
                            i,
                            IR_OPERAND_MEM(
                                IR_MEMREF(data_type, IR_BADDR_REG(value.regno), .offset = operand->mem.offset)
                            )
                        );
                        break;

                    case IR_OPERAND_TYPE_MEM:
                    case IR_OPERAND_TYPE_STRUCT: UNREACHABLE();
                }
            }
        }
    }
    assert(var->used_at.len == 0);
}

#pragma endregion vars

#pragma region code

ir_code_t *ir_code_create_impl(ir_func_t *func, char const *name) {
    ir_code_t *code = lilycc_calloc(1, sizeof(ir_code_t));
    code->func      = func;
    code->pred      = PTR_SET_EMPTY;
    code->succ      = PTR_SET_EMPTY;
    code->node      = DLIST_NODE_EMPTY;
    if (name) {
        code->name = lilycc_strdup(name);
    } else {
        code->name = unique_name(func, ".code", &func->code_name_ctr);
    }
    name_free_assert(func, code->name);
    map_set(&func->code_by_name, code->name, code);
    return code;
}

// Create a new IR code block.
// If `name` is `NULL`, its name will be `code%zu` where `%zu` is a number.
ir_code_t *ir_code_create(ir_func_t *func, char const *name) {
    ir_code_t *code = ir_code_create_impl(func, name);
    dlist_append(&func->code_list, &code->node);
    return code;
}

// Create a new IR code block and place it after `pred` in the schedule.
// If `name` is `NULL`, its name will be `code%zu` where `%zu` is a number.
ir_code_t *ir_code_create_after(ir_code_t *pred, char const *name) {
    ir_code_t *code = ir_code_create_impl(pred->func, name);
    dlist_insert_after(&pred->func->code_list, &pred->node, &code->node);
    return code;
}

// Remove a predecessor from a combinator.
static void remove_combinator_path(ir_insn_t *expr, ir_code_t *code) {
    for (size_t i = 0; i < expr->combinators_len; i++) {
        if (expr->combinators[i].pred == code) {
            ir_unmark_used(expr->combinators[i].bind, expr);
            array_remove(expr->combinators, sizeof(ir_combinator_t), expr->combinators_len, NULL, i);
            expr->combinators_len--;
            break;
        }
    }
    if (expr->combinators_len == 1) {
        ir_var_replace(expr->returns[0].dest_var, expr->combinators[0].bind);
        ir_insn_delete(expr);
    }
}

// Delete an IR code block and all contained instructions.
void ir_code_delete(ir_code_t *code) {
    // Remove this code as predecessor/successor.
    set_foreach(ir_code_t, pred, &code->pred) {
        set_remove(&pred->succ, code);
        // Delete jump instructions to this code.
        ir_insn_t *insn = container_of(pred->insns.head, ir_insn_t, node);
        while (insn) {
            ir_insn_t *next = container_of(insn->node.next, ir_insn_t, node);
            if ((insn->type == IR_INSN_JUMP || insn->type == IR_INSN_BRANCH)
                && insn->operands[0].mem.base_code == code) {
                ir_insn_delete(insn);
            }

            insn = next;
        }
    }
    set_foreach(ir_code_t, succ, &code->succ) {
        set_remove(&succ->pred, code);
        // Update phi nodes in successors.
        ir_insn_t *insn = container_of(succ->insns.head, ir_insn_t, node);
        while (insn) {
            ir_insn_t *next = container_of(insn->node.next, ir_insn_t, node);
            if (insn->type == IR_INSN_COMBINATOR) {
                remove_combinator_path(insn, code);
            }
            insn = next;
        }
    }
    // Delete all instructions.
    while (code->insns.len) {
        ir_insn_delete((void *)code->insns.head);
    }
    // Release memory.
    map_remove(&code->func->code_by_name, code->name);
    dlist_remove(&code->func->code_list, &code->node);
    set_clear(&code->pred);
    set_clear(&code->succ);
    lilycc_free(code->name);
    lilycc_free(code);
}

#pragma endregion code

#pragma region insn

// Delete an instruction from the code.
void ir_insn_delete(ir_insn_t *insn) {
    // Debug-assert return lengths.
    switch (insn->type) {
        case IR_INSN_EXPR2:
        case IR_INSN_EXPR1:
        case IR_INSN_LEA:
        case IR_INSN_LOAD:
        case IR_INSN_ALLOCA:
        case IR_INSN_COMBINATOR: assert(insn->returns_len == 1); break;
        case IR_INSN_JUMP:
        case IR_INSN_BRANCH:
        case IR_INSN_STORE:
        case IR_INSN_RETURN:
        case IR_INSN_MEMCPY:
        case IR_INSN_MEMSET:
        case IR_INSN_CALLFRAME_ENTER:
        case IR_INSN_CALLFRAME_EXIT:
        case IR_INSN_MARK_USED:
        case IR_INSN_EPILOGUE: assert(insn->returns_len == 0); break;
        case IR_INSN_CALL: assert(insn->returns_len <= 1); break;
        case IR_INSN_MACHINE:
        case IR_INSN_CLOBBER: break;
    }

    // Debug-assert parameter lengths.
    switch (insn->type) {
        case IR_INSN_EXPR1:
        case IR_INSN_LEA:
        case IR_INSN_LOAD:
        case IR_INSN_JUMP:
        case IR_INSN_ALLOCA:
        case IR_INSN_CALLFRAME_ENTER:
        case IR_INSN_CALLFRAME_EXIT: assert(insn->operands_len == 1); break;
        case IR_INSN_BRANCH:
        case IR_INSN_STORE:
        case IR_INSN_EXPR2: assert(insn->operands_len == 2); break;
        case IR_INSN_COMBINATOR: assert(insn->operands_len > 0); break;
        case IR_INSN_RETURN: assert(insn->operands_len <= 1); break;
        case IR_INSN_MEMCPY: assert(insn->operands_len == 3); break;
        case IR_INSN_MEMSET: assert(insn->operands_len == 3); break;
        case IR_INSN_EPILOGUE:
        case IR_INSN_CLOBBER: assert(insn->operands_len == 0); break;
        case IR_INSN_CALL:
        case IR_INSN_MACHINE:
        case IR_INSN_MARK_USED: break;
    }

    if (insn->type == IR_INSN_COMBINATOR) {
        for (size_t i = 0; i < insn->combinators_len; i++) {
            ir_unmark_used(insn->combinators[i].bind, insn);
            if (insn->combinators[i].bind.type == IR_OPERAND_TYPE_MEM
                && insn->combinators[i].bind.mem.base_type == IR_MEMBASE_SYM) {
                lilycc_free(insn->combinators[i].bind.mem.base_sym);
            }
        }
        lilycc_free(insn->combinators);
    } else {
        for (size_t i = 0; i < insn->operands_len; i++) {
            ir_unmark_used(insn->operands[i], insn);
            if (insn->operands[i].type == IR_OPERAND_TYPE_MEM && insn->operands[i].mem.base_type == IR_MEMBASE_SYM) {
                lilycc_free(insn->operands[i].mem.base_sym);
            } else if (
                insn->operands[i].type == IR_OPERAND_TYPE_MEM && insn->operands[i].mem.base_type == IR_MEMBASE_FRAME
            ) {
                set_remove(&insn->operands[i].mem.base_frame->ref_at, insn);
            } else if (insn->operands[i].type == IR_OPERAND_TYPE_STRUCT) {
                set_remove(&insn->operands[i].struct_frame->ref_at, insn);
            }
        }
        lilycc_free(insn->operands);
    }
    for (size_t i = 0; i < insn->returns_len; i++) {
        if (insn->returns[i].type == IR_RETVAL_TYPE_VAR) {
            set_remove(&insn->returns[i].dest_var->assigned_at, insn);
        } else if (insn->returns[i].type == IR_RETVAL_TYPE_STRUCT) {
            set_remove(&insn->returns[i].dest_struct->ref_at, insn);
        }
    }
    lilycc_free(insn->returns);
    dlist_remove(&insn->code->insns, &insn->node);
    lilycc_free(insn);
}

// Set an IR instruction's operand by index.
void ir_insn_set_operand(ir_insn_t *insn, size_t index, ir_operand_t operand) {
    assert(index < insn->operands_len);

    if (operand.type == IR_OPERAND_TYPE_VAR) {
        assert(operand.var);
    } else if (operand.type == IR_OPERAND_TYPE_STRUCT) {
        assert(operand.struct_frame);
    } else if (operand.type == IR_OPERAND_TYPE_MEM) {
        if (operand.mem.base_type == IR_MEMBASE_VAR) {
            assert(operand.mem.base_var);
        } else if (operand.mem.base_type == IR_MEMBASE_CODE) {
            assert(operand.mem.base_code);
        } else if (operand.mem.base_type == IR_MEMBASE_FRAME) {
            assert(operand.mem.base_frame);
        } else if (operand.mem.base_type == IR_MEMBASE_SYM) {
            assert(operand.mem.base_sym);
        }
    }

    switch (insn->type) {
        case IR_INSN_MACHINE: break;
        case IR_INSN_CALL:
            if (index == 0) {
                assert(operand.type == IR_OPERAND_TYPE_MEM);
                break;
            }
            if (insn->type == IR_INSN_CALL && operand.type == IR_OPERAND_TYPE_STRUCT) {
                for (size_t i = 1; i < insn->operands_len; i++) {
                    if (i != index && insn->operands[i].type == IR_OPERAND_TYPE_STRUCT) {
                        assert(insn->operands[i].struct_frame != operand.struct_frame);
                    }
                }
            }
            __attribute__((fallthrough));
        case IR_INSN_RETURN: assert(operand.type != IR_OPERAND_TYPE_MEM); break;
        case IR_INSN_ALLOCA:
        case IR_INSN_COMBINATOR:
        case IR_INSN_EXPR2:
        case IR_INSN_EXPR1:
            assert(operand.type != IR_OPERAND_TYPE_MEM && operand.type != IR_OPERAND_TYPE_STRUCT);
            break;
        case IR_INSN_JUMP:
        case IR_INSN_BRANCH:
        case IR_INSN_LEA:
        case IR_INSN_LOAD:
        case IR_INSN_STORE:
            if (index == 0) {
                assert(operand.type == IR_OPERAND_TYPE_MEM);
            } else {
                assert(operand.type != IR_OPERAND_TYPE_MEM);
            }
            break;
        case IR_INSN_MEMCPY:
        case IR_INSN_MEMSET:
            if (index < 2) {
                assert(operand.type == IR_OPERAND_TYPE_MEM);
            } else {
                assert(operand.type != IR_OPERAND_TYPE_MEM);
            }
            break;
        case IR_INSN_MARK_USED:
        case IR_INSN_CLOBBER:
        case IR_INSN_CALLFRAME_ENTER:
        case IR_INSN_CALLFRAME_EXIT:
        case IR_INSN_EPILOGUE: UNREACHABLE();
    }

    // Clean up old operand.
    ir_operand_t old = insn->type == IR_INSN_COMBINATOR ? insn->combinators[index].bind : insn->operands[index];
    if (old.type == IR_OPERAND_TYPE_MEM && old.mem.base_type == IR_MEMBASE_SYM) {
        lilycc_free(old.mem.base_sym);
    }
    ir_unmark_used(old, insn);

    // Install new operand.
    if (operand.type == IR_OPERAND_TYPE_MEM && operand.mem.base_type == IR_MEMBASE_SYM) {
        operand.mem.base_sym = lilycc_strdup(operand.mem.base_sym);
    }
    ir_mark_used(operand, insn);
    if (insn->type == IR_INSN_COMBINATOR) {
        insn->combinators[index].bind = operand;
    } else {
        insn->operands[index] = operand;
    }

    // Re-add other operands' vars to this insn (in case a var is used in two operands, one of which was just replaced).
    if (insn->type == IR_INSN_COMBINATOR) {
        for (size_t i = 0; i < insn->combinators_len; i++) {
            if (i != index) {
                ir_mark_used(insn->combinators[i].bind, insn);
            }
        }
    } else {
        for (size_t i = 0; i < insn->operands_len; i++) {
            if (i != index) {
                ir_mark_used(insn->operands[i], insn);
            }
        }
    }
}

// Set an IR instruction's return variable by index.
void ir_insn_set_return(ir_insn_t *insn, size_t index, ir_retval_t dest) {
    assert(index < insn->returns_len);
    if (insn->returns[index].type == IR_RETVAL_TYPE_STRUCT) {
        set_remove(&insn->returns[index].dest_struct->ref_at, insn);
    } else if (insn->returns[index].type == IR_RETVAL_TYPE_VAR) {
        set_remove(&insn->returns[index].dest_var->assigned_at, insn);
    }
    insn->returns[index] = dest;
    if (dest.type == IR_RETVAL_TYPE_STRUCT) {
        assert(dest.dest_struct);
        set_add(&dest.dest_struct->ref_at, insn);
    } else if (dest.type == IR_RETVAL_TYPE_VAR) {
        assert(dest.dest_var);
        assert(!set_contains(&dest.dest_var->assigned_at, insn));
        set_add(&dest.dest_var->assigned_at, insn);
    }
}

// Is a jump, branch or return?
static bool ir_is_jbr(ir_insn_t const *insn) {
    return insn->type == IR_INSN_BRANCH || insn->type == IR_INSN_JUMP || insn->type == IR_INSN_RETURN;
}

// Is forbidden after a jump, branch or return?
static bool ir_not_after_jbr(ir_insn_t const *next) {
    return next->type != IR_INSN_BRANCH && next->type != IR_INSN_JUMP && next->type != IR_INSN_RETURN
           && next->type != IR_INSN_MACHINE;
}

// Helper function that emplaces a new IR instruction at the desired location.
static void ir_emplace_insn(ir_insnloc_t loc, ir_insn_t *insn) {
    ir_insn_t *prev = NULL;
    ir_insn_t *next = NULL;
    switch (loc.type) {
        case IR_INSNLOC_PREPEND_CODE: next = container_of(loc.code->insns.head, ir_insn_t, node); break;
        case IR_INSNLOC_APPEND_CODE: prev = container_of(loc.code->insns.tail, ir_insn_t, node); break;
        case IR_INSNLOC_AFTER_INSN:
            prev = loc.insn;
            next = container_of(loc.insn->node.next, ir_insn_t, node);
            break;
        case IR_INSNLOC_BEFORE_INSN:
            prev = container_of(loc.insn->node.prev, ir_insn_t, node);
            next = loc.insn;
            break;
        default: UNREACHABLE();
    }

    // IR precondition assertions.
    if ((ir_is_jbr(insn) && next && ir_not_after_jbr(next)) || (ir_not_after_jbr(insn) && prev && ir_is_jbr(prev))) {
        fprintf(stderr, "BUG: Cannot place IR jump, branch or return before an instruction not in that list\n");
        abort();
    }

    switch (loc.type) {
        case IR_INSNLOC_PREPEND_CODE:
            dlist_prepend(&loc.code->insns, &insn->node);
            insn->code = loc.code;
            break;
        case IR_INSNLOC_APPEND_CODE:
            dlist_append(&loc.code->insns, &insn->node);
            insn->code = loc.code;
            break;
        case IR_INSNLOC_AFTER_INSN:
            dlist_insert_after(&loc.insn->code->insns, &loc.insn->node, &insn->node);
            insn->code = loc.insn->code;
            break;
        case IR_INSNLOC_BEFORE_INSN:
            dlist_insert_before(&loc.insn->code->insns, &loc.insn->node, &insn->node);
            insn->code = loc.insn->code;
            break;
    }
}

// Helper function to allocate an `ir_insn_t`.
static ir_insn_t *alloc_ir_insn(size_t operands_len, size_t returns_len) {
    ir_insn_t *insn = lilycc_calloc(1, sizeof(ir_insn_t));
    if (operands_len) {
        insn->operands     = lilycc_calloc(operands_len, sizeof(ir_operand_t));
        insn->operands_len = operands_len;
    }
    if (returns_len) {
        insn->returns     = lilycc_calloc(returns_len, sizeof(ir_retval_t));
        insn->returns_len = returns_len;
    }
    return insn;
}

// Helper function for creating an `ir_insn_t`.
static ir_insn_t *ir_create_insn(
    ir_insnloc_t loc, ir_insn_type_t type, bool has_dest, ir_retval_t dest, size_t operands_len, ir_operand_t *operands
) {
    ir_insn_t *insn    = lilycc_calloc(1, sizeof(ir_insn_t));
    insn->type         = type;
    insn->operands     = operands;
    insn->operands_len = operands_len;
    if (has_dest) {
        insn->returns     = lilycc_malloc(sizeof(ir_retval_t));
        insn->returns_len = 1;
        if (dest.type == IR_RETVAL_TYPE_STRUCT) {
            assert(dest.dest_struct);
            set_add(&dest.dest_struct->ref_at, insn);
        } else if (dest.type == IR_RETVAL_TYPE_VAR) {
            assert(dest.dest_var);
            if (ir_insnloc_code(loc)->func->enforce_ssa
                && (dest.dest_var->assigned_at.len || dest.dest_var->arg_index >= 0)) {
                fprintf(stderr, "BUG: SSA IR variable %%%s assigned twice\n", dest.dest_var->name);
                abort();
            }
            set_add(&dest.dest_var->assigned_at, insn);
        }
        insn->returns[0] = dest;
    }
    for (size_t i = 0; i < operands_len; i++) {
#ifndef NDEBUG
        if (insn->operands[i].type == IR_OPERAND_TYPE_VAR) {
            assert(insn->operands[i].var);
        } else if (insn->operands[i].type == IR_OPERAND_TYPE_MEM) {
            if (insn->operands[i].mem.base_type == IR_MEMBASE_VAR) {
                assert(insn->operands[i].mem.base_var);
            } else if (insn->operands[i].mem.base_type == IR_MEMBASE_CODE) {
                assert(insn->operands[i].mem.base_code);
            } else if (insn->operands[i].mem.base_type == IR_MEMBASE_FRAME) {
                assert(insn->operands[i].mem.base_frame);
            } else if (insn->operands[i].mem.base_type == IR_MEMBASE_SYM) {
                assert(insn->operands[i].mem.base_sym);
            }
        }
#endif

        ir_mark_used(insn->operands[i], insn);
        if (insn->operands[i].type == IR_OPERAND_TYPE_MEM && insn->operands[i].mem.base_type == IR_MEMBASE_SYM) {
            insn->operands[i].mem.base_sym = lilycc_strdup(insn->operands[i].mem.base_sym);
        }
    }
    ir_emplace_insn(loc, insn);
    return insn;
}

// Helper function for creating an `ir_insn_t`.
static ir_insn_t *ir_create_insn_va(
    ir_insnloc_t loc, ir_insn_type_t type, bool has_dest, ir_retval_t dest, size_t operands_len, ...
) {
    ir_operand_t *operands = lilycc_calloc(operands_len, sizeof(ir_operand_t));
    va_list       l;
    va_start(l, operands_len);
    for (size_t i = 0; i < operands_len; i++) {
        operands[i] = va_arg(l, ir_operand_t);
    }
    va_end(l);
    return ir_create_insn(loc, type, has_dest, dest, operands_len, operands);
}

#pragma endregion insn

#pragma region ir_add

// Add a combinator function to a code block.
// Takes ownership of the `from` array.
ir_insn_t *ir_add_combinator(ir_insnloc_t loc, ir_var_t *dest, size_t from_len, ir_combinator_t *from) {
    ir_insn_t *insn       = alloc_ir_insn(0, 1);
    insn->type            = IR_INSN_COMBINATOR;
    insn->combinators_len = from_len;
    insn->combinators     = from;
    insn->returns[0]      = IR_RETVAL_VAR(dest);
    if (ir_insnloc_code(loc)->func->enforce_ssa && (dest->assigned_at.len || dest->arg_index >= 0)) {
        fprintf(stderr, "BUG: SSA IR variable %%%s assigned twice\n", dest->name);
        abort();
    }
    for (size_t i = 0; i < from_len; i++) {
        if (ir_operand_prim(from[i].bind) != dest->prim_type) {
            fprintf(stderr, "BUG: IR phi has conflicting bind and return types\n");
            abort();
        }
        ir_mark_used(from[i].bind, insn);
    }
    set_add(&dest->assigned_at, insn);
    ir_emplace_insn(loc, insn);
    return insn;
}

// Add an expression to a code block.
ir_insn_t *ir_add_expr1(ir_insnloc_t loc, ir_retval_t dest, ir_op1_type_t oper, ir_operand_t operand) {
    assert(oper < IR_N_OP1);
    bool enforce_cmp_bool = ir_insnloc_code(loc)->func->enforce_cmp_bool;
    if (operand.type == IR_OPERAND_TYPE_MEM || operand.type == IR_OPERAND_TYPE_STRUCT) {
        fprintf(stderr, "BUG: IR expr1 operands must not be MEM nor STRUCT\n");
        abort();
    }
    switch (oper) {
        case IR_OP1_zeroext:
        case IR_OP1_signext:
            if (dest.type == IR_RETVAL_TYPE_VAR && !ir_prim_is_integer_or_bool(dest.dest_var->prim_type)) {
                fprintf(stderr, "BUG: IR %s must return an integer type or bool\n", ir_op1_names[oper]);
                abort();
            }
            if (!ir_prim_is_integer_or_bool(ir_operand_prim(operand))) {
                fprintf(stderr, "BUG: IR %s takes an integer type or bool\n", ir_op1_names[oper]);
                abort();
            }
            break;
        case IR_OP1_bitcast: // Any cast is allowed, but illegal values are UB.
            break;
        case IR_OP1_seqz:
        case IR_OP1_snez:
            if (dest.type == IR_RETVAL_TYPE_VAR) {
                if (dest.dest_var->prim_type != IR_PRIM_bool && enforce_cmp_bool) {
                    fprintf(stderr, "BUG: IR %s must return a boolean\n", ir_op1_names[oper]);
                    abort();
                } else if (dest.dest_var->prim_type != IR_PRIM_bool && !ir_prim_is_integer(dest.dest_var->prim_type)) {
                    fprintf(stderr, "BUG: IR %s accepts a boolean or integer type\n", ir_op1_names[oper]);
                    abort();
                }
            }
            break;
        case IR_OP1_mov:
        case IR_OP1_neg:
        case IR_OP1_bneg:
            if (dest.type == IR_RETVAL_TYPE_VAR && operand.type != IR_OPERAND_TYPE_REG
                && ir_operand_prim(operand) != dest.dest_var->prim_type) {
                fprintf(stderr, "BUG: IR %s has conflicting operand and return types\n", ir_op1_names[oper]);
                abort();
            }
            break;
        case IR_N_OP1: UNREACHABLE();
    }

    ir_insn_t *insn = ir_create_insn_va(loc, IR_INSN_EXPR1, true, dest, 1, operand);
    insn->op1       = oper;
    return insn;
}

// Add an expression to a code block.
ir_insn_t *ir_add_expr2(ir_insnloc_t loc, ir_retval_t dest, ir_op2_type_t oper, ir_operand_t lhs, ir_operand_t rhs) {
    // TODO: Enforce no additive operations for bool.
    assert(oper < IR_N_OP2);
    bool      enforce_cmp_bool = ir_insnloc_code(loc)->func->enforce_cmp_bool;
    ir_prim_t lhs_prim         = lhs.type != IR_OPERAND_TYPE_REG ? ir_operand_prim(lhs) : IR_N_PRIM;
    ir_prim_t rhs_prim         = rhs.type != IR_OPERAND_TYPE_REG ? ir_operand_prim(rhs) : IR_N_PRIM;
    if (lhs.type == IR_OPERAND_TYPE_MEM || lhs.type == IR_OPERAND_TYPE_STRUCT || rhs.type == IR_OPERAND_TYPE_MEM
        || rhs.type == IR_OPERAND_TYPE_STRUCT) {
        fprintf(stderr, "BUG: IR expr1 operands must not be MEM nor STRUCT\n");
        abort();
    }
    if (lhs.type != IR_OPERAND_TYPE_REG && rhs.type != IR_OPERAND_TYPE_REG && lhs_prim != rhs_prim) {
        fprintf(stderr, "BUG: IR %s has conflicting operand types\n", ir_op2_names[oper]);
        abort();
    }
    if (oper >= IR_OP2_sgtu && oper <= IR_OP2_sne) {
        if (dest.type == IR_RETVAL_TYPE_VAR) {
            if (dest.dest_var->prim_type != IR_PRIM_bool && enforce_cmp_bool) {
                fprintf(stderr, "BUG: IR %s must return a boolean\n", ir_op2_names[oper]);
                abort();
            } else if (dest.dest_var->prim_type != IR_PRIM_bool && !ir_prim_is_integer(dest.dest_var->prim_type)) {
                fprintf(stderr, "BUG: IR %s must return a boolean or integer type\n", ir_op2_names[oper]);
                abort();
            }
        }
    } else {
        if (dest.type == IR_RETVAL_TYPE_VAR
            && ((lhs.type != IR_OPERAND_TYPE_REG && lhs_prim != dest.dest_var->prim_type)
                || (rhs.type != IR_OPERAND_TYPE_REG && rhs_prim != dest.dest_var->prim_type))) {
            fprintf(stderr, "BUG: IR %s has conflicting operand and return types\n", ir_op2_names[oper]);
            abort();
        }
    }
    ir_insn_t *insn = ir_create_insn_va(loc, IR_INSN_EXPR2, true, dest, 2, lhs, rhs);
    insn->op2       = oper;
    return insn;
}

// Add a clobbering intrinsic.
ir_insn_t *ir_add_clobber(ir_insnloc_t loc, size_t returns_len, ir_retval_t const *returns) {
    ir_insn_t *insn = alloc_ir_insn(0, returns_len);
    insn->type      = IR_INSN_CLOBBER;
    for (size_t i = 0; i < returns_len; i++) {
        insn->returns[i] = returns[i];
        assert(insn->returns[i].type == IR_RETVAL_TYPE_REG);
    }
    insn->flags = IR_INSN_FLAG_NOREORDER;
    ir_emplace_insn(loc, insn);
    return insn;
}

// Add a clobbering intrinsic.
// The remaining arguments are of type `ir_retval_t const`.
ir_insn_t *ir_add_clobber_va(ir_insnloc_t loc, size_t returns_len, ...) {
    ir_insn_t *insn = alloc_ir_insn(0, returns_len);
    insn->type      = IR_INSN_CLOBBER;
    va_list l;
    va_start(l, returns_len);
    for (size_t i = 0; i < returns_len; i++) {
        insn->returns[i] = va_arg(l, ir_retval_t);
        assert(insn->returns[i].type == IR_RETVAL_TYPE_REG);
    }
    va_end(l);
    ir_emplace_insn(loc, insn);
    return insn;
}



// Add a load effective address of a stack frame to a code block.
ir_insn_t *ir_add_lea_stack(ir_insnloc_t loc, ir_retval_t dest, ir_frame_t *frame, uint64_t offset) {
    return ir_create_insn_va(
        loc,
        IR_INSN_LEA,
        true,
        dest,
        1,
        IR_OPERAND_MEM(IR_MEMREF(IR_N_PRIM, IR_BADDR_FRAME(frame), .offset = offset))
    );
}

// Add a load effective address of a symbol to a code block.
ir_insn_t *ir_add_lea_symbol(ir_insnloc_t loc, ir_retval_t dest, char const *symbol, uint64_t offset) {
    return ir_create_insn_va(
        loc,
        IR_INSN_LEA,
        true,
        dest,
        1,
        IR_OPERAND_MEM(IR_MEMREF(IR_N_PRIM, IR_BADDR_SYM((char *)symbol), .offset = offset))
    );
}

// Add a load effective address.
ir_insn_t *ir_add_lea(ir_insnloc_t loc, ir_retval_t dest, ir_memref_t memref) {
    return ir_create_insn_va(loc, IR_INSN_LEA, true, dest, 1, IR_OPERAND_MEM(memref));
}

// Add a memory load to a code block.
ir_insn_t *ir_add_load(ir_insnloc_t loc, ir_retval_t dest, ir_memref_t memref) {
    ir_insn_t *insn  = ir_create_insn_va(loc, IR_INSN_LOAD, true, dest, 1, IR_OPERAND_MEM(memref));
    insn->flags     |= IR_INSN_FLAG_SIDE_EFFECTS;
    return insn;
}

// Add a memory store to a code block.
ir_insn_t *ir_add_store(ir_insnloc_t loc, ir_operand_t src, ir_memref_t memref) {
    ir_insn_t *insn  = ir_create_insn_va(loc, IR_INSN_STORE, false, (ir_retval_t){}, 2, IR_OPERAND_MEM(memref), src);
    insn->flags     |= IR_INSN_FLAG_SIDE_EFFECTS;
    return insn;
}


// Add a dynamic stack allocation.
ir_insn_t *ir_add_alloca(ir_insnloc_t loc, ir_retval_t dest, ir_operand_t size) {
    return ir_create_insn_va(loc, IR_INSN_ALLOCA, true, dest, 1, size);
}

// Add a call frame entry marker.
ir_insn_t *ir_add_callframe_enter(ir_insnloc_t loc, ir_frame_t *frame) {
    ir_insn_t *tmp = ir_create_insn_va(
        loc,
        IR_INSN_CALLFRAME_ENTER,
        false,
        (ir_retval_t){},
        1,
        IR_OPERAND_MEM(IR_MEMREF(IR_N_PRIM, IR_BADDR_FRAME(frame)))
    );
    tmp->flags |= IR_INSN_FLAG_NOREORDER;
    return tmp;
}

// Add a call frame exit marker.
ir_insn_t *ir_add_callframe_exit(ir_insnloc_t loc, ir_frame_t *frame) {
    ir_insn_t *tmp = ir_create_insn_va(
        loc,
        IR_INSN_CALLFRAME_EXIT,
        false,
        (ir_retval_t){},
        1,
        IR_OPERAND_MEM(IR_MEMREF(IR_N_PRIM, IR_BADDR_FRAME(frame)))
    );
    tmp->flags |= IR_INSN_FLAG_NOREORDER;
    return tmp;
}

// Add a variable usage marker.
ir_insn_t *ir_add_mark_used(ir_insnloc_t loc, size_t operands_len, ir_operand_t const *operands) {
    ir_insn_t *insn = alloc_ir_insn(operands_len, 0);
    insn->type      = IR_INSN_MARK_USED;
    for (size_t i = 0; i < operands_len; i++) {
        insn->operands[i] = operands[i];
        ir_mark_used(insn->operands[i], insn);
        if (insn->operands[i].type == IR_OPERAND_TYPE_MEM && insn->operands[i].mem.base_type == IR_MEMBASE_SYM) {
            insn->operands[i].mem.base_sym = lilycc_strdup(insn->operands[i].mem.base_sym);
        }
    }
    insn->flags = IR_INSN_FLAG_NOREORDER;
    ir_emplace_insn(loc, insn);
    return insn;
}

// Add a function epilogue placeholder.
ir_insn_t *ir_add_epilogue(ir_insnloc_t loc) {
    return ir_create_insn(loc, IR_INSN_EPILOGUE, false, (ir_retval_t){}, 0, NULL);
}

// Add a variable usage marker.
ir_insn_t *ir_add_mark_used_va(ir_insnloc_t loc, size_t operands_len, ...) {
    ir_insn_t *insn = alloc_ir_insn(operands_len, 0);
    va_list    l;
    insn->type = IR_INSN_MARK_USED;
    va_start(l, operands_len);
    for (size_t i = 0; i < operands_len; i++) {
        insn->operands[i] = va_arg(l, ir_operand_t);
        ir_mark_used(insn->operands[i], insn);
        if (insn->operands[i].type == IR_OPERAND_TYPE_MEM && insn->operands[i].mem.base_type == IR_MEMBASE_SYM) {
            insn->operands[i].mem.base_sym = lilycc_strdup(insn->operands[i].mem.base_sym);
        }
    }
    va_end(l);
    insn->flags = IR_INSN_FLAG_NOREORDER;
    ir_emplace_insn(loc, insn);
    return insn;
}


// Add a memory filling intrinsic.
// The fill value must be i8.
ir_insn_t *ir_add_memset(ir_insnloc_t loc, ir_memref_t dest, ir_operand_t fill, ir_operand_t size) {
    return ir_create_insn_va(loc, IR_INSN_MEMSET, false, (ir_retval_t){}, 3, IR_OPERAND_MEM(dest), fill, size);
}

// Add a memory copying intrinsic.
ir_insn_t *ir_add_memcpy(ir_insnloc_t loc, ir_memref_t dest, ir_memref_t src, ir_operand_t size) {
    return ir_create_insn_va(
        loc,
        IR_INSN_MEMCPY,
        false,
        (ir_retval_t){},
        3,
        IR_OPERAND_MEM(dest),
        IR_OPERAND_MEM(src),
        size
    );
}

// Emit a pointer to mem and advance loc past the lea.
ir_operand_t ir_gen_address(ir_insnloc_t *loc, ir_memref_t mem, ir_prim_t ptr_prim) {
    ir_var_t *ptr = ir_var_create(ir_insnloc_code(*loc)->func, ptr_prim, NULL);
    *loc          = IR_AFTER_INSN(ir_add_lea(*loc, IR_RETVAL_VAR(ptr), mem));
    return IR_OPERAND_VAR(ptr);
}

// Add an inline memory fill into the IR; may generate multiple instructions.
// May use uint stores of size up to `store_max_prim` for inline memset, or implicitly call `memset`.
// The fill value must be i8.
// Returns the last instruction created, or `NULL` if `len` is 0.
ir_insn_t *ir_gen_memset(
    ir_insnloc_t loc,
    ir_memref_t  dest,
    ir_operand_t fill,
    uint64_t     len,
    ir_prim_t    store_max_prim,
    ir_prim_t    usize_prim,
    bool         allow_implicit_call
) {
    if (ir_operand_prim(fill) != IR_PRIM_i8) {
        fprintf(stderr, "BUG: ir_gen_memset requires an i8 fill value\n");
        abort();
    }
    if (!len) {
        return NULL;
    }
    if (len > UINT32_MAX / 4 && !allow_implicit_call) {
        fprintf(
            stderr,
            "BUG: ir_gen_memset size is exceedingly large (%" PRIu64 " bytes); "
            "allowing implicit call to memset despite frontend request not to\n",
            len
        );
        allow_implicit_call = true;
    }
    if (allow_implicit_call && len > ir_prim_bits(store_max_prim)) {
        ir_operand_t dest_ptr = ir_gen_address(&loc, dest, usize_prim);
        return ir_add_call(
            loc,
            IR_MEMREF(IR_N_PRIM, IR_BADDR_SYM("memset")),
            false,
            (ir_retval_t){},
            3,
            (ir_operand_t[]){
                dest_ptr,
                fill,
                IR_OPERAND_CONST(((ir_const_t){.prim_type = usize_prim, .constl = len})),
            }
        );
    }

    ir_prim_t prim = store_max_prim;
    while (ir_prim_size(prim) > len) {
        prim--;
    }

    // Splat once at the widest store width. Multiplication by 0x0101... repeats the unsigned byte.
    ir_func_t   *func  = ir_insnloc_code(loc)->func;
    ir_operand_t splat = fill;
    uint8_t      bytes[16];
    if (prim != IR_PRIM_i8) {
        bool constant = fill.type == IR_OPERAND_TYPE_CONST;
        memset(bytes, constant ? (uint8_t)fill.iconst.constl : 1, ir_prim_size(prim));
        splat = IR_OPERAND_CONST(ir_const_from_blob(prim, bytes, false));
        if (!constant) {
            ir_var_t *wide = ir_var_create(func, prim, NULL);
            ir_var_t *tmp  = ir_var_create(func, prim, NULL);
            loc            = IR_AFTER_INSN(ir_add_expr1(loc, IR_RETVAL_VAR(wide), IR_OP1_zeroext, fill));
            loc   = IR_AFTER_INSN(ir_add_expr2(loc, IR_RETVAL_VAR(tmp), IR_OP2_mul, IR_OPERAND_VAR(wide), splat));
            splat = IR_OPERAND_VAR(tmp);
        }
    }

    ir_insn_t *last = NULL;
    while (len) {
        while (ir_prim_size(prim) > len) {
            prim--;
        }
        if (prim == IR_PRIM_i8) {
            splat = fill;
        } else if (prim != ir_operand_prim(splat)) {
            if (fill.type == IR_OPERAND_TYPE_CONST) {
                splat = IR_OPERAND_CONST(ir_const_from_blob(prim, bytes, false));
            } else {
                ir_var_t *tmp = ir_var_create(func, prim, NULL);
                loc           = IR_AFTER_INSN(ir_add_expr1(loc, IR_RETVAL_VAR(tmp), IR_OP1_zeroext, splat));
                splat         = IR_OPERAND_VAR(tmp);
            }
        }
        dest.data_type  = prim;
        last            = ir_add_store(loc, splat, dest);
        loc             = IR_AFTER_INSN(last);
        dest.offset    += ir_prim_size(prim);
        len            -= ir_prim_size(prim);
    }
    return last;
}

// Implementation of `ir_gen_memcpy_const` and `ir_gen_memcpy`.
static ir_insn_t *ir_gen_memcpy_impl(
    ir_insnloc_t loc,
    ir_memref_t  dest,
    void const  *src,
    uint64_t     len,
    ir_prim_t    copy_max_prim,
    ir_prim_t    usize_prim,
    bool         allow_implicit_call,
    bool         big_endian,
    bool         is_const
) {
    if (len == 0) {
        return NULL;
    } else if (len > UINT32_MAX / 4 && !allow_implicit_call) {
        fprintf(
            stderr,
            "BUG: ir_gen_memcpy size is exceedingly large (%" PRIu64 " bytes); "
            "allowing implicit call to memcpy despite frontend request not to\n",
            len
        );
        allow_implicit_call = true;
    }
    ir_func_t *func = ir_insnloc_code(loc)->func;

    // How many pairs of load -> store would be generated for inline memcpy.
    size_t copies_reqd = (size_t)(((ptrdiff_t)len - 1) / (ptrdiff_t)ir_prim_size(copy_max_prim) + 1);

    // Simple heuristic to determine whether inline memcpy is better.
    if (copies_reqd > 8 && allow_implicit_call) {
        // Decided implicit call to memcpy is better.
        if (is_const) {
            // Implicit memcpy for constant data.
            // This would require emitting a blob into the rodata section, which isn't supported yet.
            fprintf(stderr, "TODO: ir_add_memcpy_const implicit generation of rodata blob\n");

        } else {
            // Implicit memcpy for non-constant data.
            ir_operand_t dest_ptr = ir_gen_address(&loc, dest, usize_prim);
            ir_operand_t src_ptr  = ir_gen_address(&loc, *(ir_memref_t const *)src, usize_prim);
            return ir_add_call(
                loc,
                IR_MEMREF(IR_N_PRIM, IR_BADDR_SYM("memcpy")),
                false,
                (ir_retval_t){},
                3,
                (ir_operand_t[]){
                    dest_ptr,
                    src_ptr,
                    IR_OPERAND_CONST(((ir_const_t){.prim_type = usize_prim, .constl = len})),
                }
            );
        }
    }

    // Decided inline memcpy is better.
    ir_insn_t *last = NULL;
    for (uint64_t i = 0; i < len;) {
        // Determine the largest possible copy primitive here.
        ir_prim_t copy_prim;
        uint64_t  max_bytes = len - i;
        if (max_bytes > ir_prim_size(copy_max_prim)) {
            max_bytes = ir_prim_size(copy_max_prim);
        }
        int ilog2 = lilycc_ctz64(max_bytes);
        if (ilog2 > lilycc_ctz64(ir_prim_size(copy_max_prim))) {
            ilog2 = lilycc_ctz64(ir_prim_size(copy_max_prim));
        }
        copy_prim = IR_PRIM_i8 + ilog2;

        ir_operand_t data;
        if (is_const) {
            // Load part of the constant.
            ir_const_t tmp = ir_const_from_blob(copy_prim, (uint8_t const *)src + i, big_endian);
            data           = IR_OPERAND_CONST(tmp);

        } else {
            // Load part of the memory.
            ir_var_t   *tmp       = ir_var_create(func, copy_prim, NULL);
            ir_memref_t src_part  = *(ir_memref_t const *)src;
            src_part.data_type    = copy_prim;
            src_part.offset      += (int64_t)i;
            loc                   = IR_AFTER_INSN(ir_add_load(loc, IR_RETVAL_VAR(tmp), src_part));
            data                  = IR_OPERAND_VAR(tmp);
        }

        // Store said part to the destination.
        ir_memref_t dest_part  = dest;
        dest_part.data_type    = copy_prim;
        dest_part.offset      += (int64_t)i;
        last                   = ir_add_store(loc, data, dest_part);
        loc                    = IR_AFTER_INSN(last);

        // Advance by the primitive size, not just one byte.
        i += ir_prim_size(copy_prim);
    }

    return last;
}

// Add an optimized large memory write into the IR; may generate multiple instructions.
// May use uint copies of size up to `copy_max_prim` for inline memcpy.
// Assumes that `usize_prim` is the unsigned size type.
// Returns the last instruction created.
ir_insn_t *ir_gen_memcpy_const(
    ir_insnloc_t loc,
    ir_memref_t  dest,
    void const  *src,
    size_t       len,
    ir_prim_t    copy_max_prim,
    ir_prim_t    usize_prim,
    bool         allow_implicit_call,
    bool         big_endian
) {
    return ir_gen_memcpy_impl(loc, dest, src, len, copy_max_prim, usize_prim, allow_implicit_call, big_endian, true);
}

// Add an optimized memory copy into the IR; may generate multiple instructions.
// May use uint copies of size up to `copy_max_prim` for inline memcpy.
// Assumes that `usize_prim` is the unsigned size type.
// Returns the last instruction created.
ir_insn_t *ir_gen_memcpy(
    ir_insnloc_t loc,
    ir_memref_t  dest,
    ir_memref_t  src,
    size_t       len,
    ir_prim_t    copy_max_prim,
    ir_prim_t    usize_prim,
    bool         allow_implicit_call,
    bool         big_endian
) {
    return ir_gen_memcpy_impl(loc, dest, &src, len, copy_max_prim, usize_prim, allow_implicit_call, big_endian, false);
}



// Add a function call.
ir_insn_t *ir_add_call(
    ir_insnloc_t loc, ir_memref_t to, bool has_dest, ir_retval_t dest, size_t operands_len, ir_operand_t const *operands
) {
    ir_operand_t *operands_copy = lilycc_calloc(1 + operands_len, sizeof(ir_operand_t));
    operands_copy[0]            = IR_OPERAND_MEM(to);
    memcpy(operands_copy + 1, operands, operands_len * sizeof(ir_operand_t));

    ir_insn_t *insn  = ir_create_insn(loc, IR_INSN_CALL, has_dest, dest, 1 + operands_len, operands_copy);
    insn->flags     |= IR_INSN_FLAG_SIDE_EFFECTS | IR_INSN_FLAG_IMPURE;
    return insn;
}

// Add an unconditional jump.
ir_insn_t *ir_add_jump(ir_insnloc_t loc, ir_code_t *to) {
    ir_insn_t *insn = ir_create_insn_va(
        loc,
        IR_INSN_JUMP,
        false,
        (ir_retval_t){},
        1,
        IR_OPERAND_MEM(IR_MEMREF(IR_N_PRIM, IR_BADDR_CODE(to)))
    );
    set_add(&ir_insnloc_code(loc)->succ, to);
    set_add(&to->pred, ir_insnloc_code(loc));
    return insn;
}

// Add a conditional branch.
ir_insn_t *ir_add_branch(ir_insnloc_t loc, ir_operand_t cond, ir_code_t *to) {
    if (ir_operand_prim(cond) != IR_PRIM_bool) {
        fprintf(stderr, "BUG: IR branch requires a boolean condition\n");
        abort();
    }
    ir_insn_t *insn = ir_create_insn_va(
        loc,
        IR_INSN_BRANCH,
        false,
        (ir_retval_t){},
        2,
        IR_OPERAND_MEM(IR_MEMREF(IR_N_PRIM, IR_BADDR_CODE(to))),
        cond
    );
    set_add(&ir_insnloc_code(loc)->succ, to);
    set_add(&to->pred, ir_insnloc_code(loc));
    return insn;
}

// Add a return without value.
ir_insn_t *ir_add_return0(ir_insnloc_t loc) {
    return ir_create_insn_va(loc, IR_INSN_RETURN, false, (ir_retval_t){}, 0);
}

// Add a return with value.
ir_insn_t *ir_add_return1(ir_insnloc_t loc, ir_operand_t value) {
    return ir_create_insn_va(loc, IR_INSN_RETURN, false, (ir_retval_t){}, 1, value);
}

// Add a return.
ir_insn_t *ir_add_return(ir_insnloc_t loc, size_t operands_len, ir_operand_t const *operands) {
    ir_operand_t *operands_copy = lilycc_calloc(operands_len, sizeof(ir_operand_t));
    memcpy(operands_copy, operands, operands_len * sizeof(ir_operand_t));
    return ir_create_insn(loc, IR_INSN_RETURN, false, (ir_retval_t){}, operands_len, operands_copy);
}

// Add a machine instruction.
ir_insn_t *ir_add_mach_insn(
    ir_insnloc_t        loc,
    bool                has_dest,
    ir_retval_t         dest,
    insn_proto_t const *proto,
    size_t              operands_len,
    ir_operand_t const *operands
) {
    ir_operand_t *operands_copy = lilycc_calloc(operands_len, sizeof(ir_operand_t));
    memcpy(operands_copy, operands, operands_len * sizeof(ir_operand_t));
    ir_insn_t *insn = ir_create_insn(loc, IR_INSN_MACHINE, has_dest, dest, operands_len, operands_copy);
    insn->prototype = proto;
    return insn;
}

#pragma endregion ir_add

// Get the next instruction after this one.
ir_insn_t *ir_next_after(ir_insn_t const *insn) {
    if (insn->type == IR_INSN_JUMP) {
        return ir_first_in_code(insn->operands[0].mem.base_code);
    }
    if (insn->node.next) {
        return container_of(insn->node.next, ir_insn_t, node);
    }
    if (insn->code->node.next) {
        return ir_first_in_code(container_of(insn->code->node.next, ir_code_t, node));
    }
    return NULL;
}

// Get the branch target instruction.
ir_insn_t *ir_branch_target(ir_insn_t const *insn) {
    if (insn->type != IR_INSN_BRANCH && insn->type != IR_INSN_JUMP) {
        return NULL;
    }
    return ir_first_in_code(insn->operands[0].mem.base_code);
}

// Get the first instruction at or after some code.
ir_insn_t *ir_first_in_code(ir_code_t const *code) {
    while (code->insns.len == 0) {
        if (!code->node.next) {
            return NULL;
        }
        code = container_of(code->node.next, ir_code_t, node);
    }
    return container_of(code->insns.head, ir_insn_t, node);
}
