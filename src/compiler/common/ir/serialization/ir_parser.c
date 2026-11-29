// SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "ir_parser.h"

#include "ir_tokenizer.h"

// Function headers are also recovery boundaries, so a broken function cannot
// consume the next one when parsing a stream of function definitions.
static bool is_function(token_t tkn) {
    return tkn.type == TOKENTYPE_KEYWORD && (tkn.subtype == IR_KEYW_function || tkn.subtype == IR_KEYW_ssa_function);
}

static bool is_line_end(token_t tkn) {
    return tkn.type == TOKENTYPE_EOL || tkn.type == TOKENTYPE_EOF;
}

static bool is_other(token_t tkn, ir_tokentype_t type) {
    return tkn.type == TOKENTYPE_OTHER && tkn.subtype == (int)type;
}

static bool is_prim(token_t tkn) {
    return tkn.type == TOKENTYPE_KEYWORD && tkn.subtype >= IR_KEYW_i8 && tkn.subtype <= IR_KEYW_f64;
}

static void skip_eol(tokenizer_t *from) {
    while (tkn_peek(from).type == TOKENTYPE_EOL) {
        tkn_delete(tkn_next(from));
    }
}

static void until_eol(tokenizer_t *from) {
    while (!is_line_end(tkn_peek(from)) && !is_function(tkn_peek(from))) {
        tkn_delete(tkn_next(from));
    }
}

static bool expect_eol(tokenizer_t *from) {
    token_t peek = tkn_peek(from);
    if (is_line_end(peek)) {
        if (peek.type == TOKENTYPE_EOL) {
            tkn_delete(tkn_next(from));
        }
        return true;
    }
    cctx_diagnostic(from->cctx, peek.pos, DIAG_ERR, "Expected end-of-line");
    until_eol(from);
    return false;
}

static bool expect_other(tokenizer_t *from, ir_tokentype_t type, char const *description) {
    token_t peek = tkn_peek(from);
    if (!is_other(peek, type)) {
        cctx_diagnostic(from->cctx, peek.pos, DIAG_ERR, "Expected %s", description);
        return false;
    }
    tkn_delete(tkn_next(from));
    return true;
}

static bool expect_keyword(tokenizer_t *from, ir_keyw_t type) {
    token_t peek = tkn_peek(from);
    if (peek.type != TOKENTYPE_KEYWORD || peek.subtype != (int)type) {
        cctx_diagnostic(from->cctx, peek.pos, DIAG_ERR, "Expected `%s`", ir_keywords[type]);
        return false;
    }
    tkn_delete(tkn_next(from));
    return true;
}

static ir_ast_ident_t *parse_ident(tokenizer_t *from, ir_identtype_t kind) {
    token_t tkn = tkn_peek(from);
    if (tkn.type != TOKENTYPE_IDENT || tkn.subtype != (int)kind) {
        cctx_diagnostic(
            from->cctx,
            tkn.pos,
            DIAG_ERR,
            "Expected %s identifier",
            kind == IR_IDENT_GLOBAL ? "global" : "local"
        );
        return NULL;
    }
    tkn                 = tkn_next(from);
    ir_ast_ident_t *res = ir_ast_ident_create(tkn.pos, tkn.strval, kind);
    tkn.strval          = NULL;
    tkn_delete(tkn);
    return res;
}

static ir_ast_constant_t *parse_constant(tokenizer_t *from) {
    token_t tkn = tkn_peek(from);
    if (tkn.type != TOKENTYPE_ICONST) {
        cctx_diagnostic(from->cctx, tkn.pos, DIAG_ERR, "Expected number");
        return NULL;
    }
    tkn                    = tkn_next(from);
    ir_ast_constant_t *res = ir_ast_constant_create(
        tkn.pos,
        (ir_const_t){
            .prim_type = tkn.subtype,
            .constl    = tkn.ival,
            .consth    = tkn.ivalh,
        }
    );
    tkn_delete(tkn);
    return res;
}

