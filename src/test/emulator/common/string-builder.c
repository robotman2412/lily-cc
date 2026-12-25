
#include "polyfill.h"



struct string_builder {
    char  *buffer;
    size_t length;
};

void string_append(struct string_builder *builder, char *append) {
    size_t append_len = strlen(append);
    void  *mem        = realloc(builder->buffer, builder->length + append_len + 1);
    if (!mem) {
        exit(1);
    }
    builder->buffer = mem;
    memcpy(builder->buffer + builder->length, append, append_len);
    builder->length                  += append_len;
    builder->buffer[builder->length]  = 0;
}

int main() {
    struct string_builder builder = {};

    string_append(&builder, "This C-string\n");
    print_str(builder.buffer);
    string_append(&builder, "That C-string\n");
    print_str(builder.buffer);
    string_append(&builder, "");
    print_str(builder.buffer);

    free(builder.buffer);
    return 0;
}
