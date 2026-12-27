
// SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

// There are known issues with the implementation of the RISC-V floating-point ABIs:
// See https://github.com/robotman2412/lily-cc/issues/1

#include "backend.h"
#include "bitops.h"
#include "ir.h"
#include "ir_types.h"
#include "rv_backend.h"
#include "rv_instructions.h"
#include "unreachable.h"

#include <rv_abi.h>
#include <stddef.h>
#include <stdint.h>



// ABI expansion happens after leaf detection and may already have populated argument registers.
// Keep these copies inline so they cannot clobber the registers with a nested call.
static ir_insn_t *
    rv_abi_copy(backend_profile_t *profile, ir_insnloc_t loc, ir_memref_t dest, ir_memref_t src, ir_frame_t *frame) {
    ir_prim_t ptr_prim = IR_PRIM_i8 + (profile->ptr_bits - LILY_8_BITS);
    ir_prim_t width    = IR_PRIM_i8 + lilycc_ctz64(frame->align);
    if (width > ptr_prim) {
        width = ptr_prim;
    }
    return ir_gen_memcpy(loc, dest, src, frame->size, width, ptr_prim, false, profile->is_big_endian);
}

// Helper function the stores a struct from registers.
static ir_insn_t *rv_reg_to_struct(
    ir_insnloc_t loc, backend_profile_t *profile, ir_operand_t value, ir_frame_t *frame, int64_t offset, int64_t size
) {
    rv_profile_t   *rv_profile = (void *)profile;
    // clang-format off
    bool rv64;
    switch (rv_profile->abi) {
        case RV_ABI_ILP32:
        case RV_ABI_ILP32E:
        case RV_ABI_ILP32F:
        case RV_ABI_ILP32D:  rv64 = false; break;
        case RV_ABI_LP64:
        case RV_ABI_LP64F:
        case RV_ABI_LP64D:   rv64 = true;  break;
    }
    // clang-format on
    uint64_t const  ptr_size   = rv64 ? 8 : 4;
    ir_prim_t const ptr_prim   = rv64 ? IR_PRIM_i64 : IR_PRIM_i32;

    ir_insn_t *new_node;
    for (int64_t offset2 = 0; offset2 < size;) {
        int copy_max_exp = lilycc_ctz32(frame->align);
        if (copy_max_exp > lilycc_ctz32(size - offset2)) {
            copy_max_exp = lilycc_ctz32(size - offset2);
        }
        if (copy_max_exp > lilycc_ctz32(ptr_size)) {
            copy_max_exp = lilycc_ctz32(ptr_size);
        }

        ir_prim_t copy_prim = copy_max_exp + IR_PRIM_i8;
        ir_var_t *shr       = ir_var_create(ir_insnloc_code(loc)->func, ptr_prim, NULL);
        loc                 = IR_AFTER_INSN(ir_add_expr2(
            loc,
            IR_RETVAL_VAR(shr),
            IR_OP2_shru,
            value,
            IR_OPERAND_CONST(((ir_const_t){.prim_type = ptr_prim, .constl = offset2 * 8}))
        ));
        ir_var_t *mov       = ir_var_create(ir_insnloc_code(loc)->func, copy_prim, NULL);
        loc                 = IR_AFTER_INSN(ir_add_expr1(loc, IR_RETVAL_VAR(mov), IR_OP1_zeroext, IR_OPERAND_VAR(shr)));
        new_node            = ir_add_store(
            loc,
            IR_OPERAND_VAR(mov),
            IR_MEMREF(copy_prim, IR_BADDR_FRAME(frame), .offset = offset + offset2)
        );
        loc = IR_AFTER_INSN(new_node);

        offset2 += 1 << copy_max_exp;
    }

    return new_node;
}

// Helper type that stores the current state for the calling convention.
typedef struct {
    // Amount of available argument GPRs.
    unsigned const gpr_avl;
    // Amount of available argument FPRs.
    unsigned const fpr_avl;
    // Location where next instruction shall be emitted.
    ir_insnloc_t   loc;
    // Call frame, if needed.
    ir_frame_t    *call_frame;
    // Amount of bytes so far used on stack parameters.
    uint64_t       link_frame_offset;
    // Amount of integer registers used.
    unsigned       gpr_args;
    // Amount of float registers used.
    unsigned       fpr_args;
} rv_ccstate_t;

