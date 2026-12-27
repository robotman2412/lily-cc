// Compiled by Lily-CC. The GCC driver supplies the inputs and checks the results.
unsigned long clobber(void);

struct large {
    long words[12];
};

long scalar(long x) {
    long value = x * 7 + 3;
    clobber();
    return value;
}

long pointer(long *p) {
    clobber();
    p[1] = p[0] + 9;
    return p[1];
}

unsigned long expression(unsigned long x) {
    // The helper returns the poison value for a0 (x10).
    return (x * 17 + 5) ^ clobber();
}

long arguments(long a, long b, long c, long d, long e, long f, long g, long h) {
    clobber();
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h;
}

long pressure(long a, long b, long c, long d, long e, long f, long g, long h, long i, long j) {
    clobber();
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h + 9 * i + 10 * j;
}

long repeated(long x, long y) {
    clobber();
    long sum = x + y;
    clobber();
    return sum * x - y;
}

long by_value(struct large x) {
    clobber();
    return x.words[0] + x.words[11];
}

struct large hidden_return(struct large x) {
    clobber();
    return x;
}
