
// SPDX-FileCopyrightText: 2026 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "compiler.inc"

static int check_static_assert(char const *source, bool expect_error, char const *message) {
    cctx_t       *cctx   = cctx_create();
    srcfile_t    *src    = srcfile_create(cctx, "<c_compile_static_assert>", source, strlen(source));
    c_compiler_t *cc     = c_compiler_create(cctx, c_test_options);
    tokenizer_t  *tkn    = c_tokenizer_create(cc, src, false);
    c_parser_t   *parser = c_parser_create(cc, tkn);
    int           res    = 1;

    c_ast_def_list_t *ast = c_parse(parser);
    if (c_compiler_test_diagnostics(cctx)) {
        goto cleanup;
    }

    cir_trans_unit_t *cir = c_compile(cc, ast);
    bool             error = false;
    bool             found_message = message == NULL;
    dlist_foreach_node(diagnostic_t, diag, &cctx->diagnostics) {
        if (diag->lvl == DIAG_ERR) {
            error = true;
            if (message && strstr(diag->msg, message)) {
                found_message = true;
            }
        }
    }
    // Successful assertions must not produce warnings either.
    if (error == expect_error && found_message && (expect_error || !cctx->diagnostics.len)) {
        res = 0;
    } else {
        test_failure_message(__FILE_NAME__, __LINE__, NULL, "%s", source);
        test_failure_context("Expected %s", expect_error ? "an error" : "no diagnostics");
        if (!found_message) {
            test_failure_context("Expected error containing: %s", message);
        }
        c_compiler_test_diagnostics(cctx);
    }
    if (cir) {
        cir_trans_unit_delete(cir);
    }

cleanup:
    c_ast_def_list_delete(ast);
    c_parser_delete(parser);
    c_compiler_delete(cc);
    cctx_delete(cctx);
    return res;
}

int main() {
    int failed = 0;

    // Nonzero constants and folded expressions pass, with or without a message.
    failed += check_static_assert("static_assert(1);", false, NULL);
    failed += check_static_assert("static_assert(-1);", false, NULL);
    failed += check_static_assert("static_assert(2 + 3 == 5, \"arithmetic\");", false, NULL);
    failed += check_static_assert("static_assert(sizeof(char) == 1);", false, NULL);
    failed += check_static_assert("_Static_assert(1, \"legacy spelling\");", false, NULL);

    // Zero constants fail, and the supplied message must appear in the error.
    failed += check_static_assert("static_assert(0);", true, NULL);
    failed += check_static_assert("static_assert(2 + 3 == 6);", true, NULL);
    failed += check_static_assert("static_assert(0, \"assertion marker\");", true, "assertion marker");
    failed += check_static_assert("_Static_assert(0, \"legacy marker\");", true, "legacy marker");

    // Assertions also work inside a function, and reject runtime conditions.
    failed += check_static_assert("void f(void) { static_assert(1); }", false, NULL);
    failed += check_static_assert("void f(void) { static_assert(0); }", true, NULL);
    failed += check_static_assert("int value; static_assert(value);", true, NULL);

    return failed;
}
