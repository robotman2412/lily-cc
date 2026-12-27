
// SPDX-FileCopyrightText: 2025 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#pragma once

#include "arith128.h"
#include "list.h"
#include "map.h"
#include "set.h"
#include "unreachable.h"
#include "vec.h"

#include <endian.h>
#include <stdlib.h>

// Defines the prototype for a machine-specific assembly menemonic.
typedef struct insn_proto insn_proto_t;

// IR primitive types.
// Must be before <stdbool.h> because it contains the identifier `bool`.
typedef enum __attribute__((packed)) {
#define IR_PRIM_FIRST     IR_PRIM_u8
#define IR_PRIM_DEF(name) IR_PRIM_##name,
#include "defs/ir_primitives.inc"
    IR_N_PRIM,
} ir_prim_t;

// Number of bits (exluding padding) per IR type.
__attribute__((const)) static inline unsigned int ir_prim_bits(ir_prim_t prim) {
    switch (prim) {
        case IR_PRIM_i8: return 8u;
        case IR_PRIM_i16: return 16u;
        case IR_PRIM_i32: return 32u;
        case IR_PRIM_i64: return 64u;
        case IR_PRIM_i128: return 128u;
        case IR_PRIM_bool: return 1u;
        case IR_PRIM_f32: return 32u;
        case IR_PRIM_f64: return 64u;
        case IR_N_PRIM: UNREACHABLE();
    }
    UNREACHABLE();
}

// Number of bits (exluding padding) per IR type.
__attribute__((const)) static inline unsigned int ir_prim_size(ir_prim_t prim) {
    switch (prim) {
        case IR_PRIM_i8: return 1u;
        case IR_PRIM_i16: return 2u;
        case IR_PRIM_i32: return 4u;
        case IR_PRIM_i64: return 8u;
        case IR_PRIM_i128: return 16u;
        case IR_PRIM_bool: return 1u;
        case IR_PRIM_f32: return 4u;
        case IR_PRIM_f64: return 8u;
        case IR_N_PRIM: return 0u;
    }
    UNREACHABLE();
}

// Minimum value of integer primitive types (including bool).
// Meaningless for other primitive types.
__attribute__((const)) static inline i128_t ir_prim_min(ir_prim_t prim, bool is_signed) {
    switch (prim) {
            // clang-format off
        case IR_PRIM_bool: return I128_ZERO; break;
        case IR_PRIM_i8:   return is_signed ? i128(INT8_MIN)  : I128_ZERO; break;
        case IR_PRIM_i16:  return is_signed ? i128(INT16_MIN) : I128_ZERO; break;
        case IR_PRIM_i32:  return is_signed ? i128(INT32_MIN) : I128_ZERO; break;
        case IR_PRIM_i64:  return is_signed ? i128(INT64_MIN) : I128_ZERO; break;
        case IR_PRIM_i128: return is_signed ? I128_MIN        : I128_ZERO; break;
            // clang-format on
        default: // Intentionally meaningless value.
#ifdef NDEBUG
            return I128_ZERO;
#else
            return i128_pack(0xdddddddddddddddd, 0xdddddddddddddddd);
#endif
    }
}

// Maximum value of integer primitive types (including bool).
// Meaningless for other primitive types.
__attribute__((const)) static inline i128_t ir_prim_max(ir_prim_t prim, bool is_signed) {
    switch (prim) {
            // clang-format off
        case IR_PRIM_bool: return ui128(1); break;
        case IR_PRIM_i8:   return is_signed ? i128(INT8_MAX)  : ui128(UINT8_MAX);  break;
        case IR_PRIM_i16:  return is_signed ? i128(INT16_MAX) : ui128(UINT16_MAX); break;
        case IR_PRIM_i32:  return is_signed ? i128(INT32_MAX) : ui128(UINT32_MAX); break;
        case IR_PRIM_i64:  return is_signed ? i128(INT64_MAX) : ui128(UINT64_MAX); break;
        case IR_PRIM_i128: return is_signed ? I128_MAX        : UI128_MAX;         break;
            // clang-format on
        default: // Intentionally meaningless value.
#ifdef NDEBUG
            return I128_ZERO;
#else
            return i128_pack(0xcccccccccccccccc, 0xcccccccccccccccc);
#endif
    }
}

// Whether a primitive is of float type.
__attribute__((const)) static inline bool ir_prim_is_float(ir_prim_t prim) {
    switch (prim) {
        case IR_PRIM_f32:
        case IR_PRIM_f64: return true;
        default: return false;
    }
}

