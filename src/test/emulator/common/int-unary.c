int unary(int x, unsigned u, unsigned char byte) {
    if (+x != -37)
        return __LINE__;
    if (-x != 37)
        return __LINE__;
    if (~x != 36)
        return __LINE__;
    if (!x || (!!x) != 1 || (!0) != 1)
        return __LINE__;
    if (-u != 0x7fffffffu)
        return __LINE__;
    if (~u != 0x7ffffffeu)
        return __LINE__;
    if (-byte != -255)
        return __LINE__;
    if (~byte != -256)
        return __LINE__;
    if (x++ != -37)
        return __LINE__;
    if (++x != -35)
        return __LINE__;
    if (x-- != -35)
        return __LINE__;
    if (--x != -37)
        return __LINE__;
    if (++byte != 0)
        return __LINE__;
    if (byte-- != 0)
        return __LINE__;
    if (byte != 255)
        return __LINE__;
    return 0;
}

int main(void) {
    return unary(-37, 0x80000001u, 255);
}
