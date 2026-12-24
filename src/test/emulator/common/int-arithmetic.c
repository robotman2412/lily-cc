
#include "polyfill.h"

#define CHECK_ARITH(type, lhs, oper, rhs, expect)                                                                      \
    {                                                                                                                  \
        type __result_const = (type)(lhs)oper(type)(rhs);                                                              \
        check_arith_##type##_impl(__LINE__, true, lhs, rhs, __result_const, expect);                                   \
        type __result_dyn = transparent_##type(lhs) oper transparent_##type(rhs);                                      \
        check_arith_##type##_impl(__LINE__, false, lhs, rhs, __result_dyn, expect);                                    \
    }

uint8_t transparent_uint8_t(uint8_t v) {
    return v;
}

void test_uint8_t() {
    CHECK_ARITH(uint8_t, 0x01, +, 0x01, 0x02);
    CHECK_ARITH(uint8_t, 0xff, +, 0x01, 0x00);
    CHECK_ARITH(uint8_t, 0x7f, +, 0x01, 0x80);
    CHECK_ARITH(uint8_t, 0xff, +, 0xff, 0xfe);

    CHECK_ARITH(uint8_t, 0x00, -, 0x01, 0xff);
    CHECK_ARITH(uint8_t, 0x80, -, 0x01, 0x7f);
    CHECK_ARITH(uint8_t, 0xff, -, 0xff, 0x00);
    CHECK_ARITH(uint8_t, 0x01, -, 0xff, 0x02);

    CHECK_ARITH(uint8_t, 0xff, *, 0x00, 0x00);
    CHECK_ARITH(uint8_t, 0x0f, *, 0x11, 0xff);
    CHECK_ARITH(uint8_t, 0x10, *, 0x10, 0x00);
    CHECK_ARITH(uint8_t, 0xff, *, 0xff, 0x01);

    CHECK_ARITH(uint8_t, 0xff, /, 0x02, 0x7f);
    CHECK_ARITH(uint8_t, 0x80, /, 0xff, 0x00);
    CHECK_ARITH(uint8_t, 0xff, /, 0xff, 0x01);
    CHECK_ARITH(uint8_t, 0xfe, /, 0x7f, 0x02);

    CHECK_ARITH(uint8_t, 0xff, %, 0x02, 0x01);
    CHECK_ARITH(uint8_t, 0x80, %, 0xff, 0x80);
    CHECK_ARITH(uint8_t, 0xff, %, 0xff, 0x00);
    CHECK_ARITH(uint8_t, 0xfa, %, 0x10, 0x0a);

    CHECK_ARITH(uint8_t, 0xaa, &, 0x55, 0x00);
    CHECK_ARITH(uint8_t, 0xf0, &, 0x3c, 0x30);
    CHECK_ARITH(uint8_t, 0xff, &, 0xff, 0xff);
    CHECK_ARITH(uint8_t, 0x80, &, 0x00, 0x00);

    CHECK_ARITH(uint8_t, 0xaa, |, 0x55, 0xff);
    CHECK_ARITH(uint8_t, 0xf0, |, 0x3c, 0xfc);
    CHECK_ARITH(uint8_t, 0xff, |, 0xff, 0xff);
    CHECK_ARITH(uint8_t, 0x80, |, 0x00, 0x80);

    CHECK_ARITH(uint8_t, 0xaa, ^, 0x55, 0xff);
    CHECK_ARITH(uint8_t, 0xf0, ^, 0x3c, 0xcc);
    CHECK_ARITH(uint8_t, 0xff, ^, 0xff, 0x00);
    CHECK_ARITH(uint8_t, 0x80, ^, 0x00, 0x80);

    CHECK_ARITH(uint8_t, 0xff, <<, 0x00, 0xff);
    CHECK_ARITH(uint8_t, 0x81, <<, 0x01, 0x02);
    CHECK_ARITH(uint8_t, 0x81, <<, 0x07, 0x80);
    CHECK_ARITH(uint8_t, 0xff, <<, 0x08, 0x00);

    CHECK_ARITH(uint8_t, 0xff, >>, 0x00, 0xff);
    CHECK_ARITH(uint8_t, 0x81, >>, 0x01, 0x40);
    CHECK_ARITH(uint8_t, 0x81, >>, 0x07, 0x01);
    CHECK_ARITH(uint8_t, 0xff, >>, 0x08, 0x00);

    CHECK_ARITH(uint8_t, 0x7f, ==, 0x80, 0x00);
    CHECK_ARITH(uint8_t, 0xff, ==, 0xff, 0x01);
    CHECK_ARITH(uint8_t, 0xff, ==, 0x00, 0x00);

    CHECK_ARITH(uint8_t, 0x7f, !=, 0x80, 0x01);
    CHECK_ARITH(uint8_t, 0xff, !=, 0xff, 0x00);
    CHECK_ARITH(uint8_t, 0xff, !=, 0x00, 0x01);

    CHECK_ARITH(uint8_t, 0x7f, <, 0x80, 0x01);
    CHECK_ARITH(uint8_t, 0xff, <, 0xff, 0x00);
    CHECK_ARITH(uint8_t, 0xff, <, 0x00, 0x00);

    CHECK_ARITH(uint8_t, 0x7f, <=, 0x80, 0x01);
    CHECK_ARITH(uint8_t, 0xff, <=, 0xff, 0x01);
    CHECK_ARITH(uint8_t, 0xff, <=, 0x00, 0x00);

    CHECK_ARITH(uint8_t, 0x7f, >, 0x80, 0x00);
    CHECK_ARITH(uint8_t, 0xff, >, 0xff, 0x00);
    CHECK_ARITH(uint8_t, 0xff, >, 0x00, 0x01);

    CHECK_ARITH(uint8_t, 0x7f, >=, 0x80, 0x00);
    CHECK_ARITH(uint8_t, 0xff, >=, 0xff, 0x01);
    CHECK_ARITH(uint8_t, 0xff, >=, 0x00, 0x01);

    CHECK_ARITH(uint8_t, 0x00, &&, 0x00, 0x00);
    CHECK_ARITH(uint8_t, 0x00, &&, 0xff, 0x00);
    CHECK_ARITH(uint8_t, 0x80, &&, 0x00, 0x00);
    CHECK_ARITH(uint8_t, 0x80, &&, 0xff, 0x01);

    CHECK_ARITH(uint8_t, 0x00, ||, 0x00, 0x00);
    CHECK_ARITH(uint8_t, 0x00, ||, 0xff, 0x01);
    CHECK_ARITH(uint8_t, 0x80, ||, 0x00, 0x01);
    CHECK_ARITH(uint8_t, 0x80, ||, 0xff, 0x01);
}

uint16_t transparent_uint16_t(uint16_t v) {
    return v;
}

