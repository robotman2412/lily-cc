
#include "polyfill.h"

#define CHECK_ARITH(type, lhs, oper, rhs, expect)                                                                      \
    {                                                                                                                  \
        type __result_const = (type)(lhs)oper(type)(rhs);                                                              \
        check_arith_##type##_impl(__LINE__, false, lhs, rhs, __result_const, expect);                                  \
        type __result_dyn = transparent_##type(lhs) oper transparent_##type(rhs);                                      \
        check_arith_##type##_impl(__LINE__, true, lhs, rhs, __result_dyn, expect);                                     \
    }

uint8_t transparent_uint8_t(uint8_t v) {
    return v;
}

int main() {
    CHECK_ARITH(uint8_t, 1, +, 1, 2)
    CHECK_ARITH(uint8_t, 255, +, 1, 0)
    CHECK_ARITH(uint8_t, 127, +, 1, 128)
    CHECK_ARITH(uint8_t, 255, +, 255, 254)

    CHECK_ARITH(uint8_t, 0, -, 1, 255)
    CHECK_ARITH(uint8_t, 128, -, 1, 127)
    CHECK_ARITH(uint8_t, 255, -, 255, 0)
    CHECK_ARITH(uint8_t, 1, -, 255, 2)

    CHECK_ARITH(uint8_t, 255, *, 0, 0)
    CHECK_ARITH(uint8_t, 15, *, 17, 255)
    CHECK_ARITH(uint8_t, 16, *, 16, 0)
    CHECK_ARITH(uint8_t, 255, *, 255, 1)

    CHECK_ARITH(uint8_t, 255, /, 2, 127)
    CHECK_ARITH(uint8_t, 128, /, 255, 0)
    CHECK_ARITH(uint8_t, 255, /, 255, 1)
    CHECK_ARITH(uint8_t, 254, /, 127, 2)

    CHECK_ARITH(uint8_t, 255, %, 2, 1)
    CHECK_ARITH(uint8_t, 128, %, 255, 128)
    CHECK_ARITH(uint8_t, 255, %, 255, 0)
    CHECK_ARITH(uint8_t, 250, %, 16, 10)

    CHECK_ARITH(uint8_t, 170, &, 85, 0)
    CHECK_ARITH(uint8_t, 240, &, 60, 48)
    CHECK_ARITH(uint8_t, 255, &, 255, 255)
    CHECK_ARITH(uint8_t, 128, &, 0, 0)

    CHECK_ARITH(uint8_t, 170, |, 85, 255)
    CHECK_ARITH(uint8_t, 240, |, 60, 252)
    CHECK_ARITH(uint8_t, 255, |, 255, 255)
    CHECK_ARITH(uint8_t, 128, |, 0, 128)

    CHECK_ARITH(uint8_t, 170, ^, 85, 255)
    CHECK_ARITH(uint8_t, 240, ^, 60, 204)
    CHECK_ARITH(uint8_t, 255, ^, 255, 0)
    CHECK_ARITH(uint8_t, 128, ^, 0, 128)

    CHECK_ARITH(uint8_t, 255, <<, 0, 255)
    CHECK_ARITH(uint8_t, 129, <<, 1, 2)
    CHECK_ARITH(uint8_t, 129, <<, 7, 128)
    CHECK_ARITH(uint8_t, 255, <<, 8, 0)

    CHECK_ARITH(uint8_t, 255, >>, 0, 255)
    CHECK_ARITH(uint8_t, 129, >>, 1, 64)
    CHECK_ARITH(uint8_t, 129, >>, 7, 1)
    CHECK_ARITH(uint8_t, 255, >>, 8, 0)

    CHECK_ARITH(uint8_t, 127, ==, 128, 0)
    CHECK_ARITH(uint8_t, 255, ==, 255, 1)
    CHECK_ARITH(uint8_t, 255, ==, 0, 0)

    CHECK_ARITH(uint8_t, 127, !=, 128, 1)
    CHECK_ARITH(uint8_t, 255, !=, 255, 0)
    CHECK_ARITH(uint8_t, 255, !=, 0, 1)

    CHECK_ARITH(uint8_t, 127, <, 128, 1)
    CHECK_ARITH(uint8_t, 255, <, 255, 0)
    CHECK_ARITH(uint8_t, 255, <, 0, 0)

    CHECK_ARITH(uint8_t, 127, <=, 128, 1)
    CHECK_ARITH(uint8_t, 255, <=, 255, 1)
    CHECK_ARITH(uint8_t, 255, <=, 0, 0)

    CHECK_ARITH(uint8_t, 127, >, 128, 0)
    CHECK_ARITH(uint8_t, 255, >, 255, 0)
    CHECK_ARITH(uint8_t, 255, >, 0, 1)

    CHECK_ARITH(uint8_t, 127, >=, 128, 0)
    CHECK_ARITH(uint8_t, 255, >=, 255, 1)
    CHECK_ARITH(uint8_t, 255, >=, 0, 1)

    CHECK_ARITH(uint8_t, 0, &&, 0, 0)
    CHECK_ARITH(uint8_t, 0, &&, 255, 0)
    CHECK_ARITH(uint8_t, 128, &&, 0, 0)
    CHECK_ARITH(uint8_t, 128, &&, 255, 1)

    CHECK_ARITH(uint8_t, 0, ||, 0, 0)
    CHECK_ARITH(uint8_t, 0, ||, 255, 1)
    CHECK_ARITH(uint8_t, 128, ||, 0, 1)
    CHECK_ARITH(uint8_t, 128, ||, 255, 1)

    return 0;
}
