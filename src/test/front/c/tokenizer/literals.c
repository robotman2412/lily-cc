#include "arith128.h"
#include "c_options.h"
#include "c_prim.h"
#include "c_std.h"
#include "c_tokenizer.h"
#include "compiler.h"
#include "list.h"
#include "tokenizer.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static c_options_t const c_options = {
    .c_std           = C_STD_max,
    .gnu_ext_enable  = true,
    .lily_ext_enable = true,
    .char_is_signed  = true,
    .short16         = true,
    .int32           = false,
    .long64          = false,
    .big_endian      = false,
    .size_type       = C_PRIM_UINT,
};

static int check(char const *literal, i128_t value, c_prim_t expected) {
    cctx_t      *ctx    = cctx_create();
    srcfile_t   *src    = srcfile_create(ctx, "<literal_types>", literal, strlen(literal));
    tokenizer_t *tokens = &c_tkn_create_impl(src, &c_options)->base;
    token_t      token  = c_tkn_next(tokens);
    int          failed = token.type != TOKENTYPE_ICONST;
    dlist_foreach_node(diagnostic_t, diag, &ctx->diagnostics) {
        if (diag->lvl >= DIAG_ERR) {
            failed = true;
        }
        print_diagnostic(diag, stderr);
    }
    if (!failed && token.subtype != expected) {
        failed = true;
        fprintf(
            stderr,
            "%s expected primitive %s, got %s\n",
            literal,
            c_prim_name[expected],
            c_prim_name[token.subtype]
        );
    }
    i128_t parsed_value = i128_pack(token.ivalh, token.ival);
    if (!failed && cmp128u(value, parsed_value) != 0) {
        fprintf(
            stderr,
            "%s parsed as a different value: 0x%016" PRIx64 "%016" PRIx64 "\n",
            literal,
            token.ivalh,
            token.ival
        );
        failed = true;
    }
    tkn_delete(token);
    tkn_ctx_delete(tokens);
    cctx_delete(ctx);
    return failed;
}

static int
    grid(i128_t value, char const *suffix, c_prim_t expect_dec, c_prim_t expect_unsigned, c_prim_t expect_other) {
    int  failures = 0;
    char buffer[256];
    for (int is_unsigned = 0; is_unsigned < 2; is_unsigned++) {
        for (int radix = 0; radix < 4; radix++) {
            if (radix == 0) {
                // Decimal.
                itoa128(value, 0, buffer);
            } else if (radix == 1) {
                // Hexadecimal.
                if (hi64(value)) {
                    snprintf(buffer, sizeof(buffer), "0x%" PRIx64 "%016" PRIx64, hi64(value), lo64(value));
                } else {
                    snprintf(buffer, sizeof(buffer), "0x%" PRIx64, lo64(value));
                }
            } else if (radix == 2) {
                // Binary.
                buffer[0]          = '0';
                buffer[1]          = 'b';
                bool   print       = false;
                size_t write_index = 2;
                for (unsigned int i = 0; i < 128; i++) {
                    bool bit  = lo64(shr128u(value, 127 - i)) & 1;
                    print    |= bit;
                    if (print || i == 127) {
                        buffer[write_index++] = (char)('0' + bit);
                    }
                }
                buffer[write_index] = 0;
            } else if (radix == 3) {
                // Octal.
                buffer[0]          = '0';
                bool   print       = false;
                size_t write_index = 1;
                for (unsigned int i = 0; i < 43; i++) {
                    unsigned digit  = lo64(shr128u(value, 126 - i * 3)) & 7;
                    print          |= digit != 0;
                    if (print || i == 42) {
                        buffer[write_index++] = (char)('0' + digit);
                    }
                }
                buffer[write_index] = 0;
            }

            if (suffix) {
                strcat(buffer, suffix);
            }
            if (is_unsigned) {
                strcat(buffer, "u");
            }
            c_prim_t expect;
            if (is_unsigned) {
                expect = expect_unsigned;
            } else if (radix == 0) {
                expect = expect_dec;
            } else {
                expect = expect_other;
            }
            failures += check(buffer, value, expect);
        }
    }
    return failures;
}