// Expand the ABI for a specific return instruction.
ir_insn_t *rv_xabi_return(backend_profile_t *profile, ir_insn_t *ret_insn) {
    rv_profile_t const *rv_profile = (void *)profile;
    if (ret_insn->operands_len == 0) {
        // No need to consider how to return nothing.
        goto replace;
    }

    // clang-format off
    bool rv64, f32, f64;
    switch (rv_profile->abi) {
        case RV_ABI_ILP32:
        case RV_ABI_ILP32E: rv64 = false; f32 = false; f64 = false; break;
        case RV_ABI_ILP32F: rv64 = false; f32 = true;  f64 = false; break;
        case RV_ABI_ILP32D: rv64 = false; f32 = true;  f64 = true;  break;
        case RV_ABI_LP64:   rv64 = true;  f32 = false; f64 = false; break;
        case RV_ABI_LP64F:  rv64 = true;  f32 = true;  f64 = false; break;
        case RV_ABI_LP64D:  rv64 = true;  f32 = true;  f64 = true;  break;
    }
    // clang-format on
    uint64_t const ptr_size = rv64 ? 8 : 4;

    bool      retval_outparam = ret_insn->operands_len && ret_insn->operands[0].type == IR_OPERAND_TYPE_STRUCT
                                && ret_insn->operands[0].struct_frame->size > 2 * ptr_size;
    uint64_t  ret_size;
    ir_prim_t retval_prim;
    if (retval_outparam) {
        // Implicit out-parameter.
        retval_prim = IR_N_PRIM;
        ret_size    = ret_insn->operands[0].struct_frame->size;
    } else if (ret_insn->operands_len) {
        retval_prim = ir_operand_prim(ret_insn->operands[0]);
        ret_size    = ir_prim_size(retval_prim);
    } else {
        retval_prim = IR_N_PRIM;
        ret_size    = 0;
    }
    bool is_float_ret = (f32 && retval_prim == IR_PRIM_f32) || (f64 && retval_prim == IR_PRIM_f64);
    bool is_int_ret   = ret_size && ret_size <= 2 * ptr_size;

    if (retval_outparam) {
        rv_abi_copy(
            profile,
            IR_BEFORE_INSN(ret_insn),
            IR_MEMREF(IR_N_PRIM, IR_BADDR_VAR(ret_insn->code->func->retval_ptr)),
            IR_MEMREF(IR_N_PRIM, IR_BADDR_FRAME(ret_insn->operands[0].struct_frame)),
            ret_insn->operands[0].struct_frame
        );
    } else if (is_float_ret) {
        ir_add_expr1(IR_BEFORE_INSN(ret_insn), IR_RETVAL_REG(RV_REG_FA(0)), IR_OP1_mov, ret_insn->operands[0]);
    } else if (is_int_ret) {
        if (ret_insn->operands[0].type == IR_OPERAND_TYPE_STRUCT) {
            ir_add_load(
                IR_BEFORE_INSN(ret_insn),
                IR_RETVAL_REG(RV_REG_A(0)),
                IR_MEMREF(IR_N_PRIM, IR_BADDR_FRAME(ret_insn->operands[0].struct_frame), .offset = 0)
            );
            if (ret_size > ptr_size) {
                ir_add_load(
                    IR_BEFORE_INSN(ret_insn),
                    IR_RETVAL_REG(RV_REG_A(1)),
                    IR_MEMREF(IR_N_PRIM, IR_BADDR_FRAME(ret_insn->operands[0].struct_frame), .offset = ptr_size)
                );
            }
        } else {
            ir_add_expr1(IR_BEFORE_INSN(ret_insn), IR_RETVAL_REG(RV_REG_A(0)), IR_OP1_mov, ret_insn->operands[0]);
        }
    } else {
        UNREACHABLE();
    }

replace:;
    ir_add_epilogue(IR_BEFORE_INSN(ret_insn));
    // ret
    ir_insn_t *mach = ir_add_mach_insn(IR_BEFORE_INSN(ret_insn), false, (ir_retval_t){}, &rv_insn_ret, 0, NULL);
    ir_insn_delete(ret_insn);
    return mach;
}