void test_uint16_t() {
    CHECK_ARITH(uint16_t, 0x0001, +, 0x0001, 0x0002);
    CHECK_ARITH(uint16_t, 0x8000, +, 0x0001, 0x8001);
    CHECK_ARITH(uint16_t, 0xffff, +, 0x0001, 0x0000);
    CHECK_ARITH(uint16_t, 0x8000, +, 0xffff, 0x7fff);

    CHECK_ARITH(uint16_t, 0x0000, -, 0x0001, 0xffff);
    CHECK_ARITH(uint16_t, 0x8000, -, 0x0001, 0x7fff);
    CHECK_ARITH(uint16_t, 0xffff, -, 0xffff, 0x0000);
    CHECK_ARITH(uint16_t, 0x0001, -, 0xffff, 0x0002);

    CHECK_ARITH(uint16_t, 0xffff, *, 0x0000, 0x0000);
    CHECK_ARITH(uint16_t, 0x8000, *, 0x0001, 0x8000);
    CHECK_ARITH(uint16_t, 0xffff, *, 0x0002, 0xfffe);
    CHECK_ARITH(uint16_t, 0x0100, *, 0x0100, 0x0000);

    CHECK_ARITH(uint16_t, 0xffff, /, 0x0002, 0x7fff);
    CHECK_ARITH(uint16_t, 0x8000, /, 0xffff, 0x0000);
    CHECK_ARITH(uint16_t, 0xffff, /, 0xffff, 0x0001);
    CHECK_ARITH(uint16_t, 0xfffe, /, 0x7fff, 0x0002);

    CHECK_ARITH(uint16_t, 0xffff, %, 0x0002, 0x0001);
    CHECK_ARITH(uint16_t, 0x8000, %, 0xffff, 0x8000);
    CHECK_ARITH(uint16_t, 0xffff, %, 0xffff, 0x0000);
    CHECK_ARITH(uint16_t, 0xfffa, %, 0x0010, 0x000a);

    CHECK_ARITH(uint16_t, 0x8000, &, 0xffff, 0x8000);
    CHECK_ARITH(uint16_t, 0xffff, &, 0x0055, 0x0055);
    CHECK_ARITH(uint16_t, 0xffff, &, 0xffff, 0xffff);
    CHECK_ARITH(uint16_t, 0x8000, &, 0x0000, 0x0000);

    CHECK_ARITH(uint16_t, 0x8000, |, 0xffff, 0xffff);
    CHECK_ARITH(uint16_t, 0xffff, |, 0x0055, 0xffff);
    CHECK_ARITH(uint16_t, 0xffff, |, 0xffff, 0xffff);
    CHECK_ARITH(uint16_t, 0x8000, |, 0x0000, 0x8000);

    CHECK_ARITH(uint16_t, 0x8000, ^, 0xffff, 0x7fff);
    CHECK_ARITH(uint16_t, 0xffff, ^, 0x0055, 0xffaa);
    CHECK_ARITH(uint16_t, 0xffff, ^, 0xffff, 0x0000);
    CHECK_ARITH(uint16_t, 0x8000, ^, 0x0000, 0x8000);

    CHECK_ARITH(uint16_t, 0xffff, <<, 0x0000, 0xffff);
    CHECK_ARITH(uint16_t, 0x0001, <<, 0x000e, 0x4000);
    CHECK_ARITH(uint16_t, 0x0003, <<, 0x000d, 0x6000);
    CHECK_ARITH(uint16_t, 0x0001, <<, 0x000f, 0x8000);

    CHECK_ARITH(uint16_t, 0xffff, >>, 0x0000, 0xffff);
    CHECK_ARITH(uint16_t, 0x8000, >>, 0x0001, 0x4000);
    CHECK_ARITH(uint16_t, 0x8000, >>, 0x000f, 0x0001);
    CHECK_ARITH(uint16_t, 0xffff, >>, 0x000e, 0x0003);

    CHECK_ARITH(uint16_t, 0x7fff, ==, 0x8000, 0x0000);
    CHECK_ARITH(uint16_t, 0xffff, ==, 0xffff, 0x0001);
    CHECK_ARITH(uint16_t, 0xffff, ==, 0x0000, 0x0000);

    CHECK_ARITH(uint16_t, 0x7fff, !=, 0x8000, 0x0001);
    CHECK_ARITH(uint16_t, 0xffff, !=, 0xffff, 0x0000);
    CHECK_ARITH(uint16_t, 0xffff, !=, 0x0000, 0x0001);

    CHECK_ARITH(uint16_t, 0x7fff, <, 0x8000, 0x0001);
    CHECK_ARITH(uint16_t, 0xffff, <, 0xffff, 0x0000);
    CHECK_ARITH(uint16_t, 0xffff, <, 0x0000, 0x0000);

    CHECK_ARITH(uint16_t, 0x7fff, <=, 0x8000, 0x0001);
    CHECK_ARITH(uint16_t, 0xffff, <=, 0xffff, 0x0001);
    CHECK_ARITH(uint16_t, 0xffff, <=, 0x0000, 0x0000);

    CHECK_ARITH(uint16_t, 0x7fff, >, 0x8000, 0x0000);
    CHECK_ARITH(uint16_t, 0xffff, >, 0xffff, 0x0000);
    CHECK_ARITH(uint16_t, 0xffff, >, 0x0000, 0x0001);

    CHECK_ARITH(uint16_t, 0x7fff, >=, 0x8000, 0x0000);
    CHECK_ARITH(uint16_t, 0xffff, >=, 0xffff, 0x0001);
    CHECK_ARITH(uint16_t, 0xffff, >=, 0x0000, 0x0001);

    CHECK_ARITH(uint16_t, 0x0000, &&, 0x0000, 0x0000);
    CHECK_ARITH(uint16_t, 0x0000, &&, 0xffff, 0x0000);
    CHECK_ARITH(uint16_t, 0x8000, &&, 0x0000, 0x0000);
    CHECK_ARITH(uint16_t, 0x8000, &&, 0xffff, 0x0001);

    CHECK_ARITH(uint16_t, 0x0000, ||, 0x0000, 0x0000);
    CHECK_ARITH(uint16_t, 0x0000, ||, 0xffff, 0x0001);
    CHECK_ARITH(uint16_t, 0x8000, ||, 0x0000, 0x0001);
    CHECK_ARITH(uint16_t, 0x8000, ||, 0xffff, 0x0001);
}

uint32_t transparent_uint32_t(uint32_t v) {
    return v;
}

