#include "compiler.inc"

static int check(char const *source, c_prim_t expected) {
    cctx_t           *ctx    = cctx_create();
    srcfile_t        *src    = srcfile_create(ctx, "<return>", source, strlen(source));
    c_compiler_t     *cc     = c_compiler_create(ctx, c_test_options);
    c_parser_t       *parser = c_parser_create(cc, c_tokenizer_create(cc, src, false));
    c_ast_def_list_t *ast    = c_parse(parser);
    cir_trans_unit_t *cir    = ctx->diagnostics.len ? NULL : c_compile(cc, ast);
    int               failed = 1;
    if (!c_compiler_test_diagnostics(ctx) && cir && cir->units.len == 1 && cir->units.arr[0]->tag == CIR_UNIT_FUNC) {
        vec_cir_stmt_t body = cir->units.arr[0]->func->body;
        while (body.len && body.arr[body.len - 1]->tag == CIR_STMT_STMTS) {
            body = body.arr[body.len - 1]->stmts->stmts;
        }
        if (body.len && body.arr[body.len - 1]->tag == CIR_STMT_RETURN) {
            cir_expr_t *value = body.arr[body.len - 1]->return_stmt->value;
            failed            = !value || value->common.type.prim != expected;
        }
    }
    if (failed)
        fprintf(stderr, "Missing return conversion in %s\n", source);
    if (cir)
        cir_trans_unit_delete(cir);
    c_ast_def_list_delete(ast);
    c_parser_delete(parser);
    c_compiler_delete(cc);
    cctx_delete(ctx);
    return failed;
}

int main(void) {
    int failed  = check("unsigned char narrow(int x) { return x; }", C_PRIM_UCHAR);
    failed     += check("long wide(unsigned x) { return x; }", C_PRIM_SLONG);
    failed     += check("long nested(int x) { { { return x; } } }", C_PRIM_SLONG);
    failed     += check("int *pointer(void) { return 0; }", C_COMP_POINTER);
    return failed;
}