// Helper that allocates bytes on the call frame.
static void
    rv_alloc_call_frame(backend_profile_t *profile, ir_func_t *func, rv_ccstate_t *cc, uint64_t align, uint64_t size) {
    rv_profile_t  *rv_profile = (void *)profile;
    // clang-format off
    bool rv64;
    switch (rv_profile->abi) {
        case RV_ABI_ILP32:
        case RV_ABI_ILP32E:
        case RV_ABI_ILP32F:
        case RV_ABI_ILP32D: rv64 = false; break;
        case RV_ABI_LP64:
        case RV_ABI_LP64F:
        case RV_ABI_LP64D:  rv64 = true;  break;
    }
    // clang-format on
    uint64_t const ptr_size   = rv64 ? 8 : 4;

    if (align > 16) {
        // Maximum alignment of items on the stack for RISC-V.
        align = 16;
    } else if (align < ptr_size) {
        // Minimum alignment of items on the stack for RISC-V.
        align = ptr_size;
    }
    if (size & (align - 1)) {
        // Round up the size to the alignment.
        size = (size & ~(align - 1)) + align;
    }

    if (!cc->call_frame) {
        cc->call_frame         = ir_frame_create(func, size, 16, NULL);
        cc->call_frame->flags |= IR_FRAME_FLAG_CALL_FRAME;
        return;
    }

    if (cc->call_frame->size & (align - 1)) {
        cc->call_frame->size = (cc->call_frame->size & ~(align - 1)) + align;
    }
    cc->link_frame_offset  = cc->call_frame->size;
    cc->call_frame->size  += size;
}

// Function call ABI: Integer parameters.
static void rv_xabi_call_int(
    backend_profile_t *profile, ir_func_t *func, rv_ccstate_t *cc, ir_prim_t prim, ir_operand_t value
) {
    if (cc->gpr_args >= cc->gpr_avl) {
        // Passed on the stack.
        uint64_t size = ir_prim_size(prim);
        rv_alloc_call_frame(profile, func, cc, size, size);
        cc->loc = IR_AFTER_INSN(ir_add_store(
            cc->loc,
            value,
            IR_MEMREF(ir_operand_prim(value), IR_BADDR_FRAME(cc->call_frame), .offset = cc->link_frame_offset)
        ));

    } else {
        // Passed in an integer register.
        size_t regno = 10 + cc->gpr_args;
        cc->gpr_args++;
        cc->loc = IR_AFTER_INSN(ir_add_expr1(cc->loc, IR_RETVAL_REG(regno), IR_OP1_bitcast, value));
    }
}

// Function call ABI: Struct parameters.
static void rv_xabi_call_struct(backend_profile_t *profile, ir_func_t *func, rv_ccstate_t *cc, ir_frame_t *src_frame) {
    rv_profile_t   *rv_profile = (void *)profile;
    // clang-format off
    bool rv64;
    switch (rv_profile->abi) {
        case RV_ABI_ILP32:
        case RV_ABI_ILP32E:
        case RV_ABI_ILP32F:
        case RV_ABI_ILP32D: rv64 = false; break;
        case RV_ABI_LP64:
        case RV_ABI_LP64F:
        case RV_ABI_LP64D:  rv64 = true;  break;
    }
    // clang-format on
    uint64_t const  ptr_size   = rv64 ? 8 : 4;
    ir_prim_t const ptr_prim   = rv64 ? IR_PRIM_i64 : IR_PRIM_i32;

    if (src_frame->size == 0) {
        // Zero-sized argument ignored.
    } else if (src_frame->size <= ptr_size) {
        // Struct fits in one GPR.
        if (src_frame->size < ptr_size) {
            // Just round these up for convenience.
            src_frame->size  = ptr_size;
            src_frame->align = ptr_size;
        }
        ir_var_t *tmp = ir_var_create(func, ptr_prim, NULL);
        cc->loc
            = IR_AFTER_INSN(ir_add_load(cc->loc, IR_RETVAL_VAR(tmp), IR_MEMREF(ptr_prim, IR_BADDR_FRAME(src_frame))));
        rv_xabi_call_int(profile, func, cc, ptr_prim, IR_OPERAND_VAR(tmp));

    } else if (src_frame->size <= 2 * ptr_size) {
        // Struct fits within two GPRs.
        if (src_frame->size < 2 * ptr_size) {
            // Just round these up for convenience.
            src_frame->size  = 2 * ptr_size;
            src_frame->align = ptr_size;
        }
        ir_var_t *tmp0 = ir_var_create(func, ptr_prim, NULL);
        ir_var_t *tmp1 = ir_var_create(func, ptr_prim, NULL);
        cc->loc
            = IR_AFTER_INSN(ir_add_load(cc->loc, IR_RETVAL_VAR(tmp0), IR_MEMREF(ptr_prim, IR_BADDR_FRAME(src_frame))));
        cc->loc = IR_AFTER_INSN(ir_add_load(
            cc->loc,
            IR_RETVAL_VAR(tmp1),
            IR_MEMREF(ptr_prim, IR_BADDR_FRAME(src_frame), .offset = (int64_t)ptr_size)
        ));
        rv_xabi_call_int(profile, func, cc, ptr_prim, IR_OPERAND_VAR(tmp0));
        rv_xabi_call_int(profile, func, cc, ptr_prim, IR_OPERAND_VAR(tmp1));

    } else {
        // Struct passed by reference.
        ir_frame_t *copy = ir_frame_create(func, src_frame->size, src_frame->align, NULL);
        ir_memref_t dest = IR_MEMREF(IR_N_PRIM, IR_BADDR_FRAME(copy));
        ir_memref_t src  = IR_MEMREF(IR_N_PRIM, IR_BADDR_FRAME(src_frame));
        cc->loc          = IR_AFTER_INSN(rv_abi_copy(profile, cc->loc, dest, src, src_frame));
        ir_operand_t ptr = ir_gen_address(&cc->loc, dest, ptr_prim);
        rv_xabi_call_int(profile, func, cc, ptr_prim, ptr);
    }
}