// Whether a primitive is of integer type.
__attribute__((const)) static inline bool ir_prim_is_integer(ir_prim_t prim) {
    switch (prim) {
        case IR_PRIM_i8:
        case IR_PRIM_i16:
        case IR_PRIM_i32:
        case IR_PRIM_i64:
        case IR_PRIM_i128: return true;
        default: return false;
    }
}

// Whether a primitive is of integer or boolean type.
__attribute__((const)) static inline bool ir_prim_is_integer_or_bool(ir_prim_t prim) {
    switch (prim) {
        case IR_PRIM_i8:
        case IR_PRIM_i16:
        case IR_PRIM_i32:
        case IR_PRIM_i64:
        case IR_PRIM_i128:
        case IR_PRIM_bool: return true;
        default: return false;
    }
}

// IR sign-significance.
typedef enum __attribute__((packed)) {
    // Is sign-agnostic (needs no extension).
    IR_SIGN_AGNOSTIC,
    // Needs to be zero-extended.
    IR_SIGN_ZEROEXT,
    // Needs to be sign-extended.
    IR_SIGN_SIGNEXT,
} ir_sign_t;

// Binary IR operators.
typedef enum __attribute__((packed)) {
#define IR_OP2_DEF(name) IR_OP2_##name,
#include "defs/ir_op2.inc"
    IR_N_OP2,
} ir_op2_type_t;

__attribute__((const)) static inline ir_sign_t ir_op2_get_sign(ir_op2_type_t op2) {
    switch (op2) {
        case IR_OP2_shru:
        case IR_OP2_sgtu:
        case IR_OP2_sleu:
        case IR_OP2_sltu:
        case IR_OP2_sgeu:
        case IR_OP2_divu:
        case IR_OP2_remu: return IR_SIGN_ZEROEXT;
        case IR_OP2_sgts:
        case IR_OP2_sles:
        case IR_OP2_slts:
        case IR_OP2_sges:
        case IR_OP2_divs:
        case IR_OP2_rems:
        case IR_OP2_shrs: return IR_SIGN_SIGNEXT;
        case IR_OP2_seq:
        case IR_OP2_sne:
        case IR_OP2_add:
        case IR_OP2_sub:
        case IR_OP2_mul:
        case IR_OP2_shl:
        case IR_OP2_band:
        case IR_OP2_bor:
        case IR_OP2_bxor: return IR_SIGN_AGNOSTIC;
        case IR_N_OP2: UNREACHABLE();
    }
    UNREACHABLE();
}

__attribute__((const)) static inline bool ir_op2_is_compare(ir_op2_type_t op2) {
    switch (op2) {
        case IR_OP2_sgtu:
        case IR_OP2_sleu:
        case IR_OP2_sltu:
        case IR_OP2_sgeu:
        case IR_OP2_sgts:
        case IR_OP2_sles:
        case IR_OP2_slts:
        case IR_OP2_sges:
        case IR_OP2_seq:
        case IR_OP2_sne: return true;
        case IR_OP2_add:
        case IR_OP2_sub:
        case IR_OP2_mul:
        case IR_OP2_divu:
        case IR_OP2_remu:
        case IR_OP2_divs:
        case IR_OP2_rems:
        case IR_OP2_shl:
        case IR_OP2_shru:
        case IR_OP2_shrs:
        case IR_OP2_band:
        case IR_OP2_bor:
        case IR_OP2_bxor: return false;
        case IR_N_OP2: UNREACHABLE();
    }
    UNREACHABLE();
}

__attribute__((const)) static inline bool ir_op2_compare_negate(ir_op2_type_t op2) {
    switch (op2) {
        case IR_OP2_sgtu: return IR_OP2_sleu;
        case IR_OP2_sleu: return IR_OP2_sgtu;
        case IR_OP2_sltu: return IR_OP2_sgeu;
        case IR_OP2_sgeu: return IR_OP2_sltu;
        case IR_OP2_sgts: return IR_OP2_sles;
        case IR_OP2_sles: return IR_OP2_sgts;
        case IR_OP2_slts: return IR_OP2_sges;
        case IR_OP2_sges: return IR_OP2_slts;
        case IR_OP2_seq: return IR_OP2_sne;
        case IR_OP2_sne: return IR_OP2_seq;
        case IR_OP2_add:
        case IR_OP2_sub:
        case IR_OP2_mul:
        case IR_OP2_divu:
        case IR_OP2_remu:
        case IR_OP2_divs:
        case IR_OP2_rems:
        case IR_OP2_shl:
        case IR_OP2_shru:
        case IR_OP2_shrs:
        case IR_OP2_band:
        case IR_OP2_bor:
        case IR_OP2_bxor:
        case IR_N_OP2: UNREACHABLE();
    }
    UNREACHABLE();
}