void test_uint32_t() {
    CHECK_ARITH(uint32_t, 0x00000001, +, 0x00000001, 0x00000002);
    CHECK_ARITH(uint32_t, 0x80000000, +, 0x00000001, 0x80000001);
    CHECK_ARITH(uint32_t, 0xffffffff, +, 0x00000001, 0x00000000);
    CHECK_ARITH(uint32_t, 0x80000000, +, 0xffffffff, 0x7fffffff);

    CHECK_ARITH(uint32_t, 0x00000000, -, 0x00000001, 0xffffffff);
    CHECK_ARITH(uint32_t, 0x80000000, -, 0x00000001, 0x7fffffff);
    CHECK_ARITH(uint32_t, 0xffffffff, -, 0xffffffff, 0x00000000);
    CHECK_ARITH(uint32_t, 0x00000001, -, 0xffffffff, 0x00000002);

    CHECK_ARITH(uint32_t, 0xffffffff, *, 0x00000000, 0x00000000);
    CHECK_ARITH(uint32_t, 0x80000000, *, 0x00000001, 0x80000000);
    CHECK_ARITH(uint32_t, 0xffffffff, *, 0x00000002, 0xfffffffe);
    CHECK_ARITH(uint32_t, 0x00010000, *, 0x00010000, 0x00000000);

    CHECK_ARITH(uint32_t, 0xffffffff, /, 0x00000002, 0x7fffffff);
    CHECK_ARITH(uint32_t, 0x80000000, /, 0xffffffff, 0x00000000);
    CHECK_ARITH(uint32_t, 0xffffffff, /, 0xffffffff, 0x00000001);
    CHECK_ARITH(uint32_t, 0xfffffffe, /, 0x7fffffff, 0x00000002);

    CHECK_ARITH(uint32_t, 0xffffffff, %, 0x00000002, 0x00000001);
    CHECK_ARITH(uint32_t, 0x80000000, %, 0xffffffff, 0x80000000);
    CHECK_ARITH(uint32_t, 0xffffffff, %, 0xffffffff, 0x00000000);
    CHECK_ARITH(uint32_t, 0xfffffffa, %, 0x00000010, 0x0000000a);

    CHECK_ARITH(uint32_t, 0x80000000, &, 0xffffffff, 0x80000000);
    CHECK_ARITH(uint32_t, 0xffffffff, &, 0x00000055, 0x00000055);
    CHECK_ARITH(uint32_t, 0xffffffff, &, 0xffffffff, 0xffffffff);
    CHECK_ARITH(uint32_t, 0x80000000, &, 0x00000000, 0x00000000);

    CHECK_ARITH(uint32_t, 0x80000000, |, 0xffffffff, 0xffffffff);
    CHECK_ARITH(uint32_t, 0xffffffff, |, 0x00000055, 0xffffffff);
    CHECK_ARITH(uint32_t, 0xffffffff, |, 0xffffffff, 0xffffffff);
    CHECK_ARITH(uint32_t, 0x80000000, |, 0x00000000, 0x80000000);

    CHECK_ARITH(uint32_t, 0x80000000, ^, 0xffffffff, 0x7fffffff);
    CHECK_ARITH(uint32_t, 0xffffffff, ^, 0x00000055, 0xffffffaa);
    CHECK_ARITH(uint32_t, 0xffffffff, ^, 0xffffffff, 0x00000000);
    CHECK_ARITH(uint32_t, 0x80000000, ^, 0x00000000, 0x80000000);

    CHECK_ARITH(uint32_t, 0xffffffff, <<, 0x00000000, 0xffffffff);
    CHECK_ARITH(uint32_t, 0x00000001, <<, 0x0000001e, 0x40000000);
    CHECK_ARITH(uint32_t, 0x00000003, <<, 0x0000001d, 0x60000000);
    CHECK_ARITH(uint32_t, 0x00000001, <<, 0x0000001f, 0x80000000);

    CHECK_ARITH(uint32_t, 0xffffffff, >>, 0x00000000, 0xffffffff);
    CHECK_ARITH(uint32_t, 0x80000000, >>, 0x00000001, 0x40000000);
    CHECK_ARITH(uint32_t, 0x80000000, >>, 0x0000001f, 0x00000001);
    CHECK_ARITH(uint32_t, 0xffffffff, >>, 0x0000001e, 0x00000003);

    CHECK_ARITH(uint32_t, 0x7fffffff, ==, 0x80000000, 0x00000000);
    CHECK_ARITH(uint32_t, 0xffffffff, ==, 0xffffffff, 0x00000001);
    CHECK_ARITH(uint32_t, 0xffffffff, ==, 0x00000000, 0x00000000);

    CHECK_ARITH(uint32_t, 0x7fffffff, !=, 0x80000000, 0x00000001);
    CHECK_ARITH(uint32_t, 0xffffffff, !=, 0xffffffff, 0x00000000);
    CHECK_ARITH(uint32_t, 0xffffffff, !=, 0x00000000, 0x00000001);

    CHECK_ARITH(uint32_t, 0x7fffffff, <, 0x80000000, 0x00000001);
    CHECK_ARITH(uint32_t, 0xffffffff, <, 0xffffffff, 0x00000000);
    CHECK_ARITH(uint32_t, 0xffffffff, <, 0x00000000, 0x00000000);

    CHECK_ARITH(uint32_t, 0x7fffffff, <=, 0x80000000, 0x00000001);
    CHECK_ARITH(uint32_t, 0xffffffff, <=, 0xffffffff, 0x00000001);
    CHECK_ARITH(uint32_t, 0xffffffff, <=, 0x00000000, 0x00000000);

    CHECK_ARITH(uint32_t, 0x7fffffff, >, 0x80000000, 0x00000000);
    CHECK_ARITH(uint32_t, 0xffffffff, >, 0xffffffff, 0x00000000);
    CHECK_ARITH(uint32_t, 0xffffffff, >, 0x00000000, 0x00000001);

    CHECK_ARITH(uint32_t, 0x7fffffff, >=, 0x80000000, 0x00000000);
    CHECK_ARITH(uint32_t, 0xffffffff, >=, 0xffffffff, 0x00000001);
    CHECK_ARITH(uint32_t, 0xffffffff, >=, 0x00000000, 0x00000001);

    CHECK_ARITH(uint32_t, 0x00000000, &&, 0x00000000, 0x00000000);
    CHECK_ARITH(uint32_t, 0x00000000, &&, 0xffffffff, 0x00000000);
    CHECK_ARITH(uint32_t, 0x80000000, &&, 0x00000000, 0x00000000);
    CHECK_ARITH(uint32_t, 0x80000000, &&, 0xffffffff, 0x00000001);

    CHECK_ARITH(uint32_t, 0x00000000, ||, 0x00000000, 0x00000000);
    CHECK_ARITH(uint32_t, 0x00000000, ||, 0xffffffff, 0x00000001);
    CHECK_ARITH(uint32_t, 0x80000000, ||, 0x00000000, 0x00000001);
    CHECK_ARITH(uint32_t, 0x80000000, ||, 0xffffffff, 0x00000001);
}

uint64_t transparent_uint64_t(uint64_t v) {
    return v;
}