// Resolve the same names used when serializing CPU registers.
static bool parse_regno(tokenizer_t *from, backend_profile_t const *profile_opt, size_t *value) {
    token_t tkn = tkn_next(from);
    if (!profile_opt || !profile_opt->gpr_names) {
        cctx_diagnostic(
            from->cctx,
            tkn.pos,
            DIAG_ERR,
            "CPU register requires a backend profile with register definitions"
        );
    } else {
        for (size_t regno = 0; regno < profile_opt->gpr_count; regno++) {
            char const *name = profile_opt->gpr_names[regno];
            if (name && !strcmp(name, tkn.strval)) {
                *value = regno;
                tkn_delete(tkn);
                return true;
            }
        }
        cctx_diagnostic(from->cctx, tkn.pos, DIAG_ERR, "Unknown CPU register $%s", tkn.strval);
    }
    tkn_delete(tkn);
    return false;
}

static ir_ast_struct_t *parse_struct(tokenizer_t *from) {
    pos_t pos = tkn_peek(from).pos;
    if (!expect_keyword(from, IR_KEYW_struct)) {
        return NULL;
    }
    ir_ast_ident_t *frame = parse_ident(from, IR_IDENT_LOCAL);
    if (!frame) {
        return NULL;
    }
    return ir_ast_struct_create(pos_including(pos, frame->pos), frame);
}

ir_ast_membase_t *ir_parse_membase(tokenizer_t *from, backend_profile_t const *profile_opt) {
    token_t peek = tkn_peek(from);
    if (peek.type == TOKENTYPE_IDENT && (peek.subtype == IR_IDENT_LOCAL || peek.subtype == IR_IDENT_GLOBAL)) {
        return ir_ast_membase_create_ident(parse_ident(from, peek.subtype));
    } else if (peek.type == TOKENTYPE_IDENT && peek.subtype == IR_IDENT_REG) {
        size_t regno;
        return parse_regno(from, profile_opt, &regno) ? ir_ast_membase_create_regno(peek.pos, regno) : NULL;
    }
    cctx_diagnostic(from->cctx, peek.pos, DIAG_ERR, "Expected a local identifier, global symbol or CPU register");
    return NULL;
}

ir_ast_memoperand_t *ir_parse_memoperand(tokenizer_t *from, backend_profile_t const *profile_opt) {
    pos_t start = tkn_peek(from).pos;
    if (!expect_other(from, IR_TKN_LPAR, "(")) {
        return NULL;
    }
    ir_prim_t type     = IR_N_PRIM;
    pos_t     type_pos = {0}, oper_pos = {0};
    if (is_prim(tkn_peek(from))) {
        token_t tkn = tkn_next(from);
        type        = tkn.subtype - IR_KEYW_i8 + IR_PRIM_i8;
        type_pos    = tkn.pos;
        tkn_delete(tkn);
    }
    ir_ast_membase_t  *base     = NULL;
    ir_ast_constant_t *offset   = NULL;
    bool               subtract = false;
    token_t            peek     = tkn_peek(from);
    if (peek.type == TOKENTYPE_ICONST) {
        offset = parse_constant(from);
    } else {
        base = ir_parse_membase(from, profile_opt);
        if (!base) {
            goto fail;
        }
        peek = tkn_peek(from);
        if (is_other(peek, IR_TKN_ADD) || is_other(peek, IR_TKN_SUB)) {
            subtract = is_other(peek, IR_TKN_SUB);
            oper_pos = peek.pos;
            tkn_delete(tkn_next(from));
            offset = parse_constant(from);
            if (!offset) {
                goto fail;
            }
        }
    }
    pos_t end = tkn_peek(from).pos;
    if (!expect_other(from, IR_TKN_RPAR, ")")) {
        goto fail;
    }
    return ir_ast_memoperand_create(pos_including(start, end), type, type_pos, base, offset, subtract, oper_pos);
fail:
    ir_ast_membase_delete(base);
    ir_ast_constant_delete(offset);
    return NULL;
}