// Function call ABI: Float parameters.
static void rv_xabi_call_float(
    backend_profile_t *profile, ir_func_t *func, rv_ccstate_t *cc, ir_prim_t prim, ir_operand_t value
) {
    if (cc->fpr_args >= cc->fpr_avl) {
        rv_xabi_call_int(profile, func, cc, prim, value);
        return;
    }

    size_t regno = 32 + 10 + cc->fpr_args;
    cc->fpr_args++;
    cc->loc = IR_AFTER_INSN(ir_add_expr1(cc->loc, IR_RETVAL_REG(regno), IR_OP1_bitcast, value));
}

// Expand the ABI for a specific call instruction.
ir_insn_t *rv_xabi_call(backend_profile_t *profile, ir_insn_t *call_insn) {
    rv_profile_t   *rv_profile = (void *)profile;
    // clang-format off
    bool rve, rv64, f32, f64;
    switch (rv_profile->abi) {
        case RV_ABI_ILP32:  rve = false; rv64 = false; f32 = false; f64 = false; break;
        case RV_ABI_ILP32E: rve = true;  rv64 = false; f32 = false; f64 = false; break;
        case RV_ABI_ILP32F: rve = false; rv64 = false; f32 = true;  f64 = false; break;
        case RV_ABI_ILP32D: rve = false; rv64 = false; f32 = true;  f64 = true;  break;
        case RV_ABI_LP64:   rve = false; rv64 = true;  f32 = false; f64 = false; break;
        case RV_ABI_LP64F:  rve = false; rv64 = true;  f32 = true;  f64 = false; break;
        case RV_ABI_LP64D:  rve = false; rv64 = true;  f32 = true;  f64 = true;  break;
    }
    // clang-format on
    uint64_t const  ptr_size   = rv64 ? 8 : 4;
    ir_prim_t const ptr_prim   = rv64 ? IR_PRIM_i64 : IR_PRIM_i32;
    uint64_t const  fpr_size   = f64 ? 8 : 4;

    rv_ccstate_t cc = {
        .gpr_avl           = rve ? 6 : 8,
        .fpr_avl           = 8,
        // Other isel and ABI functions use before but after is more convenient here.
        // It's functionally equivalent because the call instruction will be deleted anyway.
        .loc               = IR_AFTER_INSN(call_insn),
        .gpr_args          = 0,
        .fpr_args          = 0,
        .call_frame        = NULL,
        .link_frame_offset = 0,
    };

    bool      retval_outparam = call_insn->returns_len && call_insn->returns[0].type == IR_RETVAL_TYPE_STRUCT
                                && call_insn->returns[0].dest_struct->size > 2 * ptr_size;
    uint64_t  ret_size;
    ir_prim_t retval_prim;
    if (retval_outparam) {
        // Implicit out-parameter.
        retval_prim   = IR_N_PRIM;
        ret_size      = call_insn->returns[0].dest_struct->size;
        ir_var_t *ptr = ir_var_create(call_insn->code->func, ptr_prim, NULL);
        cc.loc = IR_AFTER_INSN(ir_add_lea_stack(cc.loc, IR_RETVAL_VAR(ptr), call_insn->returns[0].dest_struct, 0));
        rv_xabi_call_int(profile, call_insn->code->func, &cc, ptr_prim, IR_OPERAND_VAR(ptr));
    } else if (call_insn->returns_len) {
        retval_prim = call_insn->returns[0].dest_var->prim_type;
        ret_size    = ir_prim_size(retval_prim);
    } else {
        retval_prim = IR_N_PRIM;
        ret_size    = 0;
    }
    bool is_float_ret = (f32 && retval_prim == IR_PRIM_f32) || (f64 && retval_prim == IR_PRIM_f64);
    bool is_int_ret   = ret_size && ret_size <= 2 * ptr_size;

    for (size_t i = 1; i < call_insn->operands_len; i++) {
        ir_operand_t const *oper = &call_insn->operands[i];
        ir_prim_t           prim = ir_operand_prim(*oper);
        if (oper->type == IR_OPERAND_TYPE_STRUCT) {
            rv_xabi_call_struct(profile, call_insn->code->func, &cc, oper->struct_frame);
        } else if ((prim == IR_PRIM_f32 && f32) || (prim == IR_PRIM_f64 && f64)) {
            rv_xabi_call_float(profile, call_insn->code->func, &cc, prim, *oper);
        } else {
            rv_xabi_call_int(profile, call_insn->code->func, &cc, prim, *oper);
        }
    }

    // Register clobbers.
    {
        // Return value registers.
        if (is_int_ret && ret_size <= ptr_size) {
            // a0 used to return a value.
            cc.loc = IR_AFTER_INSN(ir_add_clobber_va(cc.loc, 1, IR_RETVAL_REG(RV_REG_A(1))));
        } else if (is_int_ret && ret_size <= 2 * ptr_size) {
            // a0 and a1 used to return a value.
            // No clobbers for a0 nor a1.
        } else {
            // No output registers.
            cc.loc
                = IR_AFTER_INSN(ir_add_clobber_va(cc.loc, 2, IR_RETVAL_REG(RV_REG_A(0)), IR_RETVAL_REG(RV_REG_A(1))));
        }
        if (is_float_ret && ret_size <= fpr_size) {
            // fa0 used to return a value.
            cc.loc = IR_AFTER_INSN(ir_add_clobber_va(cc.loc, 1, IR_RETVAL_REG(RV_REG_FA(1))));
        } else if (is_float_ret && ret_size <= 2 * fpr_size) {
            // fa0 and fa1 used to return a value.
            // No clobbers for fa0 nor fa1.
        } else {
            // No output registers.
            cc.loc
                = IR_AFTER_INSN(ir_add_clobber_va(cc.loc, 2, IR_RETVAL_REG(RV_REG_FA(0)), IR_RETVAL_REG(RV_REG_FA(1))));
        }

#define c    ,
#define f(x) IR_RETVAL_REG(RV_GPR_OFFSET + (x))

        // Integer temporary registers.
        if (rve && rv_profile->is_rve) {
            cc.loc = IR_AFTER_INSN(ir_add_clobber_va(
                cc.loc,
                4 + 3,
                RV_RVE_NONRET_A_REGS(f, c), // a2-a5
                RV_RVE_T_REGS(f, c)         // t0-t2
            ));
        } else if (rve) {
            cc.loc = IR_AFTER_INSN(ir_add_clobber_va(
                cc.loc,
                6 + 7 + 10,
                RV_NONRET_A_REGS(f, c), // a2-a7
                RV_ALL_T_REGS(f, c),    // t0-t6
                RV_NONRVE_S_REGS(f, c)  // s2-s11
            ));
        } else {
            cc.loc = IR_AFTER_INSN(ir_add_clobber_va(
                cc.loc,
                6 + 7,
                RV_NONRET_A_REGS(f, c), // a2-a7
                RV_ALL_T_REGS(f, c)     // t0-t6
            ));
        }

#undef f
#define f(x) IR_RETVAL_REG(RV_FPR_OFFSET + (x))

        // Float temporary registers.
        if (f32 || f64) {
            cc.loc = IR_AFTER_INSN(ir_add_clobber_va(
                cc.loc,
                6 + 7,
                RV_NONRET_FA_REGS(f, c), // fa2-fa7
                RV_ALL_FT_REGS(f, c)     // ft0-ft6
            ));
        } else if (rv_profile->ext_enabled[RV_EXT_F]) {
            cc.loc = IR_AFTER_INSN(ir_add_clobber_va(cc.loc, 32, RV_ALL_FPRS(f, c)));
        }

#undef f
#undef c
    }

    // Select actual call type.
    insn_proto_t const *proto;
    ir_operand_t        call_dest = call_insn->operands[0];
    if (call_dest.mem.base_type == IR_MEMBASE_REG || call_dest.mem.base_type == IR_MEMBASE_VAR) {
        proto = &rv_insn_jalr;
    } else {
        proto = &rv_insn_call;
    }
    ir_insn_t *new_node = ir_add_mach_insn(cc.loc, false, (ir_retval_t){}, proto, 1, (ir_operand_t const[]){call_dest});
    new_node->flags |= IR_INSN_FLAG_NOREORDER;
    cc.loc           = IR_AFTER_INSN(new_node);

    if (cc.call_frame) {
        // Note: This callframe_enter ends up before any of the previously emitted instructions!
        ir_add_callframe_enter(IR_AFTER_INSN(call_insn), cc.call_frame);
        new_node = ir_add_callframe_exit(cc.loc, cc.call_frame);
        cc.loc   = IR_AFTER_INSN(new_node);
    }

    if (is_float_ret || (is_int_ret && !retval_outparam)) {
        new_node = ir_add_expr1(cc.loc, call_insn->returns[0], IR_OP1_bitcast, IR_OPERAND_REG(RV_REG_FA(0)));
        cc.loc   = IR_AFTER_INSN(new_node);
    } else if (call_insn->returns_len == 1 && call_insn->returns[0].type == IR_RETVAL_TYPE_STRUCT && !retval_outparam) {
        uint64_t tmp = ret_size;
        if (tmp > ptr_size) {
            tmp = ptr_size;
        }
        new_node = rv_reg_to_struct(
            cc.loc,
            profile,
            IR_OPERAND_REG(RV_REG_A(0)),
            call_insn->returns[0].dest_struct,
            0,
            (int64_t)tmp
        );
        if (ret_size > ptr_size) {
            new_node = rv_reg_to_struct(
                cc.loc,
                profile,
                IR_OPERAND_REG(RV_REG_A(1)),
                call_insn->returns[0].dest_struct,
                (int64_t)ptr_size,
                (int64_t)(ret_size - ptr_size)
            );
        }
    }

    ir_insn_delete(call_insn);

    return new_node;
}

