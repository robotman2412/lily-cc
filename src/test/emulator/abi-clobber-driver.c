// GCC RV64D harness. Naked functions keep GCC from restoring the poisoned registers.
// Use Lily-CC register numbers, with f0..f31 numbered 32..63.
#define GPR(n) "li x" #n ", (0xcccccc00 | " #n ")\n"
#define FPR(n) "li t1, (0xcccccc00 | (32 + " #n "))\nfmv.d.x f" #n ", t1\n"

__attribute__((naked)) unsigned long clobber(void) {
    // clang-format off
    __asm__(
        "addi sp, sp, -16\n"
        "sd ra, 0(sp)\n"
        // ft0-ft7, fa0-fa7, ft8-ft11
        FPR(0) FPR(1) FPR(2) FPR(3) FPR(4) FPR(5) FPR(6) FPR(7)
        FPR(10) FPR(11) FPR(12) FPR(13) FPR(14) FPR(15) FPR(16) FPR(17)
        FPR(28) FPR(29) FPR(30) FPR(31)
        // ra, t0-t2, a0-a7, t3-t6
        GPR(1) GPR(5) GPR(6) GPR(7)
        GPR(10) GPR(11) GPR(12) GPR(13) GPR(14) GPR(15) GPR(16) GPR(17)
        GPR(28) GPR(29) GPR(30) GPR(31)
        // One register must carry the jump target. Alternate it between runs.
        "ld " JUMP_REG ", 0(sp)\n"
        "addi sp, sp, 16\n"
        "jr " JUMP_REG "\n"
    );
    // clang-format on
}

struct large {
    long words[12];
};

long          scalar(long);
long          pointer(long *);
unsigned long expression(unsigned long);
long          arguments(long, long, long, long, long, long, long, long);
long          pressure(long, long, long, long, long, long, long, long, long, long);
long          repeated(long, long);
long          by_value(struct large);
struct large  hidden_return(struct large);

int main(int argc, char **argv) {
    if (argc != 2)
        return 100;
    struct large x;
    for (int i = 0; i < 12; i++) x.words[i] = 100 + i;
    switch (argv[1][0]) {
        case 's': return scalar(13) != 94;
        case 'p': return pointer(x.words) != 109 || x.words[1] != 109;
        case 'e': return expression(13) != (226UL ^ 0xcccccc0aUL);
        case 'a': return arguments(1, 2, 3, 4, 5, 6, 7, 8) != 204;
        case 't': return pressure(1, 2, 3, 4, 5, 6, 7, 8, 9, 10) != 385;
        case 'r': return repeated(7, 4) != 73;
        case 'b': return by_value(x) != 211;
        case 'h': {
            struct large result = hidden_return(x);
            for (int i = 0; i < 12; i++) {
                if (result.words[i] != 100 + i)
                    return i + 1;
            }
            return 0;
        }
        default: return 101;
    }
}
