
// SPDX-FileCopyrightText: 2025 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "ir_serialization.h"

#include "arith128.h"
#include "arrays.h"
#include "compiler.h"
#include "insn_proto.h"
#include "ir.h"
#include "ir_interpreter.h"
#include "ir_parser.h"
#include "ir_tokenizer.h"
#include "ir_types.h"
#include "lilycc_malloc.h"
#include "list.h"
#include "map.h"
#include "set.h"
#include "tokenizer.h"
#include "unreachable.h"

#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>



// Serialize an IR constant.
void ir_const_serialize(ir_const_t iconst, FILE *to) {
    iconst = ir_trim_const(iconst, true);
    if (iconst.prim_type == IR_PRIM_bool) {
        fputs(iconst.constl ? "true" : "false", to);

    } else if (iconst.prim_type == IR_PRIM_f32) {
        fprintf(stderr, "TODO: ir_const_serialize for f32\n");
        abort();
    } else if (iconst.prim_type == IR_PRIM_f64) {
        fprintf(stderr, "TODO: ir_const_serialize for f64\n");
        abort();
    } else {
        fputs(ir_prim_name[iconst.prim_type], to);
        fputc('\'', to);
        uint8_t size = ir_prim_size(iconst.prim_type);

        // Print decimal representation.
        i128_t u_val;
        if (cmp128s(iconst.const128, I128_ZERO) < 0) {
            // Negative number.
            u_val = neg128(iconst.const128);
            fputc('-', to);
        } else {
            // Positive number.
            u_val = iconst.const128;
        }
        bool nontrivial = cmp128u(u_val, ui128(9)) > 0;
        if (size == 16) {
            char buf[40];
            itoa128(u_val, 0, buf);
            fputs(buf, to);
        } else {
            fprintf(to, "%" PRIu64, lo64(u_val));
        }

        // Print hexadecimal representation.
        if (nontrivial) {
            fputs(" /* 0x", to);
            if (size == 16) {
                fprintf(to, "%.0" PRIX64 "%0*" PRIX64, iconst.consth, iconst.consth ? 16 : 1, iconst.constl);
            } else {
                uint64_t shamt = 64 - 8 * size;
                fprintf(to, "%" PRIX64, iconst.constl << shamt >> shamt);
            }
            fputs(" */", to);
        }
    }
}

// Serialize an IR operand.
void ir_operand_serialize(
    ir_operand_t const *operand, backend_profile_t const *profile_opt, bool show_memop_type, FILE *to
) {
    if (operand->sign == IR_SIGN_SIGNEXT) {
        fputs("signext ", to);
    } else if (operand->sign == IR_SIGN_ZEROEXT) {
        fputs("zeroext ", to);
    }

    if (operand->type == IR_OPERAND_TYPE_CONST) {
        ir_const_serialize(operand->iconst, to);
    } else if (operand->type == IR_OPERAND_TYPE_STRUCT) {
        fprintf(to, "struct %%%s", operand->struct_frame->name);
    } else if (operand->type == IR_OPERAND_TYPE_MEM) {
        if (operand->type == IR_OPERAND_TYPE_STRUCT) {
            fputs("struct ", to);
        }
        if (show_memop_type && operand->mem.data_type < IR_N_PRIM) {
            fprintf(to, "(%s ", ir_prim_name[operand->mem.data_type]);
        } else {
            fputc('(', to);
        }
        switch (operand->mem.base_type) {
            case IR_MEMBASE_ABS: break;
            case IR_MEMBASE_SYM: fprintf(to, "<%s>", operand->mem.base_sym); break;
            case IR_MEMBASE_FRAME: fprintf(to, "%%%s", operand->mem.base_frame->name); break;
            case IR_MEMBASE_CODE: fprintf(to, "%%%s", operand->mem.base_code->name); break;
            case IR_MEMBASE_VAR: fprintf(to, "%%%s", operand->mem.base_var->name); break;
            case IR_MEMBASE_REG: fprintf(to, "$%s", profile_opt->gpr_names[operand->mem.base_regno]); break;
        }

        // TODO: This implicitly assumes IR pointers to be 64-bit, but that information doesn't exist yet.
        if (operand->mem.base_type == IR_MEMBASE_ABS) {
            ir_const_serialize(IR_CONST_U64(operand->mem.offset), to);
        } else if (operand->mem.offset) {
            fputs(" + ", to);
            ir_const_serialize(IR_CONST_S64(operand->mem.offset), to);
        }

        fputc(')', to);
    } else if (operand->type == IR_OPERAND_TYPE_UNDEF) {
        fputs(ir_prim_name[operand->undef_type], to);
        fputs("'?", to);
    } else if (operand->type == IR_OPERAND_TYPE_REG) {
        fputc('$', to);
        fputs(profile_opt->gpr_names[operand->regno], to);
    } else if (operand->type == IR_OPERAND_TYPE_VAR) {
        fputc('%', to);
        fputs(operand->var->name, to);
    } else {
        UNREACHABLE();
    }
}