ir_ast_operand_value_t *ir_parse_operand_value(tokenizer_t *from, backend_profile_t const *profile_opt) {
    token_t peek = tkn_peek(from);
    if (peek.type == TOKENTYPE_IDENT && peek.subtype == IR_IDENT_LOCAL) {
        return ir_ast_operand_value_create_ident(parse_ident(from, IR_IDENT_LOCAL));
    } else if (peek.type == TOKENTYPE_IDENT && peek.subtype == IR_IDENT_REG) {
        size_t regno;
        return parse_regno(from, profile_opt, &regno) ? ir_ast_operand_value_create_regno(peek.pos, regno) : NULL;
    } else if (peek.type == TOKENTYPE_ICONST) {
        return ir_ast_operand_value_create_constant(parse_constant(from));
    } else if (peek.type == TOKENTYPE_KEYWORD && (peek.subtype == IR_KEYW_true || peek.subtype == IR_KEYW_false)) {
        tkn_delete(tkn_next(from));
        return ir_ast_operand_value_create_constant(
            ir_ast_constant_create(peek.pos, IR_CONST_BOOL(peek.subtype == IR_KEYW_true))
        );
    } else if (is_other(peek, IR_TKN_UNDEF)) {
        tkn_delete(tkn_next(from));
        return ir_ast_operand_value_create_undef(peek.pos, peek.ival);
    } else if (peek.type == TOKENTYPE_KEYWORD && peek.subtype == IR_KEYW_struct) {
        ir_ast_struct_t *value = parse_struct(from);
        return value ? ir_ast_operand_value_create_struct(value) : NULL;
    } else if (is_other(peek, IR_TKN_LPAR)) {
        ir_ast_memoperand_t *mem = ir_parse_memoperand(from, profile_opt);
        return mem ? ir_ast_operand_value_create_mem(mem) : NULL;
    }
    cctx_diagnostic(from->cctx, peek.pos, DIAG_ERR, "Expected an operand value");
    return NULL;
}

ir_ast_operand_t *ir_parse_operand(tokenizer_t *from, backend_profile_t const *profile_opt) {
    token_t   peek  = tkn_peek(from);
    pos_t     start = peek.pos;
    ir_sign_t sign  = IR_SIGN_AGNOSTIC;
    if (peek.type == TOKENTYPE_KEYWORD && (peek.subtype == IR_KEYW_signext || peek.subtype == IR_KEYW_zeroext)) {
        sign = peek.subtype == IR_KEYW_signext ? IR_SIGN_SIGNEXT : IR_SIGN_ZEROEXT;
        tkn_delete(tkn_next(from));
    }
    ir_ast_operand_value_t *value = ir_parse_operand_value(from, profile_opt);
    return value ? ir_ast_operand_create(pos_including(start, value->pos), sign, value) : NULL;
}

ir_ast_retval_t *ir_parse_retval(tokenizer_t *from, backend_profile_t const *profile_opt) {
    token_t peek = tkn_peek(from);
    if (peek.type == TOKENTYPE_IDENT && peek.subtype == IR_IDENT_LOCAL) {
        return ir_ast_retval_create_ident(parse_ident(from, IR_IDENT_LOCAL));
    } else if (peek.type == TOKENTYPE_IDENT && peek.subtype == IR_IDENT_REG) {
        size_t regno;
        return parse_regno(from, profile_opt, &regno) ? ir_ast_retval_create_regno(peek.pos, regno) : NULL;
    } else if (peek.type == TOKENTYPE_KEYWORD && peek.subtype == IR_KEYW_struct) {
        ir_ast_struct_t *value = parse_struct(from);
        return value ? ir_ast_retval_create_struct(value) : NULL;
    }
    cctx_diagnostic(from->cctx, peek.pos, DIAG_ERR, "Expected a variable, register or struct destination");
    return NULL;
}

