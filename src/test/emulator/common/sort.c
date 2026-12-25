
#include "polyfill.h"



void merge_sort(int *array, int *aux, size_t length) {
    if (length == 1) {
        return;
    } else if (length == 2) {
        if (array[0] > array[1]) {
            int tmp  = array[0];
            array[0] = array[1];
            array[1] = tmp;
        }
        return;
    }

    size_t midpoint = length / 2;
    merge_sort(array, aux, midpoint);
    merge_sort(array + midpoint, aux + midpoint, length - midpoint);

    int   *left       = array;
    size_t left_len   = midpoint;
    size_t left_used  = 0;
    int   *right      = array + midpoint;
    size_t right_len  = length - midpoint;
    size_t right_used = 0;

    size_t produced = 0;
    while (left_used < left_len && right_used < right_len) {
        if (left[left_used] <= right[right_used]) {
            aux[produced] = left[left_used];
            left_used++;
        } else {
            aux[produced] = right[right_used];
            right_used++;
        }
        produced++;
    }

    while (left_used < left_len) {
        aux[produced] = left[left_used];
        left_used++;
        produced++;
    }

    while (right_used < right_len) {
        aux[produced] = right[right_used];
        right_used++;
        produced++;
    }

    memcpy(array, aux, length * sizeof(int));
}

int main() {
    size_t length = 10;
    int   *array  = calloc(length, sizeof(int));

    printf("Original:\n");
    for (size_t i = 0; i < length; i++) {
        array[i] = rand() % 1000;
        printf("  %d\n", array[i]);
    }

    printf("Now sorting...\n");
    int *aux = calloc(length, sizeof(int));
    merge_sort(array, aux, length);
    free(aux);

    printf("Sorted:\n");
    for (size_t i = 0; i < length; i++) {
        printf("  %d\n", array[i]);
    }

    free(array);
    return 0;
}