// Serialize an IR instruction.
void ir_insn_serialize(ir_insn_t const *insn, backend_profile_t const *profile_opt, FILE *to) {
    for (size_t i = 0; i < insn->returns_len; i++) {
        if (i) {
            fputs(", ", to);
        }
        switch (insn->returns[i].type) {
            case IR_RETVAL_TYPE_VAR: fprintf(to, "%%%s", insn->returns[i].dest_var->name); break;
            case IR_RETVAL_TYPE_REG: fprintf(to, "$%s", profile_opt->gpr_names[insn->returns[i].dest_regno]); break;
            case IR_RETVAL_TYPE_STRUCT: fprintf(to, "struct %%%s", insn->returns[i].dest_struct->name); break;
        }
    }

    if (insn->returns_len) {
        fputs(" = ", to);
    }

    switch (insn->type) {
        case IR_INSN_EXPR2: fputs(ir_op2_names[insn->op2], to); break;
        case IR_INSN_EXPR1: fputs(ir_op1_names[insn->op1], to); break;
        case IR_INSN_JUMP: fputs("jump", to); break;
        case IR_INSN_BRANCH: fputs("branch", to); break;
        case IR_INSN_LEA: fputs("lea", to); break;
        case IR_INSN_LOAD: fputs("load", to); break;
        case IR_INSN_STORE: fputs("store", to); break;
        case IR_INSN_COMBINATOR: fputs("comb", to); break;
        case IR_INSN_CALL: fputs("call", to); break;
        case IR_INSN_RETURN: fputs("return", to); break;
        case IR_INSN_MEMCPY: fputs("memcpy", to); break;
        case IR_INSN_MEMSET: fputs("memset", to); break;
        case IR_INSN_MACHINE: fprintf(to, "mach %s", insn->prototype->name); break;
        case IR_INSN_CLOBBER: fputs("clobber", to); break;
        case IR_INSN_ALLOCA: fputs("alloca", to); break;
        case IR_INSN_CALLFRAME_ENTER: fputs("callframe_enter", to); break;
        case IR_INSN_CALLFRAME_EXIT: fputs("callframe_exit", to); break;
        case IR_INSN_MARK_USED: fputs("mark_used", to); break;
        case IR_INSN_EPILOGUE: fputs("epilogue", to); break;
    }

    if (insn->type == IR_INSN_COMBINATOR) {
        if (insn->combinators_len) {
            fputc(' ', to);
        }

        for (size_t i = 0; i < insn->combinators_len; i++) {
            if (i) {
                fputs(", ", to);
            }
            fprintf(to, "%%%s ", insn->combinators[i].pred->name);
            ir_operand_serialize(&insn->combinators[i].bind, profile_opt, true, to);
        }
    } else {
        if (insn->operands_len) {
            fputc(' ', to);
        }

        bool hide_memop_type = insn->type == IR_INSN_BRANCH || insn->type == IR_INSN_JUMP || insn->type == IR_INSN_CALL
                               || insn->type == IR_INSN_LEA;
        for (size_t i = 0; i < insn->operands_len; i++) {
            if (i) {
                fputs(", ", to);
            }
            ir_operand_serialize(&insn->operands[i], profile_opt, !hide_memop_type || i != 0, to);
        }
    }
}

// Serialize an IR code block.
void ir_code_serialize(ir_code_t const *code, backend_profile_t const *profile_opt, FILE *to) {
    fprintf(to, "code %%%s\n", code->name);
    dlist_foreach_node(ir_insn_t, insn, &code->insns) {
        fputs("    ", to);
        ir_insn_serialize(insn, profile_opt, to);
        fputc('\n', to);
    }
}

// Serialize an IR function.
void ir_func_serialize(ir_func_t const *func, backend_profile_t const *profile_opt, FILE *to) {
    if (!func->entry) {
        fprintf(stderr, "BUG: IR function <%s> has no entrypoint\n", func->name);
        abort();
    }

    if (func->enforce_ssa) {
        fputs("ssa_", to);
    }
    fprintf(to, "function <%s>\n    entry %%%s\n", func->name, func->entry->name);

    switch (func->rettype.type) {
        case IR_FUNCRET_NONE: break;
        case IR_FUNCRET_PRIM:
            fputs("    rettype ", to);
            switch (func->rettype.sign) {
                case IR_SIGN_AGNOSTIC: break;
                case IR_SIGN_ZEROEXT: fputs("zeroext ", to); break;
                case IR_SIGN_SIGNEXT: fputs("signext ", to); break;
            }
            fprintf(to, "%s\n", ir_prim_name[func->rettype.prim_type]);
            break;
        case IR_FUNCRET_STRUCT:
            fprintf(
                to,
                "    rettype struct i64'%" PRIu64 " i64'%" PRIu64 "\n",
                func->rettype.struct_type.size,
                func->rettype.struct_type.align
            );
            break;
    }

    ir_var_t *var = (ir_var_t *)func->vars_list.head;
    while (var) {
        fprintf(to, "    var %%%s %s\n", var->name, ir_prim_name[var->prim_type]);
        var = (ir_var_t *)var->node.next;
    }

    for (size_t i = 0; i < func->args_len; i++) {
        switch (func->args[i].arg_type) {
            case IR_FUNCARG_TYPE_VAR: fprintf(to, "    arg %%%s\n", func->args[i].var->name); break;
            case IR_FUNCARG_TYPE_STRUCT: fprintf(to, "    arg struct %%%s\n", func->args[i].struct_frame->name); break;
            case IR_FUNCARG_TYPE_IGNORED: fprintf(to, "    arg %s\n", ir_prim_name[func->args[i].ignored_prim]); break;
        }
    }

    dlist_foreach_node(ir_frame_t, frame, &func->frames_list) {
        fprintf(to, "    frame %%%s i64'%" PRId64 " i64'%" PRId64 "\n", frame->name, frame->size, frame->align);
    }

    dlist_foreach_node(ir_code_t, code, &func->code_list) {
        ir_code_serialize(code, profile_opt, to);
    }
}



// Resolve a layout without truncating constants or reaching library assertions.
static bool ir_ast_resolve_layout(
    tokenizer_t             *from,
    ir_ast_constant_t const *size,
    ir_ast_constant_t const *align,
    uint64_t                *size_out,
    uint64_t                *align_out
) {
    if (size->value.consth) {
        cctx_diagnostic(from->cctx, size->pos, DIAG_ERR, "Size must be a nonnegative 64-bit value");
        return false;
    }
    if (align->value.consth) {
        cctx_diagnostic(from->cctx, align->pos, DIAG_ERR, "Alignment must be a nonnegative 64-bit value");
        return false;
    }
    uint64_t size_value  = size->value.constl;
    uint64_t align_value = align->value.constl;
    if (!align_value || (align_value & (align_value - 1))) {
        cctx_diagnostic(from->cctx, align->pos, DIAG_ERR, "Alignment must be a nonzero power of two");
        return false;
    }
    if (size_value & (align_value - 1)) {
        cctx_diagnostic(from->cctx, size->pos, DIAG_ERR, "Size must be a multiple of alignment");
        return false;
    }
    *size_out  = size_value;
    *align_out = align_value;
    return true;
}