ir_ast_bind_t *ir_parse_bind(tokenizer_t *from, backend_profile_t const *profile_opt) {
    ir_ast_ident_t *pred = parse_ident(from, IR_IDENT_LOCAL);
    if (!pred) {
        return NULL;
    }
    ir_ast_operand_t *value = ir_parse_operand(from, profile_opt);
    if (!value) {
        ir_ast_ident_delete(pred);
        return NULL;
    }
    if (value->value->tag != IR_AST_TAG_OPERAND_IDENT && value->value->tag != IR_AST_TAG_OPERAND_CONSTANT
        && value->value->tag != IR_AST_TAG_OPERAND_UNDEF) {
        cctx_diagnostic(from->cctx, value->pos, DIAG_ERR, "Expected a variable or constant binding");
        ir_ast_ident_delete(pred);
        ir_ast_operand_delete(value);
        return NULL;
    }
    return ir_ast_bind_create(pos_including(pred->pos, value->pos), pred, value);
}

// Lists own every successfully parsed item, including on an error path.
#define PARSE_LIST(func, type, item_parser)                                                                            \
    ir_ast_##type##_list_t *ir_parse_##func(tokenizer_t *from, backend_profile_t const *profile_opt) {                 \
        vec_ir_ast_##type##_t items = VEC_INIT;                                                                        \
        pos_t                 start = tkn_peek(from).pos, end = start;                                                 \
        if (is_line_end(tkn_peek(from)) || is_function(tkn_peek(from)) || is_other(tkn_peek(from), IR_TKN_ASSIGN)) {   \
            return ir_ast_##type##_list_create(start, items);                                                          \
        }                                                                                                              \
        while (true) {                                                                                                 \
            ir_ast_##type##_t *item = item_parser(from, profile_opt);                                                  \
            if (!item) {                                                                                               \
                break;                                                                                                 \
            }                                                                                                          \
            vec_push(&items, item);                                                                                    \
            end          = item->pos;                                                                                  \
            token_t peek = tkn_peek(from);                                                                             \
            if (is_line_end(peek) || is_function(peek) || is_other(peek, IR_TKN_ASSIGN)) {                             \
                return ir_ast_##type##_list_create(pos_including(start, end), items);                                  \
            }                                                                                                          \
            if (!expect_other(from, IR_TKN_COMMA, ",")) {                                                              \
                break;                                                                                                 \
            }                                                                                                          \
        }                                                                                                              \
        vec_foreach_val(&items, ir_ast_##type##_delete);                                                               \
        vec_clear(&items);                                                                                             \
        return NULL;                                                                                                   \
    }
PARSE_LIST(ret_list, retval, ir_parse_retval)
PARSE_LIST(operand_list, operand, ir_parse_operand)
PARSE_LIST(bind_list, bind, ir_parse_bind)
#undef PARSE_LIST

static bool is_mnemonic(token_t tkn) {
    if (tkn.type != TOKENTYPE_KEYWORD) {
        return false;
    }
    switch (tkn.subtype) {
#define IR_OP1_DEF(x) case IR_KEYW_##x:
#include "defs/ir_op1.inc"
#define IR_OP2_DEF(x) case IR_KEYW_##x:
#include "defs/ir_op2.inc"
        case IR_KEYW_comb:
        case IR_KEYW_jump:
        case IR_KEYW_branch:
        case IR_KEYW_load:
        case IR_KEYW_store:
        case IR_KEYW_lea:
        case IR_KEYW_call:
        case IR_KEYW_return:
        case IR_KEYW_memcpy:
        case IR_KEYW_memset:
        case IR_KEYW_clobber:
        case IR_KEYW_alloca:
        case IR_KEYW_callframe_enter:
        case IR_KEYW_callframe_exit:
        case IR_KEYW_mark_used:
        case IR_KEYW_epilogue: return true;
        default: return false;
    }
}

