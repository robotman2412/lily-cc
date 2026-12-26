int walk(int limit) {
    int trace = 0;
    for (int i = 0; i < limit; i++) {
        if (i == 1)
            continue;
        int j = 0;
        do {
            j++;
            if (j == 2)
                continue;
            if (i == 2 && j == 3)
                break;
            trace = trace * 10 + i + j;
            if (i == 3)
                return trace;
        } while (j < 3);
    }
    return trace;
}

int branches(int gate) {
    int hits = 0;
    if (gate && ++hits)
        hits += 2;
    if (gate || ++hits)
        hits += 4;
    return hits;
}

int main(void) {
    if (walk(0) != 0)
        return 1;
    if (walk(1) != 13)
        return 2;
    if (walk(3) != 133)
        return 3;
    if (walk(8) != 1334)
        return 4;
    if (branches(0) != 5)
        return 5;
    if (branches(1) != 7)
        return 6;
    return 0;
}
