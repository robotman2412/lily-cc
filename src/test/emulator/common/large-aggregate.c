// Exceed the eight-copy inline threshold even with eight-byte stores.
int verify(int *values) {
    for (int i = 0; i < 20; i++) {
        if (values[i] != 3 * i + 1)
            return i + 1;
    }
    return 0;
}

int main(void) {
    int values[20] = {1, 4, 7, 10, 13, 16, 19, 22, 25, 28, 31, 34, 37, 40, 43, 46, 49, 52, 55, 58};
    return verify(values);
}