ir_ast_insn_t *ir_parse_insn(tokenizer_t *from, backend_profile_t const *profile_opt) {
    token_t                peek  = tkn_peek(from);
    pos_t                  start = peek.pos;
    ir_ast_retval_list_t  *returns;
    ir_ast_operand_list_t *operands = NULL;
    ir_ast_bind_list_t    *bindings = NULL;
    if (peek.type != TOKENTYPE_KEYWORD || peek.subtype == IR_KEYW_struct) {
        returns = ir_parse_ret_list(from, profile_opt);
        if (!returns) {
            return NULL;
        }
        if (!returns->items.len) {
            cctx_diagnostic(from->cctx, start, DIAG_ERR, "Expected a return destination before =");
            goto fail;
        }
        if (!expect_other(from, IR_TKN_ASSIGN, "=")) {
            goto fail;
        }
    } else {
        returns = ir_ast_retval_list_create(start, (vec_ir_ast_retval_t)VEC_INIT);
    }
    peek = tkn_peek(from);
    if (!is_mnemonic(peek)) {
        cctx_diagnostic(from->cctx, peek.pos, DIAG_ERR, "Expected instruction mnemonic");
        goto fail;
    }
    tkn_delete(tkn_next(from));
    pos_t end = peek.pos;
    if (peek.subtype == IR_KEYW_comb) {
        bindings = ir_parse_bind_list(from, profile_opt);
        if (!bindings) {
            goto fail;
        }
        if (bindings->items.len) {
            end = bindings->pos;
        }
    } else {
        operands = ir_parse_operand_list(from, profile_opt);
        if (!operands) {
            goto fail;
        }
        if (operands->items.len) {
            end = operands->pos;
        }
    }
    return ir_ast_insn_create(pos_including(start, end), returns, peek.subtype, peek.pos, operands, bindings);
fail:
    ir_ast_retval_list_delete(returns);
    ir_ast_operand_list_delete(operands);
    ir_ast_bind_list_delete(bindings);
    return NULL;
}

ir_ast_var_t *ir_parse_var(tokenizer_t *from, backend_profile_t const *profile_opt) {
    (void)profile_opt;
    pos_t start = tkn_peek(from).pos;
    if (!expect_keyword(from, IR_KEYW_var)) {
        return NULL;
    }
    ir_ast_ident_t *name = parse_ident(from, IR_IDENT_LOCAL);
    if (!name) {
        return NULL;
    }
    token_t type = tkn_peek(from);
    if (!is_prim(type)) {
        cctx_diagnostic(from->cctx, type.pos, DIAG_ERR, "Expected type");
        ir_ast_ident_delete(name);
        return NULL;
    }
    tkn_delete(tkn_next(from));
    return ir_ast_var_create(pos_including(start, type.pos), name, type.subtype - IR_KEYW_i8 + IR_PRIM_i8, type.pos);
}

#define PARSE_NAMED(name)                                                                                              \
    ir_ast_##name##_t *ir_parse_##name(tokenizer_t *from, backend_profile_t const *profile_opt) {                      \
        (void)profile_opt;                                                                                             \
        pos_t start = tkn_peek(from).pos;                                                                              \
        if (!expect_keyword(from, IR_KEYW_##name)) {                                                                   \
            return NULL;                                                                                               \
        }                                                                                                              \
        ir_ast_ident_t *ident = parse_ident(from, IR_IDENT_LOCAL);                                                     \
        return ident ? ir_ast_##name##_create(pos_including(start, ident->pos), ident) : NULL;                         \
    }
PARSE_NAMED(code)
PARSE_NAMED(entry)
#undef PARSE_NAMED

