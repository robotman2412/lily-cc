
// SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

// clang-format off



#ifndef IR_AST_DEF
#define IR_AST_DEF(name)
#endif

#ifndef IR_AST_UNION_DEF
#define IR_AST_UNION_DEF(name, ...) IR_AST_DEF(name)
#endif

#ifndef IR_AST_UNION_FIELD
#define IR_AST_UNION_FIELD(parent, type, name, union_tag)
#endif

#ifndef IR_AST_UNION_CHILD
#define IR_AST_UNION_CHILD(parent, ast_type, name, union_tag) IR_AST_UNION_FIELD(parent, ir_ast_##ast_type##_t *, name, union_tag)
#endif

#ifndef IR_AST_META_STRUCT_DEF
#define IR_AST_META_STRUCT_DEF(name) IR_AST_STRUCT_DEF_##name(IR_AST_STRUCT_DEF, IR_AST_STRUCT_FIELD, IR_AST_STRUCT_CHILD)
#endif

#ifndef IR_AST_STRUCT_DEF
#define IR_AST_STRUCT_DEF(name, ...) IR_AST_DEF(name)
#endif

#ifndef IR_AST_STRUCT_FIELD
#define IR_AST_STRUCT_FIELD(parent, type, name)
#endif

#ifndef IR_AST_STRUCT_CHILD
#define IR_AST_STRUCT_CHILD(parent, ast_type, name) IR_AST_STRUCT_FIELD(parent, ir_ast_##ast_type##_t *, name)
#endif

#ifndef IR_AST_LIST_DEF
#define IR_AST_LIST_DEF(item_type) IR_AST_DEF(item_type##_list)
#endif



#define IR_AST_STRUCT_DEF_garbage(IR_AST_STRUCT_DEF, IR_AST_STRUCT_FIELD, IR_AST_STRUCT_CHILD) \
/* Invalid syntax; position records the rejected source span. */ \
IR_AST_STRUCT_DEF(garbage, \
)
IR_AST_META_STRUCT_DEF(garbage)

#define IR_AST_STRUCT_DEF_ident(IR_AST_STRUCT_DEF, IR_AST_STRUCT_FIELD, IR_AST_STRUCT_CHILD) \
/* An unresolved name; retains its spelling and source position. */ \
IR_AST_STRUCT_DEF(ident, \
    /* Owned NUL-terminated name, without identifier delimiters. */ \
    IR_AST_STRUCT_FIELD(ident, ir_ast_cstr_t, name) \
    /* Local, global, bare, or register identifier. */ \
    IR_AST_STRUCT_FIELD(ident, ir_identtype_t, kind) \
)
IR_AST_META_STRUCT_DEF(ident)

#define IR_AST_STRUCT_DEF_constant(IR_AST_STRUCT_DEF, IR_AST_STRUCT_FIELD, IR_AST_STRUCT_CHILD) \
/* A typed literal, before semantic validation. */ \
IR_AST_STRUCT_DEF(constant, \
    /* Literal value and primitive type. */ \
    IR_AST_STRUCT_FIELD(constant, ir_const_t, value) \
)
IR_AST_META_STRUCT_DEF(constant)

// A named or CPU-register memory base. Absolute addresses have no base node.
IR_AST_UNION_DEF(membase,
    IR_AST_UNION_CHILD(membase, ident, ident, MEMBASE_IDENT)
    IR_AST_UNION_FIELD(membase, size_t, regno, MEMBASE_REG)
    IR_AST_UNION_CHILD(membase, garbage, garbage, MEMBASE_GARBAGE)
)