// Entrypoint ABI: Integer parameters.
static void rv_xabi_entry_int(
    backend_profile_t *profile, ir_func_t *func, rv_ccstate_t *cc, ir_prim_t prim, ir_var_t *dest_reg_opt
) {
    rv_profile_t  *rv_profile = (void *)profile;
    // clang-format off
    bool rv64;
    switch (rv_profile->abi) {
        case RV_ABI_ILP32:
        case RV_ABI_ILP32E:
        case RV_ABI_ILP32F:
        case RV_ABI_ILP32D: rv64 = false; break;
        case RV_ABI_LP64:
        case RV_ABI_LP64F:
        case RV_ABI_LP64D:  rv64 = true;  break;
    }
    // clang-format on
    uint64_t const ptr_size   = rv64 ? 8 : 4;

    if (cc->gpr_args >= cc->gpr_avl) {
        // Passed on the stack.
        if (dest_reg_opt) {
            ir_frame_t *frame  = ir_frame_create(func, ptr_size, ptr_size, NULL);
            frame->flags      |= IR_FRAME_FLAG_FIXED;
            frame->offset      = -(int64_t)cc->link_frame_offset;
            cc->loc            = IR_AFTER_INSN(
                ir_add_load(cc->loc, IR_RETVAL_VAR(dest_reg_opt), IR_MEMREF(prim, IR_BADDR_FRAME(frame), .offset = 0))
            );
        }
        cc->link_frame_offset += ptr_size;

    } else {
        // Passed in an integer register.
        size_t regno = 10 + cc->gpr_args;
        if (dest_reg_opt) {
            cc->loc = IR_AFTER_INSN(
                ir_add_expr1(cc->loc, IR_RETVAL_VAR(dest_reg_opt), IR_OP1_bitcast, IR_OPERAND_REG(regno))
            );
        }
        cc->gpr_args++;
    }
}