void test_uint64_t() {
    CHECK_ARITH(uint64_t, 0x0000000000000001, +, 0x0000000000000001, 0x0000000000000002);
    CHECK_ARITH(uint64_t, 0x8000000000000000ULL, +, 0x0000000000000001, 0x8000000000000001ULL);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, +, 0x0000000000000001, 0x0000000000000000);
    CHECK_ARITH(uint64_t, 0x8000000000000000ULL, +, 0xffffffffffffffffULL, 0x7fffffffffffffff);

    CHECK_ARITH(uint64_t, 0x0000000000000000, -, 0x0000000000000001, 0xffffffffffffffffULL);
    CHECK_ARITH(uint64_t, 0x8000000000000000ULL, -, 0x0000000000000001, 0x7fffffffffffffff);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, -, 0xffffffffffffffffULL, 0x0000000000000000);
    CHECK_ARITH(uint64_t, 0x0000000000000001, -, 0xffffffffffffffffULL, 0x0000000000000002);

    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, *, 0x0000000000000000, 0x0000000000000000);
    CHECK_ARITH(uint64_t, 0x8000000000000000ULL, *, 0x0000000000000001, 0x8000000000000000ULL);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, *, 0x0000000000000002, 0xfffffffffffffffeULL);
    CHECK_ARITH(uint64_t, 0x0000000100000000, *, 0x0000000100000000, 0x0000000000000000);

    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, /, 0x0000000000000002, 0x7fffffffffffffff);
    CHECK_ARITH(uint64_t, 0x8000000000000000ULL, /, 0xffffffffffffffffULL, 0x0000000000000000);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, /, 0xffffffffffffffffULL, 0x0000000000000001);
    CHECK_ARITH(uint64_t, 0xfffffffffffffffeULL, /, 0x7fffffffffffffff, 0x0000000000000002);

    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, %, 0x0000000000000002, 0x0000000000000001);
    CHECK_ARITH(uint64_t, 0x8000000000000000ULL, %, 0xffffffffffffffffULL, 0x8000000000000000ULL);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, %, 0xffffffffffffffffULL, 0x0000000000000000);
    CHECK_ARITH(uint64_t, 0xfffffffffffffffaULL, %, 0x0000000000000010, 0x000000000000000a);

    CHECK_ARITH(uint64_t, 0x8000000000000000ULL, &, 0xffffffffffffffffULL, 0x8000000000000000ULL);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, &, 0x0000000000000055, 0x0000000000000055);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, &, 0xffffffffffffffffULL, 0xffffffffffffffffULL);
    CHECK_ARITH(uint64_t, 0x8000000000000000ULL, &, 0x0000000000000000, 0x0000000000000000);

    CHECK_ARITH(uint64_t, 0x8000000000000000ULL, |, 0xffffffffffffffffULL, 0xffffffffffffffffULL);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, |, 0x0000000000000055, 0xffffffffffffffffULL);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, |, 0xffffffffffffffffULL, 0xffffffffffffffffULL);
    CHECK_ARITH(uint64_t, 0x8000000000000000ULL, |, 0x0000000000000000, 0x8000000000000000ULL);

    CHECK_ARITH(uint64_t, 0x8000000000000000ULL, ^, 0xffffffffffffffffULL, 0x7fffffffffffffff);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, ^, 0x0000000000000055, 0xffffffffffffffaaULL);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, ^, 0xffffffffffffffffULL, 0x0000000000000000);
    CHECK_ARITH(uint64_t, 0x8000000000000000ULL, ^, 0x0000000000000000, 0x8000000000000000ULL);

    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, <<, 0x0000000000000000, 0xffffffffffffffffULL);
    CHECK_ARITH(uint64_t, 0x0000000000000001, <<, 0x000000000000003e, 0x4000000000000000);
    CHECK_ARITH(uint64_t, 0x0000000000000003, <<, 0x000000000000003d, 0x6000000000000000);
    CHECK_ARITH(uint64_t, 0x0000000000000001, <<, 0x000000000000003f, 0x8000000000000000ULL);

    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, >>, 0x0000000000000000, 0xffffffffffffffffULL);
    CHECK_ARITH(uint64_t, 0x8000000000000000ULL, >>, 0x0000000000000001, 0x4000000000000000);
    CHECK_ARITH(uint64_t, 0x8000000000000000ULL, >>, 0x000000000000003f, 0x0000000000000001);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, >>, 0x000000000000003e, 0x0000000000000003);

    CHECK_ARITH(uint64_t, 0x7fffffffffffffff, ==, 0x8000000000000000ULL, 0x0000000000000000);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, ==, 0xffffffffffffffffULL, 0x0000000000000001);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, ==, 0x0000000000000000, 0x0000000000000000);

    CHECK_ARITH(uint64_t, 0x7fffffffffffffff, !=, 0x8000000000000000ULL, 0x0000000000000001);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, !=, 0xffffffffffffffffULL, 0x0000000000000000);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, !=, 0x0000000000000000, 0x0000000000000001);

    CHECK_ARITH(uint64_t, 0x7fffffffffffffff, <, 0x8000000000000000ULL, 0x0000000000000001);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, <, 0xffffffffffffffffULL, 0x0000000000000000);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, <, 0x0000000000000000, 0x0000000000000000);

    CHECK_ARITH(uint64_t, 0x7fffffffffffffff, <=, 0x8000000000000000ULL, 0x0000000000000001);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, <=, 0xffffffffffffffffULL, 0x0000000000000001);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, <=, 0x0000000000000000, 0x0000000000000000);

    CHECK_ARITH(uint64_t, 0x7fffffffffffffff, >, 0x8000000000000000ULL, 0x0000000000000000);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, >, 0xffffffffffffffffULL, 0x0000000000000000);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, >, 0x0000000000000000, 0x0000000000000001);

    CHECK_ARITH(uint64_t, 0x7fffffffffffffff, >=, 0x8000000000000000ULL, 0x0000000000000000);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, >=, 0xffffffffffffffffULL, 0x0000000000000001);
    CHECK_ARITH(uint64_t, 0xffffffffffffffffULL, >=, 0x0000000000000000, 0x0000000000000001);

    CHECK_ARITH(uint64_t, 0x0000000000000000, &&, 0x0000000000000000, 0x0000000000000000);
    CHECK_ARITH(uint64_t, 0x0000000000000000, &&, 0xffffffffffffffffULL, 0x0000000000000000);
    CHECK_ARITH(uint64_t, 0x8000000000000000ULL, &&, 0x0000000000000000, 0x0000000000000000);
    CHECK_ARITH(uint64_t, 0x8000000000000000ULL, &&, 0xffffffffffffffffULL, 0x0000000000000001);

    CHECK_ARITH(uint64_t, 0x0000000000000000, ||, 0x0000000000000000, 0x0000000000000000);
    CHECK_ARITH(uint64_t, 0x0000000000000000, ||, 0xffffffffffffffffULL, 0x0000000000000001);
    CHECK_ARITH(uint64_t, 0x8000000000000000ULL, ||, 0x0000000000000000, 0x0000000000000001);
    CHECK_ARITH(uint64_t, 0x8000000000000000ULL, ||, 0xffffffffffffffffULL, 0x0000000000000001);
}

int8_t transparent_int8_t(int8_t v) {
    return v;
}