#define IR_AST_STRUCT_DEF_memoperand(IR_AST_STRUCT_DEF, IR_AST_STRUCT_FIELD, IR_AST_STRUCT_CHILD) \
/* Memory operand: optional type, optional base, and optional signed offset. */ \
IR_AST_STRUCT_DEF(memoperand, \
    /* IR_N_PRIM when the type is inferred. */ \
    IR_AST_STRUCT_FIELD(memoperand, ir_prim_t, type) \
    /* Type position, zero when omitted. */ \
    IR_AST_STRUCT_FIELD(memoperand, pos_t, type_pos) \
    /* Named or register base, or NULL for an absolute address. */ \
    IR_AST_STRUCT_CHILD(memoperand, membase, base) \
    /* Offset literal, or NULL for zero. */ \
    IR_AST_STRUCT_CHILD(memoperand, constant, offset) \
    /* Subtract the offset instead of adding it. */ \
    IR_AST_STRUCT_FIELD(memoperand, bool, subtract) \
    /* Add/subtract operator position, zero when omitted. */ \
    IR_AST_STRUCT_FIELD(memoperand, pos_t, oper_pos) \
)
IR_AST_META_STRUCT_DEF(memoperand)

#define IR_AST_STRUCT_DEF_struct(IR_AST_STRUCT_DEF, IR_AST_STRUCT_FIELD, IR_AST_STRUCT_CHILD) \
/* Struct value referencing a stack frame, used by operands and return values. */ \
IR_AST_STRUCT_DEF(struct, \
    /* Stack frame name. */ \
    IR_AST_STRUCT_CHILD(struct, ident, frame) \
)
IR_AST_META_STRUCT_DEF(struct)

#define IR_AST_STRUCT_DEF_operand(IR_AST_STRUCT_DEF, IR_AST_STRUCT_FIELD, IR_AST_STRUCT_CHILD) \
IR_AST_STRUCT_DEF(operand, \
    IR_AST_STRUCT_FIELD(operand, ir_sign_t, sign) \
    IR_AST_STRUCT_CHILD(operand, operand_value, value) \
)
IR_AST_META_STRUCT_DEF(operand)

IR_AST_UNION_DEF(operand_value,
    IR_AST_UNION_CHILD(operand_value, ident, ident, OPERAND_IDENT)
    IR_AST_UNION_FIELD(operand_value, size_t, regno, OPERAND_REG)
    IR_AST_UNION_CHILD(operand_value, constant, constant, OPERAND_CONSTANT)
    IR_AST_UNION_FIELD(operand_value, ir_prim_t, undef, OPERAND_UNDEF)
    IR_AST_UNION_CHILD(operand_value, memoperand, mem, OPERAND_MEM)
    IR_AST_UNION_CHILD(operand_value, struct, struct, OPERAND_STRUCT)
    IR_AST_UNION_CHILD(operand_value, garbage, garbage, OPERAND_GARBAGE)
)

IR_AST_LIST_DEF(operand)

// An instruction return destination.
IR_AST_UNION_DEF(retval,
    IR_AST_UNION_CHILD(retval, ident, ident, RETVAL_IDENT)
    IR_AST_UNION_FIELD(retval, size_t, regno, RETVAL_REG)
    IR_AST_UNION_CHILD(retval, struct, struct, RETVAL_STRUCT)
    IR_AST_UNION_CHILD(retval, garbage, garbage, RETVAL_GARBAGE)
)

IR_AST_LIST_DEF(retval)

#define IR_AST_STRUCT_DEF_bind(IR_AST_STRUCT_DEF, IR_AST_STRUCT_FIELD, IR_AST_STRUCT_CHILD) \
/* Combinator predecessor and bound operand. */ \
IR_AST_STRUCT_DEF(bind, \
    /* Predecessor code block name. */ \
    IR_AST_STRUCT_CHILD(bind, ident, pred) \
    /* Variable or constant to bind. */ \
    IR_AST_STRUCT_CHILD(bind, operand, value) \
)
IR_AST_META_STRUCT_DEF(bind)

IR_AST_LIST_DEF(bind)

