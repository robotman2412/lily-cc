
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

void print_str(char const *str) {
    fputs(str, stdout);
}

void print_char(int v) {
    fputc(v, stdout);
}

void fmt_uchar(unsigned char v) {
    printf("%hhu", v);
}

void fmt_ushort(unsigned short v) {
    printf("%hu", v);
}

void fmt_uint(unsigned int v) {
    printf("%u", v);
}

void fmt_ulong(unsigned long v) {
    printf("%lu", v);
}

void fmt_ullong(unsigned long long v) {
    printf("%llu", v);
}

void fmt_char(char v) {
    printf("%hhd", v);
}

void fmt_short(short v) {
    printf("%hd", v);
}

void fmt_int(int v) {
    printf("%d", v);
}

void fmt_long(long v) {
    printf("%ld", v);
}

void fmt_llong(long long v) {
    printf("%lld", v);
}

static int exit_status = 0;

int check_exit_status(void) {
    return exit_status;
}

#define CHECK_ARITH_IMPL(type, fmt_d, fmt_x)                                                                           \
    void check_arith_##type##_impl(int line, bool is_const, type lhs, type rhs, type result, type expect) {            \
        if (result == expect) {                                                                                        \
            return;                                                                                                    \
        }                                                                                                              \
        printf("%s arithmetic failure (" #type "; line %d):\n", is_const ? "Constant" : "Dynamic", line);              \
        printf("%" fmt_d ", %" fmt_d "  result: %" fmt_d "  but expected: %" fmt_d "\n", lhs, rhs, result, expect);    \
        printf(                                                                                                        \
            "0x%" fmt_x ", 0x%" fmt_x "  result: 0x%" fmt_x "  but expected: 0x%" fmt_x "\n",                          \
            lhs,                                                                                                       \
            rhs,                                                                                                       \
            result,                                                                                                    \
            expect                                                                                                     \
        );                                                                                                             \
        exit_status = 1;                                                                                               \
    }

CHECK_ARITH_IMPL(uint8_t, PRIu8, PRIx8)
CHECK_ARITH_IMPL(uint16_t, PRIu16, PRIx16)
CHECK_ARITH_IMPL(uint32_t, PRIu32, PRIx32)
CHECK_ARITH_IMPL(uint64_t, PRIu64, PRIx64)
CHECK_ARITH_IMPL(int8_t, PRId8, PRIx8)
CHECK_ARITH_IMPL(int16_t, PRId16, PRIx16)
CHECK_ARITH_IMPL(int32_t, PRId32, PRIx32)
CHECK_ARITH_IMPL(int64_t, PRId64, PRIx64)