// clang-format off
int main(void) {
    int failed = 0;

    // Smaller than 128-bit.
    failed += grid(ui128(0x0000000000000000),   "",     C_PRIM_SINT,    C_PRIM_UINT,    C_PRIM_SINT);
    failed += grid(ui128(0x0000000000007fff),   "",     C_PRIM_SINT,    C_PRIM_UINT,    C_PRIM_SINT);
    failed += grid(ui128(0x0000000000008000),   "",     C_PRIM_SLONG,   C_PRIM_UINT,    C_PRIM_UINT);
    failed += grid(ui128(0x000000000000ffff),   "",     C_PRIM_SLONG,   C_PRIM_UINT,    C_PRIM_UINT);
    failed += grid(ui128(0x0000000000010000),   "",     C_PRIM_SLONG,   C_PRIM_ULONG,   C_PRIM_SLONG);
    failed += grid(ui128(0x000000007fffffff),   "",     C_PRIM_SLONG,   C_PRIM_ULONG,   C_PRIM_SLONG);
    failed += grid(ui128(0x0000000080000000),   "",     C_PRIM_SLLONG,  C_PRIM_ULONG,   C_PRIM_ULONG);
    failed += grid(ui128(0x00000000ffffffff),   "",     C_PRIM_SLLONG,  C_PRIM_ULONG,   C_PRIM_ULONG);
    failed += grid(ui128(0x0000000100000000),   "",     C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_SLLONG);
    failed += grid(ui128(0x7fffffffffffffff),   "",     C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_SLLONG);
    failed += grid(ui128(0x8000000000000000),   "",     C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_ULLONG);
    failed += grid(ui128(0xffffffffffffffff),   "",     C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_ULLONG);

    failed += grid(ui128(0x0000000000000000),   "l",    C_PRIM_SLONG,   C_PRIM_ULONG,   C_PRIM_SLONG);
    failed += grid(ui128(0x0000000000007fff),   "l",    C_PRIM_SLONG,   C_PRIM_ULONG,   C_PRIM_SLONG);
    failed += grid(ui128(0x0000000000008000),   "l",    C_PRIM_SLONG,   C_PRIM_ULONG,   C_PRIM_SLONG);
    failed += grid(ui128(0x000000000000ffff),   "l",    C_PRIM_SLONG,   C_PRIM_ULONG,   C_PRIM_SLONG);
    failed += grid(ui128(0x0000000000010000),   "l",    C_PRIM_SLONG,   C_PRIM_ULONG,   C_PRIM_SLONG);
    failed += grid(ui128(0x000000007fffffff),   "l",    C_PRIM_SLONG,   C_PRIM_ULONG,   C_PRIM_SLONG);
    failed += grid(ui128(0x0000000080000000),   "l",    C_PRIM_SLLONG,  C_PRIM_ULONG,   C_PRIM_ULONG);
    failed += grid(ui128(0x00000000ffffffff),   "l",    C_PRIM_SLLONG,  C_PRIM_ULONG,   C_PRIM_ULONG);
    failed += grid(ui128(0x0000000100000000),   "l",    C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_SLLONG);
    failed += grid(ui128(0x7fffffffffffffff),   "l",    C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_SLLONG);
    failed += grid(ui128(0x8000000000000000),   "l",    C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_ULLONG);
    failed += grid(ui128(0xffffffffffffffff),   "l",    C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_ULLONG);

    failed += grid(ui128(0x0000000000000000),   "ll",   C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_SLLONG);
    failed += grid(ui128(0x0000000000007fff),   "ll",   C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_SLLONG);
    failed += grid(ui128(0x0000000000008000),   "ll",   C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_SLLONG);
    failed += grid(ui128(0x000000000000ffff),   "ll",   C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_SLLONG);
    failed += grid(ui128(0x0000000000010000),   "ll",   C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_SLLONG);
    failed += grid(ui128(0x000000007fffffff),   "ll",   C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_SLLONG);
    failed += grid(ui128(0x0000000080000000),   "ll",   C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_SLLONG);
    failed += grid(ui128(0x00000000ffffffff),   "ll",   C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_SLLONG);
    failed += grid(ui128(0x0000000100000000),   "ll",   C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_SLLONG);
    failed += grid(ui128(0x7fffffffffffffff),   "ll",   C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_SLLONG);
    failed += grid(ui128(0x8000000000000000),   "ll",   C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_ULLONG);
    failed += grid(ui128(0xffffffffffffffff),   "ll",   C_PRIM_SLLONG,  C_PRIM_ULLONG,  C_PRIM_ULLONG);

    // 128-bit without the suffix is an error.
    failed += grid(i128_pack(1, 0),             "",     C_PRIM_S128,    C_PRIM_U128,    C_PRIM_S128) < 8;
    failed += grid(I128_MAX,                    "",     C_PRIM_S128,    C_PRIM_U128,    C_PRIM_S128) < 8;
    failed += grid(add128(I128_MAX, ui128(1)),  "",     C_PRIM_S128,    C_PRIM_U128,    C_PRIM_U128) < 8;
    failed += grid(UI128_MAX,                   "",     C_PRIM_S128,    C_PRIM_U128,    C_PRIM_U128) < 8;

    // 128-bit with the suffix.
    failed += grid(ui128(0x0000000000000000),   "i128", C_PRIM_S128,    C_PRIM_U128,    C_PRIM_S128);
    failed += grid(ui128(0x0000000000007fff),   "i128", C_PRIM_S128,    C_PRIM_U128,    C_PRIM_S128);
    failed += grid(ui128(0x0000000000008000),   "i128", C_PRIM_S128,    C_PRIM_U128,    C_PRIM_S128);
    failed += grid(ui128(0x000000000000ffff),   "i128", C_PRIM_S128,    C_PRIM_U128,    C_PRIM_S128);
    failed += grid(ui128(0x0000000000010000),   "i128", C_PRIM_S128,    C_PRIM_U128,    C_PRIM_S128);
    failed += grid(ui128(0x000000007fffffff),   "i128", C_PRIM_S128,    C_PRIM_U128,    C_PRIM_S128);
    failed += grid(ui128(0x0000000080000000),   "i128", C_PRIM_S128,    C_PRIM_U128,    C_PRIM_S128);
    failed += grid(ui128(0x00000000ffffffff),   "i128", C_PRIM_S128,    C_PRIM_U128,    C_PRIM_S128);
    failed += grid(ui128(0x0000000100000000),   "i128", C_PRIM_S128,    C_PRIM_U128,    C_PRIM_S128);
    failed += grid(ui128(0x7fffffffffffffff),   "i128", C_PRIM_S128,    C_PRIM_U128,    C_PRIM_S128);
    failed += grid(ui128(0x8000000000000000),   "i128", C_PRIM_S128,    C_PRIM_U128,    C_PRIM_S128);
    failed += grid(ui128(0xffffffffffffffff),   "i128", C_PRIM_S128,    C_PRIM_U128,    C_PRIM_S128);
    failed += grid(i128_pack(1, 0),             "i128", C_PRIM_S128,    C_PRIM_U128,    C_PRIM_S128);
    failed += grid(I128_MAX,                    "i128", C_PRIM_S128,    C_PRIM_U128,    C_PRIM_S128);
    failed += grid(add128(I128_MAX, ui128(1)),  "i128", C_PRIM_S128,    C_PRIM_U128,    C_PRIM_U128);
    failed += grid(UI128_MAX,                   "i128", C_PRIM_S128,    C_PRIM_U128,    C_PRIM_U128);

    // Too large even for 128-bit literals.
    failed += check("340282366920938463463374607431768211456i128u", UI128_ZERO, C_PRIM_S128) == 0;
    failed += check("0x1'00000000'00000000'00000000'00000000i128u", UI128_ZERO, C_PRIM_S128) == 0;
    failed += check("04000000000000000000000000000000000000000000i128u", UI128_ZERO, C_PRIM_S128) == 0;
    failed += check(
                  "0b1'00000000000000000000000000000000'00000000000000000000000000000000"
                  "'00000000000000000000000000000000'00000000000000000000000000000000i128",
                  UI128_ZERO,
                  C_PRIM_S128
              )
              == 0;

    // Malformed literals.
    failed += check("119a", UI128_ZERO, C_PRIM_SINT) == 0;
    failed += check("0xg0", UI128_ZERO, C_PRIM_SINT) == 0;
    failed += check("0800", UI128_ZERO, C_PRIM_SINT) == 0;
    failed += check("0b20", UI128_ZERO, C_PRIM_SINT) == 0;
    failed += check("119.", UI128_ZERO, C_PRIM_SINT) == 0;
    failed += check("0xf.", UI128_ZERO, C_PRIM_SINT) == 0;
    failed += check("070.", UI128_ZERO, C_PRIM_SINT) == 0;
    failed += check("0b1.", UI128_ZERO, C_PRIM_SINT) == 0;
    failed += check("119'", UI128_ZERO, C_PRIM_SINT) == 0;
    failed += check("0xf'", UI128_ZERO, C_PRIM_SINT) == 0;
    failed += check("070'", UI128_ZERO, C_PRIM_SINT) == 0;
    failed += check("0b1'", UI128_ZERO, C_PRIM_SINT) == 0;

    return failed;
}
// clang-format on