// Entrypoint ABI: Struct parameters.
static void
    rv_xabi_entry_struct(backend_profile_t *profile, ir_func_t *func, rv_ccstate_t *cc, ir_frame_t *dest_frame) {
    rv_profile_t   *rv_profile = (void *)profile;
    // clang-format off
    bool rv64;
    switch (rv_profile->abi) {
        case RV_ABI_ILP32:
        case RV_ABI_ILP32E:
        case RV_ABI_ILP32F:
        case RV_ABI_ILP32D: rv64 = false; break;
        case RV_ABI_LP64:
        case RV_ABI_LP64F:
        case RV_ABI_LP64D:  rv64 = true;  break;
    }
    // clang-format on
    uint64_t const  ptr_size   = rv64 ? 8 : 4;
    ir_prim_t const ptr_prim   = rv64 ? IR_PRIM_i64 : IR_PRIM_i32;

    if (dest_frame->size == 0) {
        // Zero-sized argument ignored.
    } else if (dest_frame->size <= ptr_size) {
        // Struct fits in one GPR.
        if (dest_frame->size < ptr_size) {
            // Just round these up for convenience.
            dest_frame->size  = ptr_size;
            dest_frame->align = ptr_size;
        }
        ir_var_t *tmp = ir_var_create(func, ptr_prim, NULL);
        rv_xabi_entry_int(profile, func, cc, ptr_prim, tmp);
        cc->loc = IR_AFTER_INSN(
            ir_add_store(cc->loc, IR_OPERAND_VAR(tmp), IR_MEMREF(ptr_prim, IR_BADDR_FRAME(dest_frame)))
        );

    } else if (dest_frame->size <= 2 * ptr_size) {
        // Struct fits within two GPRs.
        if (dest_frame->size < 2 * ptr_size) {
            // Just round these up for convenience.
            dest_frame->size  = 2 * ptr_size;
            dest_frame->align = ptr_size;
        }
        ir_var_t *tmp0 = ir_var_create(func, ptr_prim, NULL);
        ir_var_t *tmp1 = ir_var_create(func, ptr_prim, NULL);
        rv_xabi_entry_int(profile, func, cc, ptr_prim, tmp0);
        rv_xabi_entry_int(profile, func, cc, ptr_prim, tmp1);
        cc->loc = IR_AFTER_INSN(
            ir_add_store(cc->loc, IR_OPERAND_VAR(tmp0), IR_MEMREF(ptr_prim, IR_BADDR_FRAME(dest_frame)))
        );
        cc->loc = IR_AFTER_INSN(ir_add_store(
            cc->loc,
            IR_OPERAND_VAR(tmp1),
            IR_MEMREF(ptr_prim, IR_BADDR_FRAME(dest_frame), .offset = (int64_t)ptr_size)
        ));

    } else {
        // Struct passed by reference.
        ir_var_t *ptr = ir_var_create(func, ptr_prim, NULL);
        rv_xabi_entry_int(profile, func, cc, ptr_prim, ptr);
        cc->loc = IR_AFTER_INSN(rv_abi_copy(
            profile,
            cc->loc,
            IR_MEMREF(IR_N_PRIM, IR_BADDR_FRAME(dest_frame)),
            IR_MEMREF(IR_N_PRIM, IR_BADDR_VAR(ptr)),
            dest_frame
        ));
    }
}