ir_ast_argoperand_t *ir_parse_argoperand(tokenizer_t *from, backend_profile_t const *profile_opt) {
    (void)profile_opt;
    token_t peek = tkn_peek(from);
    if (is_prim(peek)) {
        tkn_delete(tkn_next(from));
        return ir_ast_argoperand_create_ignored(peek.pos, peek.subtype - IR_KEYW_i8 + IR_PRIM_i8);
    } else if (peek.type == TOKENTYPE_IDENT && peek.subtype == IR_IDENT_LOCAL) {
        return ir_ast_argoperand_create_ident(parse_ident(from, IR_IDENT_LOCAL));
    } else if (peek.type == TOKENTYPE_KEYWORD && peek.subtype == IR_KEYW_struct) {
        ir_ast_struct_t *value = parse_struct(from);
        return value ? ir_ast_argoperand_create_struct(value) : NULL;
    }
    cctx_diagnostic(from->cctx, peek.pos, DIAG_ERR, "Expected a variable, struct or primitive argument type");
    return NULL;
}

ir_ast_arg_t *ir_parse_arg(tokenizer_t *from, backend_profile_t const *profile_opt) {
    pos_t start = tkn_peek(from).pos;
    if (!expect_keyword(from, IR_KEYW_arg)) {
        return NULL;
    }
    ir_ast_argoperand_t *value = ir_parse_argoperand(from, profile_opt);
    return value ? ir_ast_arg_create(pos_including(start, value->pos), value) : NULL;
}

ir_ast_rettype_t *ir_parse_rettype(tokenizer_t *from, backend_profile_t const *profile_opt) {
    (void)profile_opt;
    pos_t start = tkn_peek(from).pos;
    if (!expect_keyword(from, IR_KEYW_rettype)) {
        return NULL;
    }
    token_t   peek        = tkn_peek(from);
    pos_t     value_start = peek.pos;
    ir_sign_t sign        = IR_SIGN_AGNOSTIC;
    pos_t     sign_pos    = {0};
    if (peek.type == TOKENTYPE_KEYWORD && (peek.subtype == IR_KEYW_signext || peek.subtype == IR_KEYW_zeroext)) {
        sign     = peek.subtype == IR_KEYW_signext ? IR_SIGN_SIGNEXT : IR_SIGN_ZEROEXT;
        sign_pos = peek.pos;
        tkn_delete(tkn_next(from));
        peek = tkn_peek(from);
    }
    ir_ast_rettype_t *value;
    if (is_prim(peek)) {
        tkn_delete(tkn_next(from));
        value = ir_ast_rettype_create_prim(ir_ast_rettype_prim_create(
            pos_including(value_start, peek.pos),
            peek.subtype - IR_KEYW_i8 + IR_PRIM_i8,
            peek.pos,
            sign,
            sign_pos
        ));
    } else if (sign == IR_SIGN_AGNOSTIC && peek.type == TOKENTYPE_KEYWORD && peek.subtype == IR_KEYW_struct) {
        tkn_delete(tkn_next(from));
        ir_ast_constant_t *size  = parse_constant(from);
        ir_ast_constant_t *align = size ? parse_constant(from) : NULL;
        if (!align) {
            ir_ast_constant_delete(size);
            return NULL;
        }
        value
            = ir_ast_rettype_create_struct(ir_ast_struct_type_create(pos_including(peek.pos, align->pos), size, align));
    } else {
        cctx_diagnostic(from->cctx, peek.pos, DIAG_ERR, "Expected a primitive or struct return type");
        return NULL;
    }
    value->pos = pos_including(start, value->pos);
    return value;
}

ir_ast_frame_t *ir_parse_frame(tokenizer_t *from, backend_profile_t const *profile_opt) {
    (void)profile_opt;
    pos_t start = tkn_peek(from).pos;
    if (!expect_keyword(from, IR_KEYW_frame)) {
        return NULL;
    }
    ir_ast_ident_t *name = parse_ident(from, IR_IDENT_LOCAL);
    if (!name) {
        return NULL;
    }
    ir_ast_constant_t *size  = parse_constant(from);
    ir_ast_constant_t *align = size ? parse_constant(from) : NULL;
    if (!align) {
        ir_ast_ident_delete(name);
        ir_ast_constant_delete(size);
        return NULL;
    }
    return ir_ast_frame_create(pos_including(start, align->pos), name, size, align);
}