// Get the operator to use for commuting (swapping left and right side) operands.
// Returns `IR_N_OP2` if commuting is not possible.
__attribute__((const)) static inline ir_op2_type_t ir_op2_get_commuted(ir_op2_type_t op2) {
    switch (op2) {
        case IR_OP2_sgtu: return IR_OP2_sltu;
        case IR_OP2_sleu: return IR_OP2_sgeu;
        case IR_OP2_sltu: return IR_OP2_sgtu;
        case IR_OP2_sgeu: return IR_OP2_sleu;
        case IR_OP2_sgts: return IR_OP2_slts;
        case IR_OP2_sles: return IR_OP2_sges;
        case IR_OP2_slts: return IR_OP2_sgts;
        case IR_OP2_sges: return IR_OP2_sles;
        case IR_OP2_band:
        case IR_OP2_bor:
        case IR_OP2_bxor:
        case IR_OP2_seq:
        case IR_OP2_sne:
        case IR_OP2_add:
        case IR_OP2_mul: return op2;
        case IR_OP2_sub:
        case IR_OP2_divu:
        case IR_OP2_remu:
        case IR_OP2_divs:
        case IR_OP2_rems:
        case IR_OP2_shl:
        case IR_OP2_shru:
        case IR_OP2_shrs: return IR_N_OP2;
        case IR_N_OP2: UNREACHABLE();
    }
    UNREACHABLE();
}

// Unary IR operators.
typedef enum __attribute__((packed)) {
#define IR_OP1_DEF(name) IR_OP1_##name,
#include "defs/ir_op1.inc"
    IR_N_OP1,
} ir_op1_type_t;

__attribute__((const)) static inline ir_sign_t ir_op1_get_sign(ir_op1_type_t op1) {
    switch (op1) {
        case IR_OP1_zeroext: return IR_SIGN_ZEROEXT;
        case IR_OP1_signext: return IR_SIGN_SIGNEXT;
        case IR_OP1_mov:
        case IR_OP1_bitcast:
        case IR_OP1_seqz:
        case IR_OP1_snez:
        case IR_OP1_neg:
        case IR_OP1_bneg: return IR_SIGN_AGNOSTIC;
        case IR_N_OP1: UNREACHABLE();
    }
    UNREACHABLE();
}

// Type of IR instruction.
typedef enum __attribute__((packed)) {
    // 2-operand computation instructions (e.g. `mul` or `slt`).
    IR_INSN_EXPR2,
    // 1-operand computation instructions (e.g. `mov` or `bnot`).
    IR_INSN_EXPR1,
    // Unconditional jump.
    // Operands: target.
    IR_INSN_JUMP,
    // Conditional branch.
    // Operands: target, condition.
    IR_INSN_BRANCH,
    // Load effective address.
    // Operands: memory location.
    IR_INSN_LEA,
    // Load memory.
    // Operands: memory location.
    IR_INSN_LOAD,
    // Store to memory.
    // Operands: memory location, value to store.
    IR_INSN_STORE,
    // SSA function combinator / PHY node.
    IR_INSN_COMBINATOR,
    // Function call.
    IR_INSN_CALL,
    // Return from function the specified operands as per ABI.
    IR_INSN_RETURN,
    // The memory copying intrinsic.
    // Operands: dest. memory location, src. memory location, size in bytes.
    IR_INSN_MEMCPY,
    // The memory filling intrinsic.
    // Operands: dest. memory location, value (must be u8 or s8), size in bytes.
    IR_INSN_MEMSET,
    // Machine instructions; target architecture-dependent.
    IR_INSN_MACHINE,
    // Clobber intrinsic; all destinations of this will have an undefined, useless value from now on.
    // Should be placed immediately before the instruction that clobbers the registers.
    IR_INSN_CLOBBER,
    // Allocate memory on the stack dynamically.
    IR_INSN_ALLOCA,
    // Enter a call frame.
    // Typically decrements the stack pointer to match.
    IR_INSN_CALLFRAME_ENTER,
    // Exit a call frame.
    // Typically increments the stack pointer to match.
    IR_INSN_CALLFRAME_EXIT,
    // Mark arbitrary values as used.
    // Used by ABI lowering and inline assembly.
    IR_INSN_MARK_USED,
    // Placeholder for the function epilogue.
    IR_INSN_EPILOGUE,
} ir_insn_type_t;

