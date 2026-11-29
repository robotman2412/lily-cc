// SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#pragma once

#include "backend.h"
#include "ir_ast.h"

ir_ast_membase_t       *ir_parse_membase(tokenizer_t *from, backend_profile_t const *profile_opt);
ir_ast_memoperand_t    *ir_parse_memoperand(tokenizer_t *from, backend_profile_t const *profile_opt);
ir_ast_insn_t          *ir_parse_insn(tokenizer_t *from, backend_profile_t const *profile_opt);
ir_ast_var_t           *ir_parse_var(tokenizer_t *from, backend_profile_t const *profile_opt);
ir_ast_code_t          *ir_parse_code(tokenizer_t *from, backend_profile_t const *profile_opt);
ir_ast_argoperand_t    *ir_parse_argoperand(tokenizer_t *from, backend_profile_t const *profile_opt);
ir_ast_arg_t           *ir_parse_arg(tokenizer_t *from, backend_profile_t const *profile_opt);
ir_ast_rettype_t       *ir_parse_rettype(tokenizer_t *from, backend_profile_t const *profile_opt);
ir_ast_entry_t         *ir_parse_entry(tokenizer_t *from, backend_profile_t const *profile_opt);
ir_ast_frame_t         *ir_parse_frame(tokenizer_t *from, backend_profile_t const *profile_opt);
ir_ast_bind_t          *ir_parse_bind(tokenizer_t *from, backend_profile_t const *profile_opt);
ir_ast_retval_list_t   *ir_parse_ret_list(tokenizer_t *from, backend_profile_t const *profile_opt);
ir_ast_operand_list_t  *ir_parse_operand_list(tokenizer_t *from, backend_profile_t const *profile_opt);
ir_ast_bind_list_t     *ir_parse_bind_list(tokenizer_t *from, backend_profile_t const *profile_opt);
ir_ast_operand_value_t *ir_parse_operand_value(tokenizer_t *from, backend_profile_t const *profile_opt);
ir_ast_operand_t       *ir_parse_operand(tokenizer_t *from, backend_profile_t const *profile_opt);
ir_ast_retval_t        *ir_parse_retval(tokenizer_t *from, backend_profile_t const *profile_opt);
ir_ast_stmt_t          *ir_parse_stmt(tokenizer_t *from, backend_profile_t const *profile_opt);
ir_ast_function_t      *ir_parse_func(tokenizer_t *from, backend_profile_t const *profile_opt);
