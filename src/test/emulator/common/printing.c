
#include "polyfill.h"

int main(int argc, char **argv) {
    print_str("ABCD\n");
    char *p = "DEFG\n";
    print_str(p);
    print_str("argc: ");
    fmt_int(argc);
    print_char('\n');

    for (int i = 0; i < argc; i++) {
        print_str("argc[");
        fmt_int(i);
        print_str("]: ");
        print_str(argv[i]);
        print_char('\n');
    }

    return 0;
}