// Type of IR operand.
typedef enum __attribute__((packed)) {
    // Constant / immediate value.
    IR_OPERAND_TYPE_CONST,
    // Undefined value.
    IR_OPERAND_TYPE_UNDEF,
    // Pseudo-register.
    IR_OPERAND_TYPE_VAR,
    // Memory location.
    IR_OPERAND_TYPE_MEM,
    // Stack frame to be used as a struct parameter or return value.
    IR_OPERAND_TYPE_STRUCT,
    // A specific register.
    IR_OPERAND_TYPE_REG,
} ir_operand_type_t;

// Things for the offset of a memory operand to be relative to.
typedef enum __attribute__((packed)) {
    // Absolute (relative to 0).
    IR_MEMBASE_ABS,
    // Relative to a symbol.
    IR_MEMBASE_SYM,
    // Relative to a stack frame.
    IR_MEMBASE_FRAME,
    // Relative to a code block.
    IR_MEMBASE_CODE,
    // Relative to an IR variable's value.
    IR_MEMBASE_VAR,
    // Relative to a register's value.
    IR_MEMBASE_REG,
} ir_membase_t;

// Possible representations of a function argument.
typedef enum __attribute__((packed)) {
    // Passed in IR variable.
    IR_FUNCARG_TYPE_VAR,
    // Struct passed/copied into some stack frame.
    IR_FUNCARG_TYPE_STRUCT,
    // Ignored argument of primitive type.
    IR_FUNCARG_TYPE_IGNORED,
} ir_funcarg_type_t;

// Types of IR instruction return value.
typedef enum __attribute__((packed)) {
    // Return value stored in IR variable.
    IR_RETVAL_TYPE_VAR,
    // Return value stored in a register.
    IR_RETVAL_TYPE_REG,
    // Return value (from function call) stored in struct.
    IR_RETVAL_TYPE_STRUCT,
} ir_retval_type_t;

// Storage types of function return value.
typedef enum __attribute__((packed)) {
    // Function returns nothing (or "void").
    IR_FUNCRET_NONE,
    // Function returns a primitive type.
    IR_FUNCRET_PRIM,
    // Function returns a struct type.
    IR_FUNCRET_STRUCT,
} ir_funcret_type_t;

// IR stack frame.
typedef struct ir_frame      ir_frame_t;
// IR function argument.
typedef struct ir_funcarg    ir_funcarg_t;
// IR variable.
typedef struct ir_var        ir_var_t;
// IR constant.
typedef struct ir_const      ir_const_t;
// IR memory reference.
typedef struct ir_memref     ir_memref_t;
// IR instruction operand.
typedef struct ir_operand    ir_operand_t;
// IR combinator code block -> variable map.
typedef struct ir_combinator ir_combinator_t;
// IR instruction return value.
typedef struct ir_retval     ir_retval_t;
// IR instruction.
typedef struct ir_insn       ir_insn_t;
// IR code block.
typedef struct ir_code       ir_code_t;
// IR function return type.
typedef struct ir_funcret    ir_funcret_t;
// IR function.
typedef struct ir_func       ir_func_t;
// Machine register number.
typedef uint16_t             regno_t;

VEC_TYPE_DEF(vec_ir_operand_t, ir_operand_t);
VEC_TYPE_DEF(vec_ir_frame_t, ir_frame_t *);
VEC_TYPE_DEF(vec_ir_insn_t, ir_insn_t *);
VEC_TYPE_DEF(vec_ir_var_t, ir_var_t *);

// No register assigned.
#define REGNO_NONE UINT16_MAX

// IR frame is a call frame.
// Call frames are always at the bottom the the stack,
// and always relative to the stack pointer register.
#define IR_FRAME_FLAG_CALL_FRAME (1u << 0)
// IR frame has a fixed offset.
// Fixed-offset frames are used for parameters passed by stack;
// Their offset is determined by the backend.
#define IR_FRAME_FLAG_FIXED      (1u << 1)

// IR stack frame.
struct ir_frame {
    // Function's frames list node.
    dlist_node_t node;
    // Is one of this function's args and if so, which.
    ptrdiff_t    arg_index;
    // Instructions referencing this frame.
    set_t        ref_at;
    // Frame name.
    char        *name;
    // Parent function.
    ir_func_t   *func;
    // Frame alignment.
    uint64_t     align;
    // Frame size.
    uint64_t     size;
    // Offset from frame pointer (stack pointer on function entry).
    int64_t      offset;
    // Flags (e.g. is a call frame).
    uint32_t     flags;
    bool         visited;
};

