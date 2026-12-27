
// SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "c_options.h"

#include "c_prim.h"
#include "c_std.h"
#include "ir_types.h"

#include <assert.h>
#include <stdio.h>



// Update the derived option in `options->derived`.
// Returns whether the options are valid.
bool c_generate_derived_options(c_options_t *options) {
    bool valid = true;

    if (options->long64 && !options->int32) {
        fprintf(stderr, "INVALID PROFILE: 64-bit long must imply 32-bit int\n");
        valid = false;
    }
    if (options->int32 && !options->short16) {
        fprintf(stderr, "INVALID PROFILE: 32-bit int must imply 16-bit short\n");
        valid = false;
    }
    if (options->lily_ext_enable && !options->gnu_ext_enable) {
        fprintf(stderr, "PROFILE WARNING: GNU extensions should be enabled if Lily-CC extensions are enabled\n");
    }
    if (options->size_type == C_PRIM_CHAR) {
        fprintf(stderr, "INVALID PROFILE: size_t may not be `char`; use `unsigned char` if this is intended\n");
        valid = false;
    } else if (options->size_type == C_PRIM_U128) {
        fprintf(stderr, "INVALID PROFILE: size_t may not be `__uint128`\n");
        valid = false;
    } else if (!c_prim_is_uint(options->char_is_signed, options->size_type)) {
        fprintf(stderr, "INVALID PROFILE: size_t must be an unsigned integer type\n");
        valid = false;
    }

    if (options->c_std < C_STD_min) {
        fprintf(
            stderr,
            "INVALID PROFILE: Requested C standard %ld is less than the minimum supported %ld\n",
            options->c_std,
            C_STD_min
        );
        valid = false;
    }
    switch (options->c_std) {
        case C_STD_C95:
        case C_STD_C99:
        case C_STD_C11:
        case C_STD_C17:
        case C_STD_C23: break;
        default: {
            long new_std;
            if (options->c_std > C_STD_C23) {
                new_std = C_STD_C23;
            } else if (options->c_std > C_STD_C17) {
                new_std = C_STD_C17;
            } else if (options->c_std > C_STD_C11) {
                new_std = C_STD_C11;
            } else if (options->c_std > C_STD_C99) {
                new_std = C_STD_C99;
            } else if (options->c_std > C_STD_C95) {
                new_std = C_STD_C95;
            } else {
                break;
            }
            fprintf(
                stderr,
                "PROFILE WARNING: Invalid C standard %ld will be interpreted as %ld\n",
                options->c_std,
                new_std
            );
        } break;
    }

    options->derived.c_ptrdiff = c_prim_to_sint(options->char_is_signed, options->size_type);
    if (options->short16) {
        options->derived.ir_short = IR_PRIM_i16;
        options->derived.c_uint16 = C_PRIM_USHORT;
        options->derived.c_int16  = C_PRIM_SSHORT;
    } else {
        options->derived.ir_short = IR_PRIM_i8;
        options->derived.c_uint16 = C_PRIM_UINT;
        options->derived.c_int16  = C_PRIM_SINT;
    }
    if (options->int32) {
        options->derived.ir_int   = IR_PRIM_i32;
        options->derived.c_uint32 = C_PRIM_UINT;
        options->derived.c_int32  = C_PRIM_SINT;
    } else {
        options->derived.ir_int   = IR_PRIM_i16;
        options->derived.c_uint32 = C_PRIM_ULONG;
        options->derived.c_int32  = C_PRIM_SLONG;
    }
    if (options->long64) {
        options->derived.ir_long  = IR_PRIM_i64;
        options->derived.c_uint64 = C_PRIM_ULONG;
        options->derived.c_int64  = C_PRIM_SLONG;
    } else {
        options->derived.ir_long  = IR_PRIM_i32;
        options->derived.c_uint64 = C_PRIM_ULLONG;
        options->derived.c_int64  = C_PRIM_SLLONG;
    }

    return valid;
}
