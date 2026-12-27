// Keep the caller in a separate GCC translation unit to exercise the RV64 ABI.
#include <stdio.h>
#include <string.h>

unsigned char narrow(int x);
long          wide(unsigned x);

static int check_narrow(int x, long expected) {
    // Widen immediately so a byte-sized store cannot mask a bad return register.
    long actual = narrow(x);
    if (actual == expected)
        return 0;
    fprintf(stderr, "narrow(%d) returned %ld, expected %ld\n", x, actual, expected);
    return 1;
}

static int check_wide(unsigned x, long expected) {
    long actual = wide(x);
    if (actual == expected)
        return 0;
    fprintf(stderr, "wide(%#x) returned %ld, expected %ld\n", x, actual, expected);
    return 1;
}

int main(int argc, char **argv) {
    if (argc != 2)
        return 100;
    int failed = 0;
    if (!strcmp(argv[1], "narrow")) {
        failed += check_narrow(127, 127);
        failed += check_narrow(128, 128);
        failed += check_narrow(256, 0);
        failed += check_narrow(511, 255);
        failed += check_narrow(-1, 255);
    } else if (!strcmp(argv[1], "wide")) {
        failed += check_wide(0, 0);
        failed += check_wide(0x7fffffffu, 2147483647L);
        failed += check_wide(0x80000000u, 2147483648L);
        failed += check_wide(0xffffffffu, 4294967295L);
    } else {
        return 100;
    }
    return failed;
}