// IR function argument.
struct ir_funcarg {
    ir_funcarg_type_t arg_type;
    ir_sign_t         sign;
    union {
        // Primitive argument.
        ir_var_t   *var;
        // Stack frame to store struct argument into.
        ir_frame_t *struct_frame;
        // Ignored primitive argument.
        ir_prim_t   ignored_prim;
    };
};

// IR variable.
struct ir_var {
    // Function's variables list node.
    dlist_node_t node;
    // Variable name.
    char        *name;
    // Parent function.
    ir_func_t   *func;
    // Variable type.
    ir_prim_t    prim_type;
    // Variable type pre-promotion; only relevant during codegen.
    ir_prim_t    orig_prim_type;
    // Whether this variable was visited; used by the optimizer.
    bool         visited;
    // Prevent spilling during regalloc.
    bool         no_spill;
    // Is one of this function's args and if so, which.
    ptrdiff_t    arg_index;
    // Instructions that assign this variable.
    set_t        assigned_at;
    // Instructions that read this variable.
    set_t        used_at;
    // For integer typed vars: possible range of the values in this variable (inclusive, unsigned).
    i128_t       range_minu, range_maxu;
    // For integer typed vars: possible range of the values in this variable (inclusive, signed).
    i128_t       range_mins, range_maxs;
};

// IR constant.
struct ir_const {
    // Constant type.
    ir_prim_t prim_type;
    // TODO: Poison
    union {
        // 32-bit float constant.
        float  constf32;
        // 64-bit float constant.
        double constf64;
        struct {
#ifndef __BYTE_ORDER
#error Cannot determine endianness
#elif __BYTE_ORDER == __LITTLE_ENDIAN
            // Low 64 bits of constant.
            uint64_t constl;
            // High 64 bits of constant.
            uint64_t consth;
#elif __BYTE_ORDER == __BIG_ENDIAN
            // High 64 bits of constant.
            uint64_t consth;
            // Low 64 bits of constant.
            uint64_t constl;
#else
#error Invalid endianness detected
#endif
        };
        // 128-bit constant.
        i128_t const128;
    };
};

#define IR_CONST_FALSE       ((ir_const_t){.prim_type = IR_PRIM_bool, .constl = 0})
#define IR_CONST_TRUE        ((ir_const_t){.prim_type = IR_PRIM_bool, .constl = 1})
#define IR_CONST_BOOL(value) ((ir_const_t){.prim_type = IR_PRIM_bool, .constl = (bool)(value)})

#define IR_CONST_U8(value)   ((ir_const_t){.prim_type = IR_PRIM_i8, .constl = (uint8_t)(value)})
#define IR_CONST_U16(value)  ((ir_const_t){.prim_type = IR_PRIM_i16, .constl = (uint16_t)(value)})
#define IR_CONST_U32(value)  ((ir_const_t){.prim_type = IR_PRIM_i32, .constl = (uint32_t)(value)})
#define IR_CONST_U64(value)  ((ir_const_t){.prim_type = IR_PRIM_i64, .constl = (uint64_t)(value)})
#define IR_CONST_U128(value) ((ir_const_t){.prim_type = IR_PRIM_i128, .const128 = (value)})

#define IR_CONST_S8(value)   ((ir_const_t){.prim_type = IR_PRIM_i8, .constl = (int8_t)(value)})
#define IR_CONST_S16(value)  ((ir_const_t){.prim_type = IR_PRIM_i16, .constl = (int16_t)(value)})
#define IR_CONST_S32(value)  ((ir_const_t){.prim_type = IR_PRIM_i32, .constl = (int32_t)(value)})
#define IR_CONST_S64(value)  ((ir_const_t){.prim_type = IR_PRIM_i64, .constl = (int64_t)(value)})
#define IR_CONST_S128(value) ((ir_const_t){.prim_type = IR_PRIM_i128, .const128 = (value)})

#define IR_CONST_F32(value) ((ir_const_t){.prim_type = IR_PRIM_f32, .constf32 = (float)(value)})
#define IR_CONST_F64(value) ((ir_const_t){.prim_type = IR_PRIM_f64, .constf64 = (double)(value)})

