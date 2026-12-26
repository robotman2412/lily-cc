struct node {
    struct node *prev;
    struct node *next;
    int          value;
};

void insert_after(struct node *at, struct node *item) {
    item->prev     = at;
    item->next     = at->next;
    at->next->prev = item;
    at->next       = item;
}

void unlink_node(struct node *item) {
    item->prev->next = item->next;
    item->next->prev = item->prev;
}

// The sentinel must be reached after exactly count steps in either direction.
int check(struct node *root, int count, int forward, int backward) {
    struct node *left  = root;
    struct node *right = root;
    int          f     = 0;
    int          b     = 0;
    for (int i = 0; i < count; i++) {
        left  = left->next;
        right = right->prev;
        if (left == root || right == root)
            return 0;
        f = f * 10 + left->value;
        b = b * 10 + right->value;
    }
    return left->next == root && right->prev == root && f == forward && b == backward;
}

int main(void) {
    struct node root, a, b, c;
    root.next = &root;
    root.prev = &root;
    a.value   = 1;
    b.value   = 2;
    c.value   = 3;
    insert_after(&root, &a);
    if (!check(&root, 1, 1, 1))
        return 1;
    insert_after(&a, &c);
    insert_after(&a, &b);
    if (!check(&root, 3, 123, 321))
        return 2;
    unlink_node(&b);
    if (!check(&root, 2, 13, 31))
        return 3;
    insert_after(&root, &b);
    if (!check(&root, 3, 213, 312))
        return 4;
    unlink_node(&c);
    unlink_node(&b);
    if (!check(&root, 1, 1, 1))
        return 5;
    unlink_node(&a);
    if (!check(&root, 0, 0, 0))
        return 6;
    return 0;
}