#define IR_AST_STRUCT_DEF_insn(IR_AST_STRUCT_DEF, IR_AST_STRUCT_FIELD, IR_AST_STRUCT_CHILD) \
/* Instruction, retaining the returns/mnemonic/arguments structure. */ \
IR_AST_STRUCT_DEF(insn, \
    /* Return destinations; empty when there are none. */ \
    IR_AST_STRUCT_CHILD(insn, retval_list, returns) \
    /* Instruction keyword. */ \
    IR_AST_STRUCT_FIELD(insn, ir_keyw_t, mnemonic) \
    /* Instruction keyword position. */ \
    IR_AST_STRUCT_FIELD(insn, pos_t, mnemonic_pos) \
    /* Ordinary arguments; NULL for comb. */ \
    IR_AST_STRUCT_CHILD(insn, operand_list, operands) \
    /* Combinator bindings; NULL for other instructions. */ \
    IR_AST_STRUCT_CHILD(insn, bind_list, bindings) \
)
IR_AST_META_STRUCT_DEF(insn)

#define IR_AST_STRUCT_DEF_var(IR_AST_STRUCT_DEF, IR_AST_STRUCT_FIELD, IR_AST_STRUCT_CHILD) \
/* Variable definition. */ \
IR_AST_STRUCT_DEF(var, \
    /* Variable name. */ \
    IR_AST_STRUCT_CHILD(var, ident, name) \
    /* Declared primitive type. */ \
    IR_AST_STRUCT_FIELD(var, ir_prim_t, type) \
    /* Declared type position. */ \
    IR_AST_STRUCT_FIELD(var, pos_t, type_pos) \
)
IR_AST_META_STRUCT_DEF(var)

#define IR_AST_STRUCT_DEF_code(IR_AST_STRUCT_DEF, IR_AST_STRUCT_FIELD, IR_AST_STRUCT_CHILD) \
/* Code block definition. */ \
IR_AST_STRUCT_DEF(code, \
    /* Referenced local name. */ \
    IR_AST_STRUCT_CHILD(code, ident, name) \
)
IR_AST_META_STRUCT_DEF(code)

// Operand of an arg directive; distinct from instruction operands and return destinations.
IR_AST_UNION_DEF(argoperand,
    IR_AST_UNION_CHILD(argoperand, ident, ident, ARGOPERAND_IDENT)
    IR_AST_UNION_CHILD(argoperand, struct, struct, ARGOPERAND_STRUCT)
    IR_AST_UNION_FIELD(argoperand, ir_prim_t, ignored, ARGOPERAND_IGNORED)
    IR_AST_UNION_CHILD(argoperand, garbage, garbage, ARGOPERAND_GARBAGE)
)

#define IR_AST_STRUCT_DEF_arg(IR_AST_STRUCT_DEF, IR_AST_STRUCT_FIELD, IR_AST_STRUCT_CHILD) \
/* Function argument definition. */ \
IR_AST_STRUCT_DEF(arg, \
    /* Variable, struct frame, or ignored primitive argument. */ \
    IR_AST_STRUCT_CHILD(arg, argoperand, value) \
)
IR_AST_META_STRUCT_DEF(arg)

#define IR_AST_STRUCT_DEF_rettype_prim(IR_AST_STRUCT_DEF, IR_AST_STRUCT_FIELD, IR_AST_STRUCT_CHILD) \
/* Primitive function return type and ABI extension preference. */ \
IR_AST_STRUCT_DEF(rettype_prim, \
    IR_AST_STRUCT_FIELD(rettype_prim, ir_prim_t, type) \
    IR_AST_STRUCT_FIELD(rettype_prim, pos_t, type_pos) \
    IR_AST_STRUCT_FIELD(rettype_prim, ir_sign_t, sign) \
    /* Zero position when the extension preference is omitted. */ \
    IR_AST_STRUCT_FIELD(rettype_prim, pos_t, sign_pos) \
)
IR_AST_META_STRUCT_DEF(rettype_prim)