// IR memory reference.
struct ir_memref {
    // What the offset is relative to.
    ir_membase_t base_type;
    // What type of data to load.
    ir_prim_t    data_type;
    union {
        // Base address symbol.
        char       *base_sym;
        // Base address of stack frame.
        ir_frame_t *base_frame;
        // Base address of code block.
        ir_code_t  *base_code;
        // Base address IR variable.
        ir_var_t   *base_var;
        // Base address register.
        regno_t     base_regno;
    };
    // Offset from base.
    // TODO: Should this be 128-bit?
    int64_t offset;
};

// Absolute base address for `ir_memref_t` compound initializer.
#define IR_BADDR_ABS()        .base_type = IR_MEMBASE_ABS
// Symbol base address for `ir_memref_t` compound initializer.
#define IR_BADDR_SYM(sym)     .base_type = IR_MEMBASE_SYM, .base_sym = (sym)
// Stack frame base address for `ir_memref_t` compound initializer.
#define IR_BADDR_FRAME(frame) .base_type = IR_MEMBASE_FRAME, .base_frame = (frame)
// Code block base address for `ir_memref_t` compound initializer.
#define IR_BADDR_CODE(code)   .base_type = IR_MEMBASE_CODE, .base_code = (code)
// Variable base address for `ir_memref_t` compound initializer.
#define IR_BADDR_VAR(var)     .base_type = IR_MEMBASE_VAR, .base_var = (var)
// Register base address for `ir_memref_t` compound initializer.
#define IR_BADDR_REG(regno)   .base_type = IR_MEMBASE_REG, .base_regno = (regno)

// Create an `ir_memref_t` without offset.
#define IR_MEMREF(data_type_, ...) ((ir_memref_t){.data_type = (data_type_), __VA_ARGS__})


// IR instruction operand.
struct ir_operand {
    // What kind of operand this is.
    ir_operand_type_t type;
    // Sign-extension tag used for IR `call` instruction arguments.
    ir_sign_t         sign;
    union {
        // Constant / immediate value.
        ir_const_t  iconst;
        // Data type of this undefined.
        ir_prim_t   undef_type;
        // Variable / register.
        ir_var_t   *var;
        // Struct stack frame.
        ir_frame_t *struct_frame;
        // Memory location.
        ir_memref_t mem;
        // Register index.
        size_t      regno;
    };
};

// Get the data type of an IR operand.
static inline ir_prim_t ir_operand_prim(ir_operand_t oper) {
    switch (oper.type) {
        case IR_OPERAND_TYPE_CONST: return oper.iconst.prim_type;
        case IR_OPERAND_TYPE_UNDEF: return oper.undef_type;
        case IR_OPERAND_TYPE_VAR: return oper.var->prim_type;
        case IR_OPERAND_TYPE_MEM:
        case IR_OPERAND_TYPE_STRUCT: return oper.mem.data_type;
        case IR_OPERAND_TYPE_REG: return IR_N_PRIM;
    }
    UNREACHABLE();
}

// A constant operand.
#define IR_OPERAND_CONST(iconst_)                                                                                      \
    ((ir_operand_t){                                                                                                   \
        .type   = IR_OPERAND_TYPE_CONST,                                                                               \
        .sign   = IR_SIGN_AGNOSTIC,                                                                                    \
        .iconst = (iconst_),                                                                                           \
    })
// An undefined operand.
#define IR_OPERAND_UNDEF(undef_type_)                                                                                  \
    ((ir_operand_t){                                                                                                   \
        .type       = IR_OPERAND_TYPE_UNDEF,                                                                           \
        .sign       = IR_SIGN_AGNOSTIC,                                                                                \
        .undef_type = (undef_type_),                                                                                   \
    })
// A variable operand.
#define IR_OPERAND_VAR(var_)                                                                                           \
    ((ir_operand_t){                                                                                                   \
        .type = IR_OPERAND_TYPE_VAR,                                                                                   \
        .sign = IR_SIGN_AGNOSTIC,                                                                                      \
        .var  = (var_),                                                                                                \
    })
// A memory location operand.
#define IR_OPERAND_MEM(mem_)                                                                                           \
    ((ir_operand_t){                                                                                                   \
        .type = IR_OPERAND_TYPE_MEM,                                                                                   \
        .sign = IR_SIGN_AGNOSTIC,                                                                                      \
        .mem  = (mem_),                                                                                                \
    })
// A struct operand.
#define IR_OPERAND_STRUCT(frame_)                                                                                      \
    ((ir_operand_t){                                                                                                   \
        .type         = IR_OPERAND_TYPE_STRUCT,                                                                        \
        .sign         = IR_SIGN_AGNOSTIC,                                                                              \
        .struct_frame = (frame_),                                                                                      \
    })