static bool ir_ast_resolve_rettype(tokenizer_t *from, ir_ast_rettype_t const *ast, ir_funcret_t *value) {
    switch (ast->tag) {
        case IR_AST_TAG_RETTYPE_PRIM: {
            ir_ast_rettype_prim_t const *prim = ast->rettype_prim;
            if (prim->sign != IR_SIGN_AGNOSTIC && !ir_prim_is_integer_or_bool(prim->type)) {
                cctx_diagnostic(
                    from->cctx,
                    prim->sign_pos,
                    DIAG_ERR,
                    "Return extension requires an integer or bool type"
                );
                return false;
            }
            *value = (ir_funcret_t){.type = IR_FUNCRET_PRIM, .prim_type = prim->type, .sign = prim->sign};
            return true;
        }
        case IR_AST_TAG_RETTYPE_STRUCT: {
            uint64_t                    size, align;
            ir_ast_struct_type_t const *layout = ast->rettype_struct;
            if (!ir_ast_resolve_layout(from, layout->size, layout->align, &size, &align)) {
                return false;
            }
            *value = (ir_funcret_t){.type = IR_FUNCRET_STRUCT, .struct_type = {.size = size, .align = align}};
            return true;
        }
        case IR_AST_TAG_RETTYPE_GARBAGE: return false;
    }
    UNREACHABLE();
}

// Resolve a typed AST name without retaining pointers into the AST.
static void *ir_ast_lookup(tokenizer_t *from, map_t const *map, ir_ast_ident_t const *name, char const *kind) {
    void *value = map_get(map, name->name);
    if (!value) {
        cctx_diagnostic(from->cctx, name->pos, DIAG_ERR, "%s %%%s not found", kind, name->name);
    }
    return value;
}

static bool
    ir_ast_resolve_argoperand(tokenizer_t *from, ir_func_t *func, ir_ast_argoperand_t const *ast, ir_funcarg_t *value) {
    switch (ast->tag) {
        case IR_AST_TAG_ARGOPERAND_IDENT: {
            ir_var_t *var = ir_ast_lookup(from, &func->var_by_name, ast->argoperand_ident, "Variable");
            if (!var) {
                return false;
            }
            if (var->arg_index >= 0) {
                cctx_diagnostic(from->cctx, ast->pos, DIAG_ERR, "Duplicate argument");
                return false;
            }
            var->arg_index = (ptrdiff_t)func->args_len;
            *value         = (ir_funcarg_t){.arg_type = IR_FUNCARG_TYPE_VAR, .var = var};
            return true;
        }
        case IR_AST_TAG_ARGOPERAND_STRUCT: {
            ir_frame_t *frame = ir_ast_lookup(from, &func->frame_by_name, ast->argoperand_struct->frame, "Stack frame");
            if (!frame) {
                return false;
            }
            if (frame->arg_index >= 0) {
                cctx_diagnostic(from->cctx, ast->pos, DIAG_ERR, "Duplicate argument");
                return false;
            }
            frame->arg_index = (ptrdiff_t)func->args_len;
            *value           = (ir_funcarg_t){.arg_type = IR_FUNCARG_TYPE_STRUCT, .struct_frame = frame};
            return true;
        }
        case IR_AST_TAG_ARGOPERAND_IGNORED:
            *value = (ir_funcarg_t){.arg_type = IR_FUNCARG_TYPE_IGNORED, .ignored_prim = ast->argoperand_ignored};
            return true;
        case IR_AST_TAG_ARGOPERAND_GARBAGE: return false;
    }
    UNREACHABLE();
}

static bool ir_ast_resolve_retval(tokenizer_t *from, ir_func_t *func, ir_ast_retval_t const *ast, ir_retval_t *value) {
    switch (ast->tag) {
        case IR_AST_TAG_RETVAL_IDENT:
            *value = IR_RETVAL_VAR(ir_ast_lookup(from, &func->var_by_name, ast->retval_ident, "Variable"));
            return value->dest_var != NULL;
        case IR_AST_TAG_RETVAL_STRUCT:
            *value
                = IR_RETVAL_STRUCT(ir_ast_lookup(from, &func->frame_by_name, ast->retval_struct->frame, "Stack frame"));
            return value->dest_struct != NULL;
        case IR_AST_TAG_RETVAL_REG:
            if (ast->retval_regno > (regno_t)-1) {
                cctx_diagnostic(from->cctx, ast->pos, DIAG_ERR, "Register index is too large for IR");
                return false;
            }
            *value = IR_RETVAL_REG(ast->retval_regno);
            return true;
        case IR_AST_TAG_RETVAL_GARBAGE: return false;
    }
    UNREACHABLE();
}

