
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

#define CHECK_ARITH_IMPL(type, fmt)                                                                                    \
    void check_arith_##type##_impl(int line, bool is_const, type lhs, type rhs, type result, type expect) {            \
        if (result == expect) {                                                                                        \
            return;                                                                                                    \
        }                                                                                                              \
        printf("%s arithmetic failure (line %d):\n", is_const ? "Constant" : "Dynamic", line);                         \
        printf("%" fmt ", %" fmt "  result: %" fmt "  but expected: %" fmt, lhs, rhs, result, expect);                 \
        exit(1);                                                                                                       \
    }

CHECK_ARITH_IMPL(uint8_t, PRIu8)
CHECK_ARITH_IMPL(uint16_t, PRIu16)
CHECK_ARITH_IMPL(uint32_t, PRIu32)
CHECK_ARITH_IMPL(uint64_t, PRIu64)
CHECK_ARITH_IMPL(int8_t, PRId8)
CHECK_ARITH_IMPL(int16_t, PRId16)
CHECK_ARITH_IMPL(int32_t, PRId32)
CHECK_ARITH_IMPL(int64_t, PRId64)