// A register operand.
#define IR_OPERAND_REG(regno_)                                                                                         \
    ((ir_operand_t){                                                                                                   \
        .type  = IR_OPERAND_TYPE_REG,                                                                                  \
        .sign  = IR_SIGN_AGNOSTIC,                                                                                     \
        .regno = (regno_),                                                                                             \
    })

// Helper macro for performing an operation on all variables in an IR operand.
#define IR_FOR_OPERAND_VARS(operand, name, action)                                                                     \
    ({                                                                                                                 \
        if ((operand).type == IR_OPERAND_TYPE_VAR) {                                                                   \
            ir_var_t *name = (operand).var; /* NOLINT */                                                               \
            action;                                                                                                    \
            (operand).var = name; /* NOLINT */                                                                         \
        } else if ((operand).type == IR_OPERAND_TYPE_MEM) {                                                            \
            if ((operand).mem.base_type == IR_MEMBASE_VAR) {                                                           \
                ir_var_t *name = (operand).mem.base_var; /* NOLINT */                                                  \
                action;                                                                                                \
                (operand).mem.base_var = name; /* NOLINT */                                                            \
            }                                                                                                          \
        }                                                                                                              \
    })

// Helper macro for performing an operation on all registers in an IR operand.
#define IR_FOR_OPERAND_REGS(operand, name, action)                                                                     \
    ({                                                                                                                 \
        if ((operand).type == IR_OPERAND_TYPE_REG) {                                                                   \
            regno_t name = (operand).regno;                                                                            \
            action;                                                                                                    \
            (operand).regno = name;                                                                                    \
        } else if ((operand).type == IR_OPERAND_TYPE_MEM) {                                                            \
            if ((operand).mem.base_type == IR_MEMBASE_REG) {                                                           \
                regno_t name = (operand).mem.base_regno;                                                               \
                action;                                                                                                \
                (operand).mem.base_regno = name;                                                                       \
            }                                                                                                          \
        }                                                                                                              \
    })

// IR combinator code block -> variable map.
struct ir_combinator {
    // Predecessor code block.
    ir_code_t   *pred;
    // Variable or constant to bind.
    ir_operand_t bind;
};

// IR instruction return value.
struct ir_retval {
    ir_retval_type_t type;
    union {
        ir_var_t   *dest_var;
        ir_frame_t *dest_struct;
        regno_t     dest_regno;
    };
};

#define IR_RETVAL_VAR(dest_var_)       ((ir_retval_t){.type = IR_RETVAL_TYPE_VAR, .dest_var = (dest_var_)})
#define IR_RETVAL_REG(dest_regno_)     ((ir_retval_t){.type = IR_RETVAL_TYPE_REG, .dest_regno = (dest_regno_)})
#define IR_RETVAL_STRUCT(dest_struct_) ((ir_retval_t){.type = IR_RETVAL_TYPE_STRUCT, .dest_struct = (dest_struct_)})

// Modifies the flags register.
// Prevents reordering across calls or instructions that also have this flag set.
#define IR_INSN_FLAG_SETS_FLAG_REG (1 << 0)
// Volatile memory access.
// May not be re-ordered across calls or instructions that also have this flag set.
#define IR_INSN_FLAG_VOLATILE      (1 << 1)
// May not be re-ordered.
#define IR_INSN_FLAG_NOREORDER     (1 << 2)
// Function call or memory access with side-effects (writes to non-stack memory).
// May be re-ordered unless specified otherwise.
#define IR_INSN_FLAG_SIDE_EFFECTS  (1 << 3)
// Impure function call (reads global state).
// Prevents re-ordering or combination with identical calls.
#define IR_INSN_FLAG_IMPURE        (1 << 4)
// Is a 1:1 register-register copy that can be eliminated if dest==src.
// Used to optimize out redundant copies after register selection.
#define IR_INSN_FLAG_RR_COPY       (1 << 5)
// This instruction is part of a sequence that clamps the destination back in range;
// do not clamp the input variable just for this instruction.
#define IR_INSN_FLAG_CLAMPING      (1 << 6)
// Specifies that the clamping done was a sign-extension.
// Must imply IR_INSN_FLAG_CLAMPING.
#define IR_INSN_FLAG_SIGNEXT       (1 << 7)
// Specifies that the clamping done was a zero-extension.
// Must imply IR_INSN_FLAG_CLAMPING.
#define IR_INSN_FLAG_ZEROEXT       (1 << 8)