static bool ir_ast_resolve_operand_value(
    tokenizer_t *from, ir_func_t *func, ir_ast_operand_value_t const *ast, ir_operand_t *value
) {
    switch (ast->tag) {
        case IR_AST_TAG_OPERAND_IDENT:
            *value = IR_OPERAND_VAR(ir_ast_lookup(from, &func->var_by_name, ast->operand_value_ident, "Variable"));
            return value->var != NULL;
        case IR_AST_TAG_OPERAND_CONSTANT: *value = IR_OPERAND_CONST(ast->operand_value_constant->value); return true;
        case IR_AST_TAG_OPERAND_UNDEF: *value = IR_OPERAND_UNDEF(ast->operand_value_undef); return true;
        case IR_AST_TAG_OPERAND_REG: *value = IR_OPERAND_REG(ast->operand_value_regno); return true;
        case IR_AST_TAG_OPERAND_STRUCT:
            *value = IR_OPERAND_STRUCT(
                ir_ast_lookup(from, &func->frame_by_name, ast->operand_value_struct->frame, "Stack frame")
            );
            return value->struct_frame != NULL;
        case IR_AST_TAG_OPERAND_MEM: {
            ir_ast_memoperand_t const *mem = ast->operand_value_mem;
            *value                         = IR_OPERAND_MEM(((ir_memref_t){.data_type = mem->type}));
            if (mem->offset) {
                ir_const_t offset = mem->offset->value;
                if (offset.consth != 0 && !(offset.consth == UINT64_MAX && (offset.constl >> 63))) {
                    cctx_diagnostic(from->cctx, mem->offset->pos, DIAG_ERR, "Memory offset does not fit in 64 bits");
                    return false;
                }
            }
            uint64_t offset              = mem->offset ? mem->offset->value.constl : 0;
            value->mem.offset            = mem->subtract ? (int64_t)(0 - offset) : (int64_t)offset;
            ir_ast_membase_t const *base = mem->base;
            if (!base) {
                value->mem.base_type = IR_MEMBASE_ABS;
            } else if (base->tag == IR_AST_TAG_MEMBASE_REG) {
                if (base->membase_regno > (regno_t)-1) {
                    cctx_diagnostic(from->cctx, base->pos, DIAG_ERR, "Register index is too large for IR");
                    return false;
                }
                value->mem.base_type  = IR_MEMBASE_REG;
                value->mem.base_regno = base->membase_regno;
            } else if (base->tag == IR_AST_TAG_MEMBASE_IDENT) {
                ir_ast_ident_t const *name = base->membase_ident;
                if (name->kind == IR_IDENT_GLOBAL) {
                    // Instruction constructors copy symbol names.
                    value->mem.base_type = IR_MEMBASE_SYM;
                    value->mem.base_sym  = name->name;
                } else {
                    ir_code_t  *code  = map_get(&func->code_by_name, name->name);
                    ir_frame_t *frame = map_get(&func->frame_by_name, name->name);
                    ir_var_t   *var   = map_get(&func->var_by_name, name->name);
                    if (code) {
                        value->mem.base_type = IR_MEMBASE_CODE;
                        value->mem.base_code = code;
                    } else if (frame) {
                        value->mem.base_type  = IR_MEMBASE_FRAME;
                        value->mem.base_frame = frame;
                    } else if (var) {
                        value->mem.base_type = IR_MEMBASE_VAR;
                        value->mem.base_var  = var;
                    } else {
                        cctx_diagnostic(
                            from->cctx,
                            name->pos,
                            DIAG_ERR,
                            "Variable, code or stack frame %%%s not found",
                            name->name
                        );
                        return false;
                    }
                }
            } else {
                return false;
            }
            return true;
        }
        case IR_AST_TAG_OPERAND_GARBAGE: return false;
    }
    UNREACHABLE();
}

static bool
    ir_ast_resolve_operand(tokenizer_t *from, ir_func_t *func, ir_ast_operand_t const *ast, ir_operand_t *value) {
    if (!ir_ast_resolve_operand_value(from, func, ast->value, value)) {
        return false;
    }
    value->sign = ast->sign;
    return true;
}

