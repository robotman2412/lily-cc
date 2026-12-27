#include "compiler.inc"

static int check_typedef(void) {
    cctx_t      *ctx    = cctx_create();
    cir_scope_t *scope  = cir_scope_create(CIR_SCOPE_GLOBAL, NULL);
    c_type_t     type   = c_type_clone_pointer(C_TYPE_FROM_PRIM(C_PRIM_SINT));
    bool         first  = cir_scope_add_typedef(ctx, scope, "P", (pos_t){0}, c_type_clone(type));
    bool         second = cir_scope_add_typedef(ctx, scope, "P", (pos_t){0}, c_type_clone(type));
    cir_scope_delete(scope);
    int failed = !first || !second || ctx->diagnostics.len || type.extra->refcount != 1;
    if (failed)
        fprintf(stderr, "Repeated typedef did not release its type\n");
    c_type_delete(type);
    cctx_delete(ctx);
    return failed;
}

static int check_initializer(int length) {
    cctx_t       *ctx        = cctx_create();
    c_compiler_t *cc         = c_compiler_create(ctx, c_test_options);
    cir_scope_t  *scope      = cir_scope_create(CIR_SCOPE_GLOBAL, NULL);
    c_type_t      type       = c_type_clone_pointer(C_TYPE_FROM_PRIM(C_PRIM_SINT));
    type.prim                = C_COMP_ARRAY;
    type.extra->length       = length;
    c_ast_init_list_t init   = {0};
    cir_expr_t       *expr   = c_compile_compinit(cc, scope, c_type_clone(type), (pos_t){0}, &init);
    int               failed = !expr || ctx->diagnostics.len || expr->common.type.prim != C_COMP_ARRAY
        || expr->common.type.extra->length != (length == -1 ? 0 : length) || type.extra->length != length;
    if (expr)
        cir_expr_delete(expr);
    cir_scope_delete(scope);
    failed |= type.extra->refcount != 1;
    if (failed)
        fprintf(stderr, "Unexpected initializer result or type reference count for length %d\n", length);
    c_type_delete(type);
    c_compiler_delete(cc);
    cctx_delete(ctx);
    return failed;
}

int main(void) {
    int failed  = check_typedef();
    failed     += check_initializer(-1);
    failed     += check_initializer(4);
    return failed;
}