void test_int8_t() {
    CHECK_ARITH(int8_t, 0x01, +, 0x01, 0x02);
    CHECK_ARITH(int8_t, -0x7f, +, 0x01, -0x7e);
    CHECK_ARITH(int8_t, 0x7f, +, -0x01, 0x7e);
    CHECK_ARITH(int8_t, -0x7f, +, 0x7f, 0x00);

    CHECK_ARITH(int8_t, 0x00, -, 0x01, -0x01);
    CHECK_ARITH(int8_t, -0x7f, -, 0x01, -0x80);
    CHECK_ARITH(int8_t, 0x7f, -, 0x7f, 0x00);
    CHECK_ARITH(int8_t, 0x01, -, 0x7f, -0x7e);

    CHECK_ARITH(int8_t, 0x7f, *, 0x00, 0x00);
    CHECK_ARITH(int8_t, -0x7f, *, 0x01, -0x7f);
    CHECK_ARITH(int8_t, -0x01, *, -0x01, 0x01);
    CHECK_ARITH(int8_t, -0x07, *, 0x09, -0x3f);

    CHECK_ARITH(int8_t, 0x7f, /, 0x02, 0x3f);
    CHECK_ARITH(int8_t, -0x7f, /, 0x7f, -0x01);
    CHECK_ARITH(int8_t, 0x7f, /, 0x7f, 0x01);
    CHECK_ARITH(int8_t, -0x11, /, 0x05, -0x03);
    CHECK_ARITH(int8_t, 0x11, /, -0x05, -0x03);
    CHECK_ARITH(int8_t, -0x11, /, -0x05, 0x03);

    CHECK_ARITH(int8_t, 0x7f, %, 0x02, 0x01);
    CHECK_ARITH(int8_t, -0x7f, %, 0x7f, 0x00);
    CHECK_ARITH(int8_t, 0x7f, %, 0x7f, 0x00);
    CHECK_ARITH(int8_t, -0x11, %, 0x05, -0x02);
    CHECK_ARITH(int8_t, 0x11, %, -0x05, 0x02);
    CHECK_ARITH(int8_t, -0x11, %, -0x05, -0x02);

    CHECK_ARITH(int8_t, -0x7f, &, 0x7f, 0x01);
    CHECK_ARITH(int8_t, -0x01, &, 0x55, 0x55);
    CHECK_ARITH(int8_t, 0x7f, &, 0x7f, 0x7f);
    CHECK_ARITH(int8_t, -0x7f, &, 0x00, 0x00);

    CHECK_ARITH(int8_t, -0x7f, |, 0x7f, -0x01);
    CHECK_ARITH(int8_t, -0x01, |, 0x55, -0x01);
    CHECK_ARITH(int8_t, 0x7f, |, 0x7f, 0x7f);
    CHECK_ARITH(int8_t, -0x7f, |, 0x00, -0x7f);

    CHECK_ARITH(int8_t, -0x7f, ^, 0x7f, -0x02);
    CHECK_ARITH(int8_t, -0x01, ^, 0x55, -0x56);
    CHECK_ARITH(int8_t, 0x7f, ^, 0x7f, 0x00);
    CHECK_ARITH(int8_t, -0x7f, ^, 0x00, -0x7f);

    CHECK_ARITH(int8_t, 0x7f, <<, 0x00, 0x7f);
    CHECK_ARITH(int8_t, 0x01, <<, 0x06, 0x40);
    CHECK_ARITH(int8_t, 0x03, <<, 0x05, 0x60);
    CHECK_ARITH(int8_t, 0x3f, <<, 0x01, 0x7e);

    CHECK_ARITH(int8_t, 0x7f, >>, 0x00, 0x7f);
    CHECK_ARITH(int8_t, -0x7f, >>, 0x01, -0x40);
    CHECK_ARITH(int8_t, -0x7f, >>, 0x07, -0x01);
    CHECK_ARITH(int8_t, 0x7f, >>, 0x06, 0x01);

    CHECK_ARITH(int8_t, -0x7f, ==, 0x7f, 0x00);
    CHECK_ARITH(int8_t, 0x7f, ==, 0x7f, 0x01);
    CHECK_ARITH(int8_t, 0x7f, ==, 0x00, 0x00);

    CHECK_ARITH(int8_t, -0x7f, !=, 0x7f, 0x01);
    CHECK_ARITH(int8_t, 0x7f, !=, 0x7f, 0x00);
    CHECK_ARITH(int8_t, 0x7f, !=, 0x00, 0x01);

    CHECK_ARITH(int8_t, -0x7f, <, 0x7f, 0x01);
    CHECK_ARITH(int8_t, 0x7f, <, 0x7f, 0x00);
    CHECK_ARITH(int8_t, 0x7f, <, 0x00, 0x00);

    CHECK_ARITH(int8_t, -0x7f, <=, 0x7f, 0x01);
    CHECK_ARITH(int8_t, 0x7f, <=, 0x7f, 0x01);
    CHECK_ARITH(int8_t, 0x7f, <=, 0x00, 0x00);

    CHECK_ARITH(int8_t, -0x7f, >, 0x7f, 0x00);
    CHECK_ARITH(int8_t, 0x7f, >, 0x7f, 0x00);
    CHECK_ARITH(int8_t, 0x7f, >, 0x00, 0x01);

    CHECK_ARITH(int8_t, -0x7f, >=, 0x7f, 0x00);
    CHECK_ARITH(int8_t, 0x7f, >=, 0x7f, 0x01);
    CHECK_ARITH(int8_t, 0x7f, >=, 0x00, 0x01);

    CHECK_ARITH(int8_t, 0x00, &&, 0x00, 0x00);
    CHECK_ARITH(int8_t, 0x00, &&, -0x01, 0x00);
    CHECK_ARITH(int8_t, -0x7f, &&, 0x00, 0x00);
    CHECK_ARITH(int8_t, -0x7f, &&, -0x01, 0x01);

    CHECK_ARITH(int8_t, 0x00, ||, 0x00, 0x00);
    CHECK_ARITH(int8_t, 0x00, ||, -0x01, 0x01);
    CHECK_ARITH(int8_t, -0x7f, ||, 0x00, 0x01);
    CHECK_ARITH(int8_t, -0x7f, ||, -0x01, 0x01);
}

int16_t transparent_int16_t(int16_t v) {
    return v;
}