#define IR_AST_STRUCT_DEF_struct_type(IR_AST_STRUCT_DEF, IR_AST_STRUCT_FIELD, IR_AST_STRUCT_CHILD) \
/* Struct layout used by a function return declaration. */ \
IR_AST_STRUCT_DEF(struct_type, \
    IR_AST_STRUCT_CHILD(struct_type, constant, size) \
    IR_AST_STRUCT_CHILD(struct_type, constant, align) \
)
IR_AST_META_STRUCT_DEF(struct_type)

// Function return declaration; distinct from instruction return destinations.
IR_AST_UNION_DEF(rettype,
    IR_AST_UNION_CHILD(rettype, rettype_prim, prim, RETTYPE_PRIM)
    IR_AST_UNION_CHILD(rettype, struct_type, struct, RETTYPE_STRUCT)
    IR_AST_UNION_CHILD(rettype, garbage, garbage, RETTYPE_GARBAGE)
)

#define IR_AST_STRUCT_DEF_entry(IR_AST_STRUCT_DEF, IR_AST_STRUCT_FIELD, IR_AST_STRUCT_CHILD) \
/* Entrypoint definition. */ \
IR_AST_STRUCT_DEF(entry, \
    /* Referenced local name. */ \
    IR_AST_STRUCT_CHILD(entry, ident, name) \
)
IR_AST_META_STRUCT_DEF(entry)

#define IR_AST_STRUCT_DEF_frame(IR_AST_STRUCT_DEF, IR_AST_STRUCT_FIELD, IR_AST_STRUCT_CHILD) \
/* Stack frame definition. */ \
IR_AST_STRUCT_DEF(frame, \
    /* Stack frame name. */ \
    IR_AST_STRUCT_CHILD(frame, ident, name) \
    /* Size literal; validated during semantic analysis. */ \
    IR_AST_STRUCT_CHILD(frame, constant, size) \
    /* Alignment literal; validated during semantic analysis. */ \
    IR_AST_STRUCT_CHILD(frame, constant, align) \
)
IR_AST_META_STRUCT_DEF(frame)

IR_AST_UNION_DEF(stmt,
    IR_AST_UNION_CHILD(stmt, insn, insn, STMT_INSN)
    IR_AST_UNION_CHILD(stmt, var, var, STMT_VAR)
    IR_AST_UNION_CHILD(stmt, code, code, STMT_CODE)
    IR_AST_UNION_CHILD(stmt, arg, arg, STMT_ARG)
    IR_AST_UNION_CHILD(stmt, rettype, rettype, STMT_RETTYPE)
    IR_AST_UNION_CHILD(stmt, entry, entry, STMT_ENTRY)
    IR_AST_UNION_CHILD(stmt, frame, frame, STMT_FRAME)
    IR_AST_UNION_CHILD(stmt, garbage, garbage, STMT_GARBAGE)
)

IR_AST_LIST_DEF(stmt)

#define IR_AST_STRUCT_DEF_function(IR_AST_STRUCT_DEF, IR_AST_STRUCT_FIELD, IR_AST_STRUCT_CHILD) \
/* Complete function definition with statements in source order. */ \
IR_AST_STRUCT_DEF(function, \
    /* Whether the function uses SSA form. */ \
    IR_AST_STRUCT_FIELD(function, bool, is_ssa) \
    /* function/ssa_function keyword position. */ \
    IR_AST_STRUCT_FIELD(function, pos_t, keyword_pos) \
    /* Global function name. */ \
    IR_AST_STRUCT_CHILD(function, ident, name) \
    /* Function body. */ \
    IR_AST_STRUCT_CHILD(function, stmt_list, stmts) \
)
IR_AST_META_STRUCT_DEF(function)

#undef IR_AST_DEF
#undef IR_AST_UNION_DEF
#undef IR_AST_UNION_CHILD
#undef IR_AST_UNION_FIELD
#undef IR_AST_META_STRUCT_DEF
#undef IR_AST_STRUCT_DEF
#undef IR_AST_STRUCT_CHILD
#undef IR_AST_STRUCT_FIELD
#undef IR_AST_LIST_DEF