// Deserialize a single IR function from the file.
// Call multiple times on a single file if you want all the functions.
ir_func_t *ir_func_deserialize(tokenizer_t *from, backend_profile_t const *profile_opt) {
    ir_ast_function_t *ast = ir_parse_func(from, profile_opt);
    if (!ast) {
        return NULL;
    }
    size_t     errors = from->cctx->n_err;
    ir_func_t *func   = ir_func_create_empty(ast->name->name);
    func->enforce_ssa = ast->is_ssa;
    bool  has_entry   = false;
    bool  has_errors  = false;
    bool  has_rettype = false;
    set_t taken_names = STR_SET_EMPTY;
#define claim_name(ident)                                                                                              \
    if (!set_add(&taken_names, (ident)->name)) {                                                                       \
        has_errors = true;                                                                                             \
        cctx_diagnostic(from->cctx, (ident)->pos, DIAG_ERR, "Redefinition of %%%s", (ident)->name);                    \
    } else

    // Pass 1: Definitions, including names referenced before their declaration.
    for (size_t i = 0; i < ast->stmts->items.len; i++) {
        ir_ast_stmt_t const *stmt = ast->stmts->items.arr[i];
        switch (stmt->tag) {
            case IR_AST_TAG_STMT_VAR: {
                ir_ast_var_t const *var = stmt->stmt_var;
                claim_name(var->name) {
                    ir_var_create(func, var->type, var->name->name);
                }
                break;
            }
            case IR_AST_TAG_STMT_CODE: {
                ir_ast_ident_t const *name = stmt->stmt_code->name;
                claim_name(name) {
                    ir_code_create(func, name->name);
                }
                break;
            }
            case IR_AST_TAG_STMT_FRAME: {
                ir_ast_frame_t const *frame = stmt->stmt_frame;
                uint64_t              size, align;
                if (!ir_ast_resolve_layout(from, frame->size, frame->align, &size, &align)) {
                    break;
                }
                claim_name(frame->name) {
                    ir_frame_create(func, size, align, frame->name->name);
                }
                break;
            }
            case IR_AST_TAG_STMT_RETTYPE:
                if (has_rettype) {
                    cctx_diagnostic(from->cctx, stmt->pos, DIAG_ERR, "Function may only have one return type");
                } else {
                    has_rettype  = true;
                    has_errors  |= !ir_ast_resolve_rettype(from, stmt->stmt_rettype, &func->rettype);
                }
                break;
            default: break;
        }
    }
#undef claim_name

    // Pass 2: References and instructions.
    ir_code_t *cur_code = NULL;
#define get_by_name(type, name) ir_ast_lookup(from, &func->type##_by_name, (name), #type)
    for (size_t i = 0; i < ast->stmts->items.len; i++) {
        ir_ast_stmt_t const *stmt = ast->stmts->items.arr[i];
        switch (stmt->tag) {
            case IR_AST_TAG_STMT_VAR:
            case IR_AST_TAG_STMT_RETTYPE:
            case IR_AST_TAG_STMT_FRAME: break;
            case IR_AST_TAG_STMT_GARBAGE: has_errors = true; break;
            case IR_AST_TAG_STMT_CODE: cur_code = map_get(&func->code_by_name, stmt->stmt_code->name->name); break;
            case IR_AST_TAG_STMT_ARG: {
                ir_funcarg_t arg;
                if (ir_ast_resolve_argoperand(from, func, stmt->stmt_arg->value, &arg)) {
                    array_len_insert_strong(&func->args, sizeof(ir_funcarg_t), &func->args_len, &arg, func->args_len);
                } else {
                    has_errors = true;
                }
                break;
            }
            case IR_AST_TAG_STMT_ENTRY:
                if (has_entry) {
                    cctx_diagnostic(from->cctx, stmt->pos, DIAG_ERR, "Function may only have one entrypoint");
                } else {
                    func->entry = get_by_name(code, stmt->stmt_entry->name);
                    has_entry   = true;
                }
                break;
            case IR_AST_TAG_STMT_INSN: {
                ir_ast_insn_t const *insn    = stmt->stmt_insn;
                bool                 insn_ok = true;
                if (!cur_code) {
                    cctx_diagnostic(from->cctx, insn->pos, DIAG_ERR, "Instruction must be in a code block");
                    break;
                }
                if (insn->mnemonic == IR_KEYW_comb) {
                    ir_ast_retval_list_t const *rets = insn->returns;
                    ir_ast_bind_list_t const   *args = insn->bindings;
                    ir_var_t *dest = rets->items.len == 1 && rets->items.arr[0]->tag == IR_AST_TAG_RETVAL_IDENT
                                         ? get_by_name(var, rets->items.arr[0]->retval_ident)
                                         : NULL;
                    if (!dest || !args->items.len
                        || (func->enforce_ssa && (dest->assigned_at.len || dest->arg_index >= 0))) {
                        cctx_diagnostic(from->cctx, insn->pos, DIAG_ERR, "Invalid combinator destination");
                        break;
                    }
                    ir_combinator_t *bindings = lilycc_calloc(args->items.len, sizeof(ir_combinator_t));
                    for (size_t j = 0; j < args->items.len; j++) {
                        ir_ast_bind_t const *binding = args->items.arr[j];
                        ir_code_t           *pred    = get_by_name(code, binding->pred);
                        ir_operand_t         operand;
                        if (!ir_ast_resolve_operand(from, func, binding->value, &operand)) {
                            insn_ok = false;
                            continue;
                        }
                        if (!pred || ir_operand_prim(operand) != dest->prim_type) {
                            cctx_diagnostic(from->cctx, binding->pos, DIAG_ERR, "Invalid combinator binding");
                            insn_ok = false;
                        } else {
                            bindings[j] = (ir_combinator_t){.pred = pred, .bind = operand};
                        }
                    }
                    if (insn_ok) {
                        ir_add_combinator(IR_APPEND(cur_code), dest, args->items.len, bindings);
                    } else {
                        lilycc_free(bindings);
                        has_errors = true;
                    }
                    break;
                }

                size_t       returns_len = insn->returns->items.len;
                ir_retval_t *returns     = lilycc_calloc(returns_len, sizeof(ir_retval_t));
                for (size_t j = 0; j < returns_len; j++) {
                    insn_ok &= ir_ast_resolve_retval(from, func, insn->returns->items.arr[j], &returns[j]);
                }
                size_t        operands_len = insn->operands->items.len;
                ir_operand_t *operands     = lilycc_calloc(operands_len, sizeof(ir_operand_t));
                for (size_t j = 0; j < operands_len; j++) {
                    insn_ok &= ir_ast_resolve_operand(from, func, insn->operands->items.arr[j], &operands[j]);
                }
                if (!insn_ok) {
                    lilycc_free(operands);
                    lilycc_free(returns);
                    has_errors = true;
                    break;
                }

                // Struct values are valid for calls and returns, but are not
                // scalar expressions. Reject them before querying primitive types.
                bool expression = false;
                switch (insn->mnemonic) {
#define IR_OP1_DEF(x) case IR_KEYW_##x:
#include "defs/ir_op1.inc"
#define IR_OP2_DEF(x) case IR_KEYW_##x:
#include "defs/ir_op2.inc"
                    expression = true;
                    break;
                    default: break;
                }
                for (size_t j = 0; j < operands_len; j++) {
                    if (operands[j].type == IR_OPERAND_TYPE_STRUCT
                        && (expression || (insn->mnemonic == IR_KEYW_branch && j == 1))) {
                        cctx_diagnostic(
                            from->cctx,
                            insn->operands->items.arr[j]->pos,
                            DIAG_ERR,
                            "Expected a scalar operand"
                        );
                        insn_ok = false;
                    }
                }
                if (expression) {
                    for (size_t j = 0; j < returns_len; j++) {
                        if (returns[j].type == IR_RETVAL_TYPE_STRUCT) {
                            cctx_diagnostic(
                                from->cctx,
                                insn->returns->items.arr[j]->pos,
                                DIAG_ERR,
                                "Expected a scalar destination"
                            );
                            insn_ok = false;
                        }
                    }
                }

                // Assert SSA preconditions.
                if (func->enforce_ssa) {
                    for (size_t i = 0; i < insn->returns->items.len; i++) {
                        if (returns[i].type == IR_RETVAL_TYPE_VAR
                            && (returns[i].dest_var->assigned_at.len || returns[i].dest_var->arg_index >= 0)) {
                            cctx_diagnostic(
                                from->cctx,
                                insn->returns->items.arr[i]->pos,
                                DIAG_ERR,
                                "SSA function variable assigned more than once"
                            );
                            insn_ok = false;
                        }
                    }
                }

                // Assert operand count.
                switch (insn->mnemonic) {
                    default: break;
#define IR_OP1_DEF(x) case IR_KEYW_##x:
#include "defs/ir_op1.inc"
                    case IR_KEYW_load:
                    case IR_KEYW_lea:
                    case IR_KEYW_jump:
                    case IR_KEYW_alloca:
                    case IR_KEYW_callframe_enter:
                    case IR_KEYW_callframe_exit:
                        if (operands_len != 1) {
                            cctx_diagnostic(from->cctx, insn->mnemonic_pos, DIAG_ERR, "Instruction takes 1 operand");
                            insn_ok = false;
                        }
                        break;
#define IR_OP2_DEF(x) case IR_KEYW_##x:
#include "defs/ir_op2.inc"
                    case IR_KEYW_branch:
                    case IR_KEYW_store:
                        if (operands_len != 2) {
                            cctx_diagnostic(from->cctx, insn->mnemonic_pos, DIAG_ERR, "Instruction takes 2 operands");
                            insn_ok = false;
                        }
                        break;
                    case IR_KEYW_memcpy:
                    case IR_KEYW_memset:
                        if (operands_len != 3) {
                            cctx_diagnostic(from->cctx, insn->mnemonic_pos, DIAG_ERR, "Instruction takes 3 operands");
                            insn_ok = false;
                        }
                        break;
                    case IR_KEYW_call:
                        if (!operands_len) {
                            cctx_diagnostic(from->cctx, insn->mnemonic_pos, DIAG_ERR, "Call requires a target");
                            insn_ok = false;
                        }
                        break;
                    case IR_KEYW_clobber:
                    case IR_KEYW_epilogue:
                        if (operands_len) {
                            cctx_diagnostic(from->cctx, insn->mnemonic_pos, DIAG_ERR, "Instruction takes no operands");
                            insn_ok = false;
                        }
                        break;
                }

                // Assert return count.
                switch (insn->mnemonic) {
                    default: break;
#define IR_OP1_DEF(x) case IR_KEYW_##x:
#include "defs/ir_op1.inc"
#define IR_OP2_DEF(x) case IR_KEYW_##x:
#include "defs/ir_op2.inc"
                    case IR_KEYW_load:
                    case IR_KEYW_lea:
                    case IR_KEYW_comb:
                    case IR_KEYW_alloca:
                        if (returns_len != 1) {
                            cctx_diagnostic(from->cctx, insn->mnemonic_pos, DIAG_ERR, "Instruction returns 1 value");
                            insn_ok = false;
                        }
                        break;
                    case IR_KEYW_call:
                        if (returns_len > 1) {
                            cctx_diagnostic(from->cctx, insn->mnemonic_pos, DIAG_ERR, "Call returns at most 1 value");
                            insn_ok = false;
                        }
                        break;
                    case IR_KEYW_jump:
                    case IR_KEYW_return:
                    case IR_KEYW_store:
                    case IR_KEYW_branch:
                    case IR_KEYW_memcpy:
                    case IR_KEYW_memset:
                    case IR_KEYW_callframe_enter:
                    case IR_KEYW_callframe_exit:
                    case IR_KEYW_mark_used:
                    case IR_KEYW_epilogue:
                        if (returns_len != 0) {
                            cctx_diagnostic(from->cctx, insn->mnemonic_pos, DIAG_ERR, "Instruction returns nothing");
                            insn_ok = false;
                        }
                        break;
                }

                // Assert instruction preconditions.
                if (!insn_ok) {
                    lilycc_free(operands);
                    lilycc_free(returns);
                    has_errors = true;
                    break;
                }
                switch (insn->mnemonic) {
                    default: break;

                    case IR_KEYW_branch:
                        // Second operand must be `bool`.
                        if (operands[1].type != IR_OPERAND_TYPE_REG && ir_operand_prim(operands[1]) != IR_PRIM_bool) {
                            cctx_diagnostic(
                                from->cctx,
                                insn->operands->items.arr[1]->pos,
                                DIAG_ERR,
                                "Branch condition must be `bool`"
                            );
                            insn_ok = false;
                        }
                        if (operands[1].type == IR_OPERAND_TYPE_MEM) {
                            cctx_diagnostic(
                                from->cctx,
                                insn->operands->items.arr[1]->pos,
                                DIAG_ERR,
                                "Operand must not be a memory operand"
                            );
                            insn_ok = false;
                        }
                        goto operand0_jumpdest;

                    case IR_KEYW_jump:
                    operand0_jumpdest:
                        // First operand must be a memory operand without offset.
                        if (operands[0].type == IR_OPERAND_TYPE_MEM) {
                            if (operands[0].mem.base_type != IR_MEMBASE_CODE) {
                                cctx_diagnostic(
                                    from->cctx,
                                    insn->operands->items.arr[0]->pos,
                                    DIAG_ERR,
                                    "Operand must relative to code"
                                );
                                insn_ok = false;
                            } else if (operands[0].mem.offset != 0) {
                                cctx_diagnostic(
                                    from->cctx,
                                    insn->operands->items.arr[0]->pos,
                                    DIAG_ERR,
                                    "Operand must have offset 0"
                                );
                                insn_ok = false;
                            }
                        }
                        // That it definitely is a memory operand is asserted below.
                        goto operand0_mem;

                    case IR_KEYW_memset:
                        // Second operand must be i8.
                        if (operands[1].type == IR_OPERAND_TYPE_MEM || operands[1].type == IR_OPERAND_TYPE_STRUCT
                            || (operands[1].type != IR_OPERAND_TYPE_REG
                                && ir_operand_prim(operands[1]) != IR_PRIM_i8)) {
                            cctx_diagnostic(
                                from->cctx,
                                insn->operands->items.arr[1]->pos,
                                DIAG_ERR,
                                "Fill operand must be i8"
                            );
                            insn_ok = false;
                        }
                        goto operand1_mem;

                    case IR_KEYW_memcpy:
                        // Second operand must be a memory operand.
                        if (operands[1].type != IR_OPERAND_TYPE_MEM) {
                            cctx_diagnostic(
                                from->cctx,
                                insn->operands->items.arr[1]->pos,
                                DIAG_ERR,
                                "Operand must be a memory operand"
                            );
                            insn_ok = false;
                        }

                    operand1_mem:
                        // Third operand must be of integer type.
                        if (operands[2].type == IR_OPERAND_TYPE_MEM || operands[2].type == IR_OPERAND_TYPE_STRUCT
                            || (operands[2].type != IR_OPERAND_TYPE_REG
                                && !ir_prim_is_integer(ir_operand_prim(operands[2])))) {
                            cctx_diagnostic(
                                from->cctx,
                                insn->operands->items.arr[2]->pos,
                                DIAG_ERR,
                                "Operand must be of integer type"
                            );
                            insn_ok = false;
                        }
                        goto operand0_mem;

                    case IR_KEYW_load:
                    case IR_KEYW_lea:
                    case IR_KEYW_store:
                    operand0_mem:
                        // First operand must be a memory operand.
                        if (operands[0].type != IR_OPERAND_TYPE_MEM) {
                            cctx_diagnostic(
                                from->cctx,
                                insn->operands->items.arr[0]->pos,
                                DIAG_ERR,
                                "Operand must be a memory operand"
                            );
                            insn_ok = false;
                        }
                        break;

                    case IR_KEYW_sgtu:
                    case IR_KEYW_sleu:
                    case IR_KEYW_sgeu:
                    case IR_KEYW_sltu:
                    case IR_KEYW_sgts:
                    case IR_KEYW_sles:
                    case IR_KEYW_sges:
                    case IR_KEYW_slts:
                    case IR_KEYW_seq:
                    case IR_KEYW_sne:
                    case IR_KEYW_seqz:
                    case IR_KEYW_snez:
                        // Return type must be bool.
                        if (returns[0].type == IR_RETVAL_TYPE_STRUCT
                            || (returns[0].type == IR_RETVAL_TYPE_VAR
                                && returns[0].dest_var->prim_type != IR_PRIM_bool)) {
                            cctx_diagnostic(
                                from->cctx,
                                insn->returns->pos,
                                DIAG_ERR,
                                "Instruction always return `bool`"
                            );
                            insn_ok = false;
                        }
                        goto operand_nomem;

                    case IR_KEYW_shl:
                    case IR_KEYW_shru:
                    case IR_KEYW_shrs:
                    case IR_KEYW_band:
                    case IR_KEYW_bor:
                    case IR_KEYW_bxor:
                    case IR_KEYW_bneg:
                        // Operand must be an integer or bool.
                        for (size_t i = 0; i < operands_len; i++) {
                            if (operands[i].type != IR_OPERAND_TYPE_REG
                                && ir_operand_prim(operands[i]) > IR_PRIM_bool) {
                                cctx_diagnostic(
                                    from->cctx,
                                    insn->operands->items.arr[i]->pos,
                                    DIAG_ERR,
                                    "Operand must be an integer type or `bool`"
                                );
                                insn_ok = false;
                            }
                        }
                        goto operand_match;

                    case IR_KEYW_add:
                    case IR_KEYW_sub:
                    case IR_KEYW_mul:
                    case IR_KEYW_divu:
                    case IR_KEYW_remu:
                    case IR_KEYW_divs:
                    case IR_KEYW_rems:
                    case IR_KEYW_neg:
                    operand_match:
                        // Operand must equal return type.
                        for (size_t i = 0; i < operands_len; i++) {
                            if (returns[0].type == IR_RETVAL_TYPE_STRUCT
                                || (returns[0].type == IR_RETVAL_TYPE_VAR && operands[i].type != IR_OPERAND_TYPE_REG
                                    && ir_operand_prim(operands[i]) != returns[0].dest_var->prim_type)) {
                                cctx_diagnostic(
                                    from->cctx,
                                    insn->operands->items.arr[i]->pos,
                                    DIAG_ERR,
                                    "Operand must match return type"
                                );
                                if (returns[0].type == IR_RETVAL_TYPE_VAR) {
                                    cctx_diagnostic(
                                        from->cctx,
                                        insn->returns->items.arr[0]->pos,
                                        DIAG_HINT,
                                        "Return type is %s",
                                        ir_prim_name[returns[0].dest_var->prim_type]
                                    );
                                }
                                insn_ok = false;
                            }
                        }
                        goto operand_nomem;

                    case IR_KEYW_call:
                        // First operand must be a memory operand.
                        if (operands[0].type != IR_OPERAND_TYPE_MEM) {
                            cctx_diagnostic(
                                from->cctx,
                                insn->operands->items.arr[0]->pos,
                                DIAG_ERR,
                                "Operand must be a memory operand"
                            );
                            insn_ok = false;
                        }
                        goto operand_nomem;

                    case IR_KEYW_return:
                    case IR_KEYW_mov:
                    operand_nomem:
                        // Operand must not be a memory operand.
                        for (size_t i = insn->mnemonic == IR_KEYW_call; i < operands_len; i++) {
                            if (operands[i].type == IR_OPERAND_TYPE_MEM
                                || (operands[i].type == IR_OPERAND_TYPE_STRUCT && insn->mnemonic != IR_KEYW_return
                                    && insn->mnemonic != IR_KEYW_call)) {
                                cctx_diagnostic(
                                    from->cctx,
                                    insn->operands->items.arr[i]->pos,
                                    DIAG_ERR,
                                    "Operand must not be a memory operand"
                                );
                                insn_ok = false;
                            }
                        }
                        break;

                    case IR_KEYW_alloca:
                        // Operand must be of integer type.
                        if (operands[0].type != IR_OPERAND_TYPE_REG
                            && !ir_prim_is_integer(ir_operand_prim(operands[0]))) {
                            cctx_diagnostic(
                                from->cctx,
                                insn->operands->items.arr[0]->pos,
                                DIAG_ERR,
                                "Operand must be of integer type"
                            );
                            insn_ok = false;
                        }
                        break;

                    case IR_KEYW_callframe_enter:
                    case IR_KEYW_callframe_exit:
                        if (operands_len != 1) {
                            cctx_diagnostic(from->cctx, insn->mnemonic_pos, DIAG_ERR, "Instruction takes 1 operand");
                            insn_ok = false;
                        } else if (operands[0].type != IR_OPERAND_TYPE_MEM) {
                            cctx_diagnostic(
                                from->cctx,
                                insn->operands->items.arr[0]->pos,
                                DIAG_ERR,
                                "Operand must be a memory operand"
                            );
                            insn_ok = false;
                        } else if (operands[0].mem.base_type != IR_MEMBASE_FRAME) {
                            cctx_diagnostic(
                                from->cctx,
                                insn->operands->items.arr[0]->pos,
                                DIAG_ERR,
                                "Memory reference must be a stack frame"
                            );
                            insn_ok = false;
                        } else if (operands[0].mem.offset != 0) {
                            cctx_diagnostic(
                                from->cctx,
                                insn->operands->items.arr[0]->pos,
                                DIAG_ERR,
                                "Offset must be 0"
                            );
                            insn_ok = false;
                        }
                        break;
                }

                // Finally append the instruction.
                if (insn_ok) {
                    switch (insn->mnemonic) {
                        default: UNREACHABLE();

                        case IR_KEYW_jump: ir_add_jump(IR_APPEND(cur_code), operands[0].mem.base_code); break;

                        case IR_KEYW_branch:
                            ir_add_branch(IR_APPEND(cur_code), operands[1], operands[0].mem.base_code);
                            break;

                        case IR_KEYW_load: ir_add_load(IR_APPEND(cur_code), returns[0], operands[0].mem); break;

                        case IR_KEYW_store: ir_add_store(IR_APPEND(cur_code), operands[1], operands[0].mem); break;

                        case IR_KEYW_lea: ir_add_lea(IR_APPEND(cur_code), returns[0], operands[0].mem); break;

                        case IR_KEYW_call:
                            ir_add_call(
                                IR_APPEND(cur_code),
                                operands[0].mem,
                                returns_len != 0,
                                returns_len ? returns[0] : (ir_retval_t){0},
                                operands_len - 1,
                                operands + 1
                            );
                            break;

                        case IR_KEYW_return: ir_add_return(IR_APPEND(cur_code), operands_len, operands); break;

#define IR_OP1_DEF(x) case IR_KEYW_##x:
#include "defs/ir_op1.inc"
                            ir_add_expr1(
                                IR_APPEND(cur_code),
                                returns[0],
                                insn->mnemonic - IR_KEYW_mov + IR_OP1_mov,
                                operands[0]
                            );
                            break;

#define IR_OP2_DEF(x) case IR_KEYW_##x:
#include "defs/ir_op2.inc"
                            ir_add_expr2(
                                IR_APPEND(cur_code),
                                returns[0],
                                insn->mnemonic - IR_KEYW_sgtu + IR_OP2_sgtu,
                                operands[0],
                                operands[1]
                            );
                            break;

                        case IR_KEYW_memcpy:
                            ir_add_memcpy(IR_APPEND(cur_code), operands[0].mem, operands[1].mem, operands[2]);
                            break;

                        case IR_KEYW_memset:
                            ir_add_memset(IR_APPEND(cur_code), operands[0].mem, operands[1], operands[2]);
                            break;

                        case IR_KEYW_clobber: ir_add_clobber(IR_APPEND(cur_code), returns_len, returns); break;

                        case IR_KEYW_alloca: ir_add_alloca(IR_APPEND(cur_code), returns[0], operands[0]); break;

                        case IR_KEYW_callframe_enter:
                            ir_add_callframe_enter(IR_APPEND(cur_code), operands[0].mem.base_frame);
                            break;

                        case IR_KEYW_callframe_exit:
                            ir_add_callframe_exit(IR_APPEND(cur_code), operands[0].mem.base_frame);
                            break;

                        case IR_KEYW_mark_used: ir_add_mark_used(IR_APPEND(cur_code), operands_len, operands); break;

                        case IR_KEYW_epilogue: ir_add_epilogue(IR_APPEND(cur_code)); break;
                    }
                }

                has_errors |= !insn_ok;
                lilycc_free(operands);
                lilycc_free(returns);
            } break;
        }
    }
#undef get_by_name
    if (!func->code_list.len) {
        cctx_diagnostic(from->cctx, ast->keyword_pos, DIAG_ERR, "Function has no code");
    } else if (!has_entry) {
        cctx_diagnostic(from->cctx, ast->keyword_pos, DIAG_ERR, "Function has no entrypoint");
    }
    if (has_errors || from->cctx->n_err != errors) {
        ir_func_delete(func);
        func = NULL;
    }
    set_clear(&taken_names);
    ir_ast_function_delete(ast);
    return func;
}

// Helper to deserialize a single IR function from a string.
// Returns NULL if there are any syntax errors.
ir_func_t *ir_func_deserialize_str(
    char const *data, size_t data_len, char const *virt_filename, backend_profile_t const *profile_opt
) {
    cctx_t      *cctx    = cctx_create();
    srcfile_t   *srcfile = srcfile_create(cctx, virt_filename, data, data_len);
    tokenizer_t *tctx    = ir_tkn_create(srcfile);

    ir_func_t *res = ir_func_deserialize(tctx, profile_opt);

    dlist_foreach_node(diagnostic_t, diag, &cctx->diagnostics) {
        print_diagnostic(diag, stderr);
    }

    tkn_ctx_delete(tctx);
    cctx_delete(cctx);

    return res;
}