void test_int16_t() {
    CHECK_ARITH(int16_t, 0x0001, +, 0x0001, 0x0002);
    CHECK_ARITH(int16_t, -0x7fff, +, 0x0001, -0x7ffe);
    CHECK_ARITH(int16_t, 0x7fff, +, -0x0001, 0x7ffe);
    CHECK_ARITH(int16_t, -0x7fff, +, 0x7fff, 0x0000);

    CHECK_ARITH(int16_t, 0x0000, -, 0x0001, -0x0001);
    CHECK_ARITH(int16_t, -0x7fff, -, 0x0001, -0x8000);
    CHECK_ARITH(int16_t, 0x7fff, -, 0x7fff, 0x0000);
    CHECK_ARITH(int16_t, 0x0001, -, 0x7fff, -0x7ffe);

    CHECK_ARITH(int16_t, 0x7fff, *, 0x0000, 0x0000);
    CHECK_ARITH(int16_t, -0x7fff, *, 0x0001, -0x7fff);
    CHECK_ARITH(int16_t, -0x0001, *, -0x0001, 0x0001);
    CHECK_ARITH(int16_t, -0x0007, *, 0x0009, -0x003f);

    CHECK_ARITH(int16_t, 0x7fff, /, 0x0002, 0x3fff);
    CHECK_ARITH(int16_t, -0x7fff, /, 0x7fff, -0x0001);
    CHECK_ARITH(int16_t, 0x7fff, /, 0x7fff, 0x0001);
    CHECK_ARITH(int16_t, -0x0011, /, 0x0005, -0x0003);
    CHECK_ARITH(int16_t, 0x0011, /, -0x0005, -0x0003);
    CHECK_ARITH(int16_t, -0x0011, /, -0x0005, 0x0003);

    CHECK_ARITH(int16_t, 0x7fff, %, 0x0002, 0x0001);
    CHECK_ARITH(int16_t, -0x7fff, %, 0x7fff, 0x0000);
    CHECK_ARITH(int16_t, 0x7fff, %, 0x7fff, 0x0000);
    CHECK_ARITH(int16_t, -0x0011, %, 0x0005, -0x0002);
    CHECK_ARITH(int16_t, 0x0011, %, -0x0005, 0x0002);
    CHECK_ARITH(int16_t, -0x0011, %, -0x0005, -0x0002);

    CHECK_ARITH(int16_t, -0x7fff, &, 0x7fff, 0x0001);
    CHECK_ARITH(int16_t, -0x0001, &, 0x0055, 0x0055);
    CHECK_ARITH(int16_t, 0x7fff, &, 0x7fff, 0x7fff);
    CHECK_ARITH(int16_t, -0x7fff, &, 0x0000, 0x0000);

    CHECK_ARITH(int16_t, -0x7fff, |, 0x7fff, -0x0001);
    CHECK_ARITH(int16_t, -0x0001, |, 0x0055, -0x0001);
    CHECK_ARITH(int16_t, 0x7fff, |, 0x7fff, 0x7fff);
    CHECK_ARITH(int16_t, -0x7fff, |, 0x0000, -0x7fff);

    CHECK_ARITH(int16_t, -0x7fff, ^, 0x7fff, -0x0002);
    CHECK_ARITH(int16_t, -0x0001, ^, 0x0055, -0x0056);
    CHECK_ARITH(int16_t, 0x7fff, ^, 0x7fff, 0x0000);
    CHECK_ARITH(int16_t, -0x7fff, ^, 0x0000, -0x7fff);

    CHECK_ARITH(int16_t, 0x7fff, <<, 0x0000, 0x7fff);
    CHECK_ARITH(int16_t, 0x0001, <<, 0x000e, 0x4000);
    CHECK_ARITH(int16_t, 0x0003, <<, 0x000d, 0x6000);
    CHECK_ARITH(int16_t, 0x3fff, <<, 0x0001, 0x7ffe);

    CHECK_ARITH(int16_t, 0x7fff, >>, 0x0000, 0x7fff);
    CHECK_ARITH(int16_t, -0x7fff, >>, 0x0001, -0x4000);
    CHECK_ARITH(int16_t, -0x7fff, >>, 0x000f, -0x0001);
    CHECK_ARITH(int16_t, 0x7fff, >>, 0x000e, 0x0001);

    CHECK_ARITH(int16_t, -0x7fff, ==, 0x7fff, 0x0000);
    CHECK_ARITH(int16_t, 0x7fff, ==, 0x7fff, 0x0001);
    CHECK_ARITH(int16_t, 0x7fff, ==, 0x0000, 0x0000);

    CHECK_ARITH(int16_t, -0x7fff, !=, 0x7fff, 0x0001);
    CHECK_ARITH(int16_t, 0x7fff, !=, 0x7fff, 0x0000);
    CHECK_ARITH(int16_t, 0x7fff, !=, 0x0000, 0x0001);

    CHECK_ARITH(int16_t, -0x7fff, <, 0x7fff, 0x0001);
    CHECK_ARITH(int16_t, 0x7fff, <, 0x7fff, 0x0000);
    CHECK_ARITH(int16_t, 0x7fff, <, 0x0000, 0x0000);

    CHECK_ARITH(int16_t, -0x7fff, <=, 0x7fff, 0x0001);
    CHECK_ARITH(int16_t, 0x7fff, <=, 0x7fff, 0x0001);
    CHECK_ARITH(int16_t, 0x7fff, <=, 0x0000, 0x0000);

    CHECK_ARITH(int16_t, -0x7fff, >, 0x7fff, 0x0000);
    CHECK_ARITH(int16_t, 0x7fff, >, 0x7fff, 0x0000);
    CHECK_ARITH(int16_t, 0x7fff, >, 0x0000, 0x0001);

    CHECK_ARITH(int16_t, -0x7fff, >=, 0x7fff, 0x0000);
    CHECK_ARITH(int16_t, 0x7fff, >=, 0x7fff, 0x0001);
    CHECK_ARITH(int16_t, 0x7fff, >=, 0x0000, 0x0001);

    CHECK_ARITH(int16_t, 0x0000, &&, 0x0000, 0x0000);
    CHECK_ARITH(int16_t, 0x0000, &&, -0x0001, 0x0000);
    CHECK_ARITH(int16_t, -0x7fff, &&, 0x0000, 0x0000);
    CHECK_ARITH(int16_t, -0x7fff, &&, -0x0001, 0x0001);

    CHECK_ARITH(int16_t, 0x0000, ||, 0x0000, 0x0000);
    CHECK_ARITH(int16_t, 0x0000, ||, -0x0001, 0x0001);
    CHECK_ARITH(int16_t, -0x7fff, ||, 0x0000, 0x0001);
    CHECK_ARITH(int16_t, -0x7fff, ||, -0x0001, 0x0001);
}

int32_t transparent_int32_t(int32_t v) {
    return v;
}