ir_ast_stmt_t *ir_parse_stmt(tokenizer_t *from, backend_profile_t const *profile_opt) {
    skip_eol(from);
    token_t        peek = tkn_peek(from);
    ir_ast_stmt_t *stmt = NULL;
#define PARSE_STMT(name)                                                                                               \
    case IR_KEYW_##name: {                                                                                             \
        ir_ast_##name##_t *value = ir_parse_##name(from, profile_opt);                                                 \
        if (value) {                                                                                                   \
            stmt = ir_ast_stmt_create_##name(value);                                                                   \
        }                                                                                                              \
        break;                                                                                                         \
    }
    if (peek.type == TOKENTYPE_KEYWORD) {
        switch (peek.subtype) {
            PARSE_STMT(var)
            PARSE_STMT(code)
            PARSE_STMT(arg)
            PARSE_STMT(rettype)
            PARSE_STMT(entry)
            PARSE_STMT(frame)
            default: break;
        }
    }
#undef PARSE_STMT
    bool declaration
        = peek.type == TOKENTYPE_KEYWORD
          && (peek.subtype == IR_KEYW_var || peek.subtype == IR_KEYW_code || peek.subtype == IR_KEYW_arg
              || peek.subtype == IR_KEYW_entry || peek.subtype == IR_KEYW_frame || peek.subtype == IR_KEYW_rettype);
    if (!declaration) {
        ir_ast_insn_t *insn = ir_parse_insn(from, profile_opt);
        if (insn) {
            stmt = ir_ast_stmt_create_insn(insn);
        }
    }
    if (!stmt) {
        until_eol(from);
    } else if (!expect_eol(from)) {
        ir_ast_stmt_delete(stmt);
        stmt = NULL;
    }
    return stmt;
}

ir_ast_function_t *ir_parse_func(tokenizer_t *from, backend_profile_t const *profile_opt) {
    skip_eol(from);
    size_t  errors  = from->cctx->n_err;
    token_t keyword = tkn_peek(from);
    if (!is_function(keyword)) {
        cctx_diagnostic(from->cctx, keyword.pos, DIAG_ERR, "Expected `ssa_function` or `function`");
        until_eol(from);
        return NULL;
    }
    tkn_delete(tkn_next(from));
    ir_ast_ident_t *name = parse_ident(from, IR_IDENT_GLOBAL);
    if (!name) {
        until_eol(from);
        return NULL;
    }
    bool              ok    = expect_eol(from);
    vec_ir_ast_stmt_t stmts = VEC_INIT;
    pos_t             end   = name->pos;
    skip_eol(from);
    while (tkn_peek(from).type != TOKENTYPE_EOF && !is_function(tkn_peek(from))) {
        ir_ast_stmt_t *stmt = ir_parse_stmt(from, profile_opt);
        if (stmt) {
            end = stmt->pos;
            vec_push(&stmts, stmt);
        } else {
            ok = false;
        }
        skip_eol(from);
    }
    if (!ok || from->cctx->n_err != errors) {
        ir_ast_ident_delete(name);
        vec_foreach_val(&stmts, ir_ast_stmt_delete);
        vec_clear(&stmts);
        return NULL;
    }
    pos_t body_pos = stmts.len ? pos_including(stmts.arr[0]->pos, end) : name->pos;
    return ir_ast_function_create(
        pos_including(keyword.pos, end),
        keyword.subtype == IR_KEYW_ssa_function,
        keyword.pos,
        name,
        ir_ast_stmt_list_create(body_pos, stmts)
    );
}