// IR instruction.
struct ir_insn {
    // Code block's instruction list node.
    dlist_node_t   node;
    // Parent code block.
    ir_code_t     *code;
    // Instruction flags (e.g. side effects).
    uint32_t       flags;
    // Distinguishes between the types of instruction.
    ir_insn_type_t type;
    union {
        // Computation operator.
        ir_op1_type_t op1;
        // Computation operator.
        ir_op2_type_t op2;
    };
    // Number of return values.
    size_t       returns_len;
    // Return values.
    ir_retval_t *returns;
    union {
        struct {
            // Number of operands.
            size_t        operands_len;
            // Operands.
            ir_operand_t *operands;
        };
        struct {
            // Number of combinator sources.
            size_t           combinators_len;
            // Combinator sources.
            ir_combinator_t *combinators;
        };
    };
    // Machine instruction prototye.
    insn_proto_t const *prototype;
};

// IR code block.
struct ir_code {
    // Function's code list node.
    dlist_node_t node;
    // Set of successors.
    set_t        succ;
    // Set of predecessors.
    set_t        pred;
    // Code block name.
    char        *name;
    // Parent function.
    ir_func_t   *func;
    // Instructions in program order.
    dlist_t      insns;
    // Whether this node was visited by the depth-first search.
    // Used while converting into SSA form.
    bool         visited;
    // Node index in depth-first search tree.
    // Used while converting into SSA form.
    size_t       dfs_index;
};

// IR function return type.
struct ir_funcret {
    ir_funcret_type_t type;
    union {
        struct {
            ir_prim_t prim_type;
            ir_sign_t sign;
        };
        struct {
            uint64_t size, align;
        } struct_type;
    };
};

// IR function.
struct ir_func {
    // Function name.
    char         *name;
    // Type of the function's return value.
    ir_funcret_t  rettype;
    // Number of arguments.
    size_t        args_len;
    // Implicit out parameter pointer.
    ir_var_t     *retval_ptr;
    // Stack frame used to pass arguments to callee functions.
    ir_frame_t   *call_frame;
    // Stack frame containing arguments passed to this function, the link address and return address.
    // The size and offset of this frame determine the initial offset of normal stack frames.
    ir_frame_t   *link_frame;
    // Function arguments.
    ir_funcarg_t *args;
    // Function entrypoint.
    ir_code_t    *entry;
    // Unordered list of code blocks.
    dlist_t       code_list;
    // Unordered list of variables.
    dlist_t       vars_list;
    // Unordered list of stack frames.
    dlist_t       frames_list;
    // Name counters for code blocks.
    size_t        code_name_ctr;
    // Name counters for stack frames.
    size_t        frame_name_ctr;
    // Name counters for variables.
    size_t        var_name_ctr;
    // Map from name to code blocks.
    map_t         code_by_name;
    // Map from name to variables.
    map_t         var_by_name;
    // Map from name to frames.
    map_t         frame_by_name;
    // Number that will be used for the next variable.
    size_t        var_next_id;
    // Number that will be used for the next stack frame.
    size_t        frame_next_id;
    // Number that will be used for the next code block.
    size_t        code_next_id;
    // Total size of the stack allocated for this function.
    uint64_t      stack_footprint;
    // Enforce the SSA form.
    uint32_t      enforce_ssa      : 1;
    // Enforce comparison insn returns bool.
    uint32_t      enforce_cmp_bool : 1;
    // Function will use a frame pointer.
    // Always true if there are any `alloca` in the function.
    uint32_t      use_frame_ptr    : 1;
    // Is a leaf function; does not call any other functions, even implicitly.
    uint32_t      is_leaf          : 1;
    // Funcion may call `alloca`.
    uint32_t      uses_alloca      : 1;
};

// Byte size per primitive type.
extern uint8_t const     ir_prim_sizes[] __attribute__((deprecated("Use ir_prim_size()")));
// Names used in the serialized representation for `ir_prim_t`.
extern char const *const ir_prim_name[];
// Names used in the serialized representation for `ir_op2_type_t`.
extern char const *const ir_op2_names[];
// Names used in the serialized representation for `ir_op1_type_t`.
extern char const *const ir_op1_names[];
// Names used in the serialized representation for `ir_flow_type_t`.
extern char const *const ir_flow_names[];

// Convert an IR constant into bytes.
// Assumes the caller allocates enough space.
void       ir_const_to_blob(ir_const_t iconst, uint8_t *blob, bool big_endian);
// Convert an IR constant from bytes.
// Assumes the caller guarantees the correctness of `blob`.
ir_const_t ir_const_from_blob(ir_prim_t prim, uint8_t const *blob, bool big_endian);
