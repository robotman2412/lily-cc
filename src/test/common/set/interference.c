// SPDX-License-Identifier: MIT

#include "set.h"
#include "testcase.h"

enum { COUNT = 64 };

typedef struct {
    set_t    links;
    unsigned id;
} node_t;

static uint32_t collide(void const *item) {
    return ((node_t const *)item)->id % 3;
}

// Compare both iteration and lookup against a bit per possible neighbor.
static int check(set_t const *links, node_t *nodes, uint64_t expected) {
    uint64_t seen  = 0;
    size_t   count = 0;
    set_foreach(node_t, neighbor, links) {
        TEST_ASSERT(neighbor->id < COUNT);
        uint64_t bit = UINT64_C(1) << neighbor->id;
        TEST_ASSERT(!(seen & bit));
        seen |= bit;
        count++;
    }
    TEST_EXPECT_UINT(count, links->len);
    TEST_ASSERT(seen == expected);
    for (unsigned i = 0; i < COUNT; i++) {
        TEST_ASSERT(set_contains(links, &nodes[i]) == ((expected >> i) & 1));
    }
    TEST_OK();
}

static int exercise(set_vtable_t const *table) {
    node_t nodes[COUNT];
    set_t  active = {.vtable = table};
    for (unsigned i = 0; i < COUNT; i++) {
        nodes[i] = (node_t){.id = i, .links = {.vtable = table}};
        TEST_ASSERT(set_add(&active, &nodes[i]));
        TEST_ASSERT(!set_add(&active, &nodes[i]));
    }
    // A clique models a set of simultaneously live variables.
    set_foreach(node_t, owner, &active) {
        TEST_EXPECT_UINT(set_addall(&owner->links, &active), COUNT);
        TEST_EXPECT_UINT(set_addall(&owner->links, &active), 0u);
        TEST_ASSERT(set_remove(&owner->links, owner));
    }

    uint64_t live = UINT64_MAX;
    for (unsigned step = 0; step < 2 * COUNT; step++) {
        // Simplify in a permuted order and restore in reverse, as in regalloc.
        bool     pop   = step < COUNT;
        unsigned i     = ((pop ? step : 2 * COUNT - 1 - step) * 37) % COUNT;
        node_t  *owner = &nodes[i];
        uint64_t bit   = UINT64_C(1) << i;
        TEST_RETRHOW(check(&owner->links, nodes, live & ~bit));
        set_foreach(node_t, neighbor, &owner->links) {
            if (pop) {
                TEST_ASSERT(set_remove(&neighbor->links, owner));
                TEST_ASSERT(!set_remove(&neighbor->links, owner));
            } else {
                TEST_ASSERT(set_add(&neighbor->links, owner));
            }
        }
        if (pop) {
            TEST_ASSERT(set_remove(&active, owner));
        } else {
            TEST_ASSERT(set_add(&active, owner));
        }
        live ^= bit;
        TEST_RETRHOW(check(&active, nodes, live));
        set_foreach(node_t, remaining, &active) {
            TEST_RETRHOW(check(&remaining->links, nodes, live & ~(UINT64_C(1) << remaining->id)));
        }
    }
    for (unsigned i = 0; i < COUNT; i++) {
        set_clear(&nodes[i].links);
    }
    set_clear(&active);
    TEST_OK();
}

int main(void) {
    TEST_RETRHOW(exercise(&ptr_set_vtable));
    set_vtable_t table = ptr_set_vtable;
    table.val_hash     = collide;
    return exercise(&table);
}