void test_int32_t() {
    CHECK_ARITH(int32_t, 0x00000001, +, 0x00000001, 0x00000002);
    CHECK_ARITH(int32_t, -0x7fffffff, +, 0x00000001, -0x7ffffffe);
    CHECK_ARITH(int32_t, 0x7fffffff, +, -0x00000001, 0x7ffffffe);
    CHECK_ARITH(int32_t, -0x7fffffff, +, 0x7fffffff, 0x00000000);

    CHECK_ARITH(int32_t, 0x00000000, -, 0x00000001, -0x00000001);
    CHECK_ARITH(int32_t, -0x7fffffff, -, 0x00000001, -0x80000000);
    CHECK_ARITH(int32_t, 0x7fffffff, -, 0x7fffffff, 0x00000000);
    CHECK_ARITH(int32_t, 0x00000001, -, 0x7fffffff, -0x7ffffffe);

    CHECK_ARITH(int32_t, 0x7fffffff, *, 0x00000000, 0x00000000);
    CHECK_ARITH(int32_t, -0x7fffffff, *, 0x00000001, -0x7fffffff);
    CHECK_ARITH(int32_t, -0x00000001, *, -0x00000001, 0x00000001);
    CHECK_ARITH(int32_t, -0x00000007, *, 0x00000009, -0x0000003f);

    CHECK_ARITH(int32_t, 0x7fffffff, /, 0x00000002, 0x3fffffff);
    CHECK_ARITH(int32_t, -0x7fffffff, /, 0x7fffffff, -0x00000001);
    CHECK_ARITH(int32_t, 0x7fffffff, /, 0x7fffffff, 0x00000001);
    CHECK_ARITH(int32_t, -0x00000011, /, 0x00000005, -0x00000003);
    CHECK_ARITH(int32_t, 0x00000011, /, -0x00000005, -0x00000003);
    CHECK_ARITH(int32_t, -0x00000011, /, -0x00000005, 0x00000003);

    CHECK_ARITH(int32_t, 0x7fffffff, %, 0x00000002, 0x00000001);
    CHECK_ARITH(int32_t, -0x7fffffff, %, 0x7fffffff, 0x00000000);
    CHECK_ARITH(int32_t, 0x7fffffff, %, 0x7fffffff, 0x00000000);
    CHECK_ARITH(int32_t, -0x00000011, %, 0x00000005, -0x00000002);
    CHECK_ARITH(int32_t, 0x00000011, %, -0x00000005, 0x00000002);
    CHECK_ARITH(int32_t, -0x00000011, %, -0x00000005, -0x00000002);

    CHECK_ARITH(int32_t, -0x7fffffff, &, 0x7fffffff, 0x00000001);
    CHECK_ARITH(int32_t, -0x00000001, &, 0x00000055, 0x00000055);
    CHECK_ARITH(int32_t, 0x7fffffff, &, 0x7fffffff, 0x7fffffff);
    CHECK_ARITH(int32_t, -0x7fffffff, &, 0x00000000, 0x00000000);

    CHECK_ARITH(int32_t, -0x7fffffff, |, 0x7fffffff, -0x00000001);
    CHECK_ARITH(int32_t, -0x00000001, |, 0x00000055, -0x00000001);
    CHECK_ARITH(int32_t, 0x7fffffff, |, 0x7fffffff, 0x7fffffff);
    CHECK_ARITH(int32_t, -0x7fffffff, |, 0x00000000, -0x7fffffff);

    CHECK_ARITH(int32_t, -0x7fffffff, ^, 0x7fffffff, -0x00000002);
    CHECK_ARITH(int32_t, -0x00000001, ^, 0x00000055, -0x00000056);
    CHECK_ARITH(int32_t, 0x7fffffff, ^, 0x7fffffff, 0x00000000);
    CHECK_ARITH(int32_t, -0x7fffffff, ^, 0x00000000, -0x7fffffff);

    CHECK_ARITH(int32_t, 0x7fffffff, <<, 0x00000000, 0x7fffffff);
    CHECK_ARITH(int32_t, 0x00000001, <<, 0x0000001e, 0x40000000);
    CHECK_ARITH(int32_t, 0x00000003, <<, 0x0000001d, 0x60000000);
    CHECK_ARITH(int32_t, 0x3fffffff, <<, 0x00000001, 0x7ffffffe);

    CHECK_ARITH(int32_t, 0x7fffffff, >>, 0x00000000, 0x7fffffff);
    CHECK_ARITH(int32_t, -0x7fffffff, >>, 0x00000001, -0x40000000);
    CHECK_ARITH(int32_t, -0x7fffffff, >>, 0x0000001f, -0x00000001);
    CHECK_ARITH(int32_t, 0x7fffffff, >>, 0x0000001e, 0x00000001);

    CHECK_ARITH(int32_t, -0x7fffffff, ==, 0x7fffffff, 0x00000000);
    CHECK_ARITH(int32_t, 0x7fffffff, ==, 0x7fffffff, 0x00000001);
    CHECK_ARITH(int32_t, 0x7fffffff, ==, 0x00000000, 0x00000000);

    CHECK_ARITH(int32_t, -0x7fffffff, !=, 0x7fffffff, 0x00000001);
    CHECK_ARITH(int32_t, 0x7fffffff, !=, 0x7fffffff, 0x00000000);
    CHECK_ARITH(int32_t, 0x7fffffff, !=, 0x00000000, 0x00000001);

    CHECK_ARITH(int32_t, -0x7fffffff, <, 0x7fffffff, 0x00000001);
    CHECK_ARITH(int32_t, 0x7fffffff, <, 0x7fffffff, 0x00000000);
    CHECK_ARITH(int32_t, 0x7fffffff, <, 0x00000000, 0x00000000);

    CHECK_ARITH(int32_t, -0x7fffffff, <=, 0x7fffffff, 0x00000001);
    CHECK_ARITH(int32_t, 0x7fffffff, <=, 0x7fffffff, 0x00000001);
    CHECK_ARITH(int32_t, 0x7fffffff, <=, 0x00000000, 0x00000000);

    CHECK_ARITH(int32_t, -0x7fffffff, >, 0x7fffffff, 0x00000000);
    CHECK_ARITH(int32_t, 0x7fffffff, >, 0x7fffffff, 0x00000000);
    CHECK_ARITH(int32_t, 0x7fffffff, >, 0x00000000, 0x00000001);

    CHECK_ARITH(int32_t, -0x7fffffff, >=, 0x7fffffff, 0x00000000);
    CHECK_ARITH(int32_t, 0x7fffffff, >=, 0x7fffffff, 0x00000001);
    CHECK_ARITH(int32_t, 0x7fffffff, >=, 0x00000000, 0x00000001);

    CHECK_ARITH(int32_t, 0x00000000, &&, 0x00000000, 0x00000000);
    CHECK_ARITH(int32_t, 0x00000000, &&, -0x00000001, 0x00000000);
    CHECK_ARITH(int32_t, -0x7fffffff, &&, 0x00000000, 0x00000000);
    CHECK_ARITH(int32_t, -0x7fffffff, &&, -0x00000001, 0x00000001);

    CHECK_ARITH(int32_t, 0x00000000, ||, 0x00000000, 0x00000000);
    CHECK_ARITH(int32_t, 0x00000000, ||, -0x00000001, 0x00000001);
    CHECK_ARITH(int32_t, -0x7fffffff, ||, 0x00000000, 0x00000001);
    CHECK_ARITH(int32_t, -0x7fffffff, ||, -0x00000001, 0x00000001);
}

int64_t transparent_int64_t(int64_t v) {
    return v;
}