// Entrypoint ABI: Float parameters.
static void rv_xabi_entry_float(
    backend_profile_t *profile, ir_func_t *func, rv_ccstate_t *cc, ir_prim_t prim, ir_var_t *dest_reg_opt
) {
    if (cc->fpr_args >= cc->fpr_avl) {
        rv_xabi_entry_int(profile, func, cc, prim, dest_reg_opt);
        return;
    }

    size_t regno = 32 + 10 + cc->fpr_args;
    if (dest_reg_opt) {
        cc->loc
            = IR_AFTER_INSN(ir_add_expr1(cc->loc, IR_RETVAL_VAR(dest_reg_opt), IR_OP1_bitcast, IR_OPERAND_REG(regno)));
    }
    cc->fpr_args++;
}

// Expand the ABI for a function entry.
void rv_xabi_entry(backend_profile_t *profile, ir_func_t *func) {
    rv_profile_t   *rv_profile = (void *)profile;
    bool const      rve        = rv_profile->is_rve;
    bool const      rv64       = rv_profile->ext_enabled[RV_64];
    bool const      f32        = rv_profile->ext_enabled[RV_EXT_F];
    bool const      f64        = rv_profile->ext_enabled[RV_EXT_D];
    uint64_t const  ptr_size   = rv64 ? 8 : 4;
    ir_prim_t const ptr_prim   = rv64 ? IR_PRIM_i64 : IR_PRIM_i32;

    rv_ccstate_t cc = {
        .gpr_avl           = rve ? 6 : 8,
        .fpr_avl           = 8,
        .loc               = IR_PREPEND(func->entry),
        .gpr_args          = 0,
        .fpr_args          = 0,
        .link_frame_offset = 0,
    };

    if (func->rettype.type == IR_FUNCRET_STRUCT && func->rettype.struct_type.size > 2 * ptr_size) {
        // Structs larger than two registers' worth use an implicit out parameter.
        func->retval_ptr = ir_var_create(func, ptr_prim, NULL);
        cc.loc = IR_AFTER_INSN(ir_add_expr1(cc.loc, IR_RETVAL_VAR(func->retval_ptr), IR_OP1_mov, IR_OPERAND_REG(10)));
        cc.gpr_args = 1;
    }

    for (size_t i = 0; i < func->args_len; i++) {
        // Determine type of argument.
        ir_prim_t prim;
        uint64_t  arg_size;
        switch (func->args[i].arg_type) {
            case IR_FUNCARG_TYPE_STRUCT:
                prim     = IR_N_PRIM;
                arg_size = func->args[i].struct_frame->size;
                break;
            case IR_FUNCARG_TYPE_VAR:
                prim     = func->args[i].var->prim_type;
                arg_size = ir_prim_size(prim);
                break;
            case IR_FUNCARG_TYPE_IGNORED:
                prim     = func->args[i].ignored_prim;
                arg_size = ir_prim_size(prim);
                break;
            default: UNREACHABLE();
        }

        if ((prim == IR_PRIM_f32 && f32) || (prim == IR_PRIM_f64 && f64)) {
            // Float args.
            if (func->args[i].arg_type == IR_FUNCARG_TYPE_VAR) {
                rv_xabi_entry_float(profile, func, &cc, prim, func->args[i].var);
            } else {
                rv_xabi_entry_float(profile, func, &cc, prim, NULL);
            }
        } else if (prim < IR_N_PRIM) {
            // Scalar args.
            ir_var_t *dest_var_opt = func->args[i].arg_type == IR_FUNCARG_TYPE_VAR ? func->args[i].var : NULL;
            if (arg_size <= ptr_size) {
                // Scalar fits within a single register.
                rv_xabi_entry_int(profile, func, &cc, prim, dest_var_opt);
            } else {
                // Scalar needs more than one register, which is compatible with the struct passing ABI.
                // Passing u128 and s128 on RV32 is a Lily-C extension, which will pass them by reference.
                ir_frame_t *tmp = ir_frame_create(func, arg_size, arg_size, NULL);
                rv_xabi_entry_struct(profile, func, &cc, tmp);
                if (dest_var_opt) {
                    cc.loc = IR_AFTER_INSN(
                        ir_add_load(cc.loc, IR_RETVAL_VAR(dest_var_opt), IR_MEMREF(prim, IR_BADDR_FRAME(tmp)))
                    );
                }
            }
        } else {
            // Struct args.
            rv_xabi_entry_struct(profile, func, &cc, func->args[i].struct_frame);
        }
    }
}
