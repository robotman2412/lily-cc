
// SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#pragma once



#include "c_prim.h"
#include "ir_types.h"

#include <stdint.h>



// Parameters derived from the C options.
typedef struct c_derived_options c_derived_options_t;
// C compiler options.
// See docs/profiles.md for more information.
typedef struct c_options         c_options_t;

// Parameters derived from the C options.
struct c_derived_options {
    // IR primitive corresponding to `short`.
    ir_prim_t ir_short;
    // IR primitive corresponding to `int`.
    ir_prim_t ir_int;
    // IR primitive corresponding to `long`.
    ir_prim_t ir_long;

    // C primitive corresponding to `ptrdiff_t`.
    c_prim_t c_ptrdiff;
    // C primitive corresponding to `uint16_t`.
    c_prim_t c_uint16;
    // C primitive corresponding to `int16_t`.
    c_prim_t c_int16;
    // C primitive corresponding to `uint32_t`.
    c_prim_t c_uint32;
    // C primitive corresponding to `int32_t`.
    c_prim_t c_int32;
    // C primitive corresponding to `uint64_t`.
    c_prim_t c_uint64;
    // C primitive corresponding to `int64_t`.
    c_prim_t c_int64;
};

// C compiler options.
struct c_options {
    // Current C standard.
    long                c_std;
    // GNU extensions are enabled.
    uint32_t            gnu_ext_enable  : 1;
    // Lily-CC extensions are enabled.
    uint32_t            lily_ext_enable : 1;
    // Char is signed by default.
    uint32_t            char_is_signed  : 1;
    // `short` is 16-bit.
    uint32_t            short16         : 1;
    // `int` is 32-bit.
    uint32_t            int32           : 1;
    // `long` is 64-bit.
    uint32_t            long64          : 1;
    // Target is big-endian.
    uint32_t            big_endian      : 1;
    // C primitive corresponding to `size_t`.
    c_prim_t            size_type;
    // Parameters derived from the C options.
    c_derived_options_t derived;
};



// Update the derived option in `options->derived`.
// Returns whether the options are valid.
bool c_generate_derived_options(c_options_t *options);