void test_int64_t() {
    CHECK_ARITH(int64_t, 0x0000000000000001, +, 0x0000000000000001, 0x0000000000000002);
    CHECK_ARITH(int64_t, -0x7fffffffffffffff, +, 0x0000000000000001, -0x7ffffffffffffffe);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, +, -0x0000000000000001, 0x7ffffffffffffffe);
    CHECK_ARITH(int64_t, -0x7fffffffffffffff, +, 0x7fffffffffffffff, 0x0000000000000000);

    CHECK_ARITH(int64_t, 0x0000000000000000, -, 0x0000000000000001, -0x0000000000000001);
    CHECK_ARITH(int64_t, -0x7fffffffffffffff, -, 0x0000000000000001, (-0x7fffffffffffffffLL - 0x1));
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, -, 0x7fffffffffffffff, 0x0000000000000000);
    CHECK_ARITH(int64_t, 0x0000000000000001, -, 0x7fffffffffffffff, -0x7ffffffffffffffe);

    CHECK_ARITH(int64_t, 0x7fffffffffffffff, *, 0x0000000000000000, 0x0000000000000000);
    CHECK_ARITH(int64_t, -0x7fffffffffffffff, *, 0x0000000000000001, -0x7fffffffffffffff);
    CHECK_ARITH(int64_t, -0x0000000000000001, *, -0x0000000000000001, 0x0000000000000001);
    CHECK_ARITH(int64_t, -0x0000000000000007, *, 0x0000000000000009, -0x000000000000003f);

    CHECK_ARITH(int64_t, 0x7fffffffffffffff, /, 0x0000000000000002, 0x3fffffffffffffff);
    CHECK_ARITH(int64_t, -0x7fffffffffffffff, /, 0x7fffffffffffffff, -0x0000000000000001);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, /, 0x7fffffffffffffff, 0x0000000000000001);
    CHECK_ARITH(int64_t, -0x0000000000000011, /, 0x0000000000000005, -0x0000000000000003);
    CHECK_ARITH(int64_t, 0x0000000000000011, /, -0x0000000000000005, -0x0000000000000003);
    CHECK_ARITH(int64_t, -0x0000000000000011, /, -0x0000000000000005, 0x0000000000000003);

    CHECK_ARITH(int64_t, 0x7fffffffffffffff, %, 0x0000000000000002, 0x0000000000000001);
    CHECK_ARITH(int64_t, -0x7fffffffffffffff, %, 0x7fffffffffffffff, 0x0000000000000000);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, %, 0x7fffffffffffffff, 0x0000000000000000);
    CHECK_ARITH(int64_t, -0x0000000000000011, %, 0x0000000000000005, -0x0000000000000002);
    CHECK_ARITH(int64_t, 0x0000000000000011, %, -0x0000000000000005, 0x0000000000000002);
    CHECK_ARITH(int64_t, -0x0000000000000011, %, -0x0000000000000005, -0x0000000000000002);

    CHECK_ARITH(int64_t, -0x7fffffffffffffff, &, 0x7fffffffffffffff, 0x0000000000000001);
    CHECK_ARITH(int64_t, -0x0000000000000001, &, 0x0000000000000055, 0x0000000000000055);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, &, 0x7fffffffffffffff, 0x7fffffffffffffff);
    CHECK_ARITH(int64_t, -0x7fffffffffffffff, &, 0x0000000000000000, 0x0000000000000000);

    CHECK_ARITH(int64_t, -0x7fffffffffffffff, |, 0x7fffffffffffffff, -0x0000000000000001);
    CHECK_ARITH(int64_t, -0x0000000000000001, |, 0x0000000000000055, -0x0000000000000001);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, |, 0x7fffffffffffffff, 0x7fffffffffffffff);
    CHECK_ARITH(int64_t, -0x7fffffffffffffff, |, 0x0000000000000000, -0x7fffffffffffffff);

    CHECK_ARITH(int64_t, -0x7fffffffffffffff, ^, 0x7fffffffffffffff, -0x0000000000000002);
    CHECK_ARITH(int64_t, -0x0000000000000001, ^, 0x0000000000000055, -0x0000000000000056);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, ^, 0x7fffffffffffffff, 0x0000000000000000);
    CHECK_ARITH(int64_t, -0x7fffffffffffffff, ^, 0x0000000000000000, -0x7fffffffffffffff);

    CHECK_ARITH(int64_t, 0x7fffffffffffffff, <<, 0x0000000000000000, 0x7fffffffffffffff);
    CHECK_ARITH(int64_t, 0x0000000000000001, <<, 0x000000000000003e, 0x4000000000000000);
    CHECK_ARITH(int64_t, 0x0000000000000003, <<, 0x000000000000003d, 0x6000000000000000);
    CHECK_ARITH(int64_t, 0x3fffffffffffffff, <<, 0x0000000000000001, 0x7ffffffffffffffe);

    CHECK_ARITH(int64_t, 0x7fffffffffffffff, >>, 0x0000000000000000, 0x7fffffffffffffff);
    CHECK_ARITH(int64_t, -0x7fffffffffffffff, >>, 0x0000000000000001, -0x4000000000000000);
    CHECK_ARITH(int64_t, -0x7fffffffffffffff, >>, 0x000000000000003f, -0x0000000000000001);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, >>, 0x000000000000003e, 0x0000000000000001);

    CHECK_ARITH(int64_t, -0x7fffffffffffffff, ==, 0x7fffffffffffffff, 0x0000000000000000);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, ==, 0x7fffffffffffffff, 0x0000000000000001);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, ==, 0x0000000000000000, 0x0000000000000000);

    CHECK_ARITH(int64_t, -0x7fffffffffffffff, !=, 0x7fffffffffffffff, 0x0000000000000001);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, !=, 0x7fffffffffffffff, 0x0000000000000000);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, !=, 0x0000000000000000, 0x0000000000000001);

    CHECK_ARITH(int64_t, -0x7fffffffffffffff, <, 0x7fffffffffffffff, 0x0000000000000001);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, <, 0x7fffffffffffffff, 0x0000000000000000);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, <, 0x0000000000000000, 0x0000000000000000);

    CHECK_ARITH(int64_t, -0x7fffffffffffffff, <=, 0x7fffffffffffffff, 0x0000000000000001);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, <=, 0x7fffffffffffffff, 0x0000000000000001);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, <=, 0x0000000000000000, 0x0000000000000000);

    CHECK_ARITH(int64_t, -0x7fffffffffffffff, >, 0x7fffffffffffffff, 0x0000000000000000);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, >, 0x7fffffffffffffff, 0x0000000000000000);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, >, 0x0000000000000000, 0x0000000000000001);

    CHECK_ARITH(int64_t, -0x7fffffffffffffff, >=, 0x7fffffffffffffff, 0x0000000000000000);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, >=, 0x7fffffffffffffff, 0x0000000000000001);
    CHECK_ARITH(int64_t, 0x7fffffffffffffff, >=, 0x0000000000000000, 0x0000000000000001);

    CHECK_ARITH(int64_t, 0x0000000000000000, &&, 0x0000000000000000, 0x0000000000000000);
    CHECK_ARITH(int64_t, 0x0000000000000000, &&, -0x0000000000000001, 0x0000000000000000);
    CHECK_ARITH(int64_t, -0x7fffffffffffffff, &&, 0x0000000000000000, 0x0000000000000000);
    CHECK_ARITH(int64_t, -0x7fffffffffffffff, &&, -0x0000000000000001, 0x0000000000000001);

    CHECK_ARITH(int64_t, 0x0000000000000000, ||, 0x0000000000000000, 0x0000000000000000);
    CHECK_ARITH(int64_t, 0x0000000000000000, ||, -0x0000000000000001, 0x0000000000000001);
    CHECK_ARITH(int64_t, -0x7fffffffffffffff, ||, 0x0000000000000000, 0x0000000000000001);
    CHECK_ARITH(int64_t, -0x7fffffffffffffff, ||, -0x0000000000000001, 0x0000000000000001);
}

int main() {
    test_uint8_t();
    test_uint16_t();
    test_uint32_t();
    test_uint64_t();
    test_int8_t();
    test_int16_t();
    test_int32_t();
    test_int64_t();
    return check_exit_status();
}
