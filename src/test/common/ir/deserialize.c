
// SPDX-FileCopyrightText: 2024-2025 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "compiler.h"
#include "ir.h"
#include "ir_serialization.h"
#include "ir_tokenizer.h"
#include "lilycc_malloc.h"
#include "testcase.h"
#include "tokenizer.h"

#include <stdio.h>



static char const *const       reg_names[] = {"zero", "first", "second", "scratch", "result"};
static backend_profile_t const profile     = {.gpr_count = 5, .gpr_names = reg_names};

static int basic() {
    // clang-format off
    char const src[] =
    "function <test_ir_deserialize>\n"
    "    var %a i32\n"
    "    var %b i32\n"
    "    var %c bool\n"
    "    entry %code0\n"
    "code %code0\n"
    "    %b = add %a, i32'-3\n"
    "    %c = seqz %b\n"
    "    branch (%code1), %c\n"
    "    return %b\n"
    "code %code1\n"
    "    return i32'1\n"
    ;
    // clang-format on

    // Create tokenizer context.
    cctx_t      *cctx    = cctx_create();
    srcfile_t   *srcfile = srcfile_create(cctx, "<test_ir_deserialize>.lily_ir", src, sizeof(src) - 1);
    tokenizer_t *tctx    = ir_tkn_create(srcfile);

    // Try to deserialize this function.
    ir_func_t *func = ir_func_deserialize(tctx, NULL);
    if (func) {
        // printf("\n");
        // ir_func_serialize(func, stdout);
        ir_func_delete(func);
    }

    // Report errors.
    if (cctx->diagnostics.len) {
        diagnostic_t const *diag = (diagnostic_t const *)cctx->diagnostics.head;
        printf("\n");
        while (diag) {
            print_diagnostic(diag, stderr);
            diag = (diagnostic_t const *)diag->node.next;
        }
        tkn_ctx_delete(tctx);
        cctx_delete(cctx);
        TEST_FAIL();
    }

    // Clean up.
    tkn_ctx_delete(tctx);
    cctx_delete(cctx);

    TEST_OK();
}

static int typed_ast() {
    char const   source[] = "function <typed>\n"
                            "var %a i32\n"
                            "frame %frame i64'32 i64'8\n"
                            "arg struct %frame\n"
                            "entry %entry\n"
                            "code %entry\n"
                            "$scratch = mov i32'4\n"
                            "%a = mov $scratch\n"
                            "$result = load (i32 i64'42)\n"
                            "store (i32 %frame - i64'8), %a\n"
                            "struct %frame = call (<callee>), struct %frame, $scratch\n"
                            "return struct %frame";
    cctx_t      *cctx     = cctx_create();
    srcfile_t   *file     = srcfile_create(cctx, "typed.lily_ir", source, sizeof(source) - 1);
    tokenizer_t *from     = ir_tkn_create(file);
    ir_func_t   *func     = ir_func_deserialize(from, &profile);
    TEST_ASSERT(func);
    TEST_EXPECT_UINT(cctx->n_err, 0u);
    TEST_EXPECT_UINT(func->args_len, 1u);
    TEST_ASSERT(func->args[0].arg_type == IR_FUNCARG_TYPE_STRUCT);
    TEST_EXPECT_STR(func->args[0].struct_frame->name, "frame");
    TEST_EXPECT_UINT(func->entry->insns.len, 6u);
    ir_insn_t *insn = (ir_insn_t *)func->entry->insns.head;
    TEST_ASSERT(insn->returns[0].type == IR_RETVAL_TYPE_REG);
    TEST_EXPECT_UINT(insn->returns[0].dest_regno, 3u);
    insn = (ir_insn_t *)insn->node.next;
    TEST_ASSERT(insn->operands[0].type == IR_OPERAND_TYPE_REG);
    TEST_EXPECT_UINT(insn->operands[0].regno, 3u);
    insn = (ir_insn_t *)insn->node.next;
    TEST_ASSERT(insn->type == IR_INSN_LOAD);
    TEST_ASSERT(insn->operands[0].mem.base_type == IR_MEMBASE_ABS);
    TEST_EXPECT_INT(insn->operands[0].mem.offset, 42);
    insn = (ir_insn_t *)insn->node.next;
    TEST_ASSERT(insn->type == IR_INSN_STORE);
    TEST_ASSERT(insn->operands[0].mem.base_type == IR_MEMBASE_FRAME);
    TEST_EXPECT_INT(insn->operands[0].mem.offset, -8);
    insn = (ir_insn_t *)insn->node.next;
    TEST_ASSERT(insn->type == IR_INSN_CALL);
    TEST_ASSERT(insn->returns[0].type == IR_RETVAL_TYPE_STRUCT);
    TEST_EXPECT_STR(insn->operands[0].mem.base_sym, "callee");
    TEST_ASSERT(insn->operands[1].type == IR_OPERAND_TYPE_STRUCT);
    TEST_EXPECT_STR(insn->operands[1].struct_frame->name, "frame");
    // Register spellings emitted by the serializer parse through the same profile.
    FILE *serialized = tmpfile();
    TEST_ASSERT(serialized);
    ir_func_serialize(func, &profile, serialized);
    TEST_ASSERT(!ferror(serialized));
    rewind(serialized);
    char   text[4096];
    size_t len = fread(text, 1, sizeof(text), serialized);
    TEST_ASSERT(len < sizeof(text) && !ferror(serialized));
    fclose(serialized);
    ir_func_t *copy = ir_func_deserialize_str(text, len, "roundtrip.lily_ir", &profile);
    TEST_ASSERT(copy);
    ir_insn_t const *first = (ir_insn_t const *)copy->entry->insns.head;
    TEST_EXPECT_UINT(first->returns[0].dest_regno, 3u);
    TEST_EXPECT_UINT(copy->entry->insns.len, func->entry->insns.len);
    ir_func_delete(copy);

    // The AST and tokenizer have been freed; the resulting IR owns its names.
    tkn_ctx_delete(from);
    cctx_delete(cctx);
    TEST_EXPECT_STR(insn->operands[0].mem.base_sym, "callee");
    ir_func_delete(func);
    TEST_OK();
}

static int invalid() {
    char const *cases[] = {
        "var %a i32\nentry %e\ncode %e\n%a = mov %missing\n",
        "var %a i32\nentry %e\ncode %e\n%missing = mov %a\n",
        "var %a i32\nentry %e\ncode %e\n%a = load (%missing)\n",
        "entry %missing\ncode %e\nreturn\n",
        "entry %e\ncode %e\ncall\n",
        "var %a i32\nentry %e\ncode %e\n%a = comb\n",
        "frame %f i64'8 i64'8\nentry %e\ncode %e\n$first = add struct %f, $second\n",
        "frame %f i64'8 i64'8\nentry %e\ncode %e\nstruct %f = mov $second\n",
        "entry %e\ncode %e\nstruct %missing = call (<f>)\n",
        "var %a i32\nentry %e\ncode %e\n%a = add i32'1\n",
        "var %a i32\nentry %e\ncode %e\n%a = mov (%e)\n",
        "return\nentry %e\ncode %e\n",
        "entry %e\ncode %e\nreturn %a,\n",
        "var %a i32\nentry %e\ncode %e\n%a = comb %missing i32'1\n",
        "var %a i32\nentry %e\ncode %e\n%a = comb %e %missing\n",
        "var %a i32\nvar %a i64\nentry %e\ncode %e\nreturn\n",
        "entry %e\ncode %e\n$65536 = mov i32'1\n",
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
        char source[512];
        snprintf(source, sizeof(source), "function <invalid>\n%s", cases[i]);
        cctx_t      *cctx = cctx_create();
        tokenizer_t *from = ir_tkn_create(srcfile_create(cctx, "invalid.lily_ir", source, strlen(source)));
        ir_func_t   *func = ir_func_deserialize(from, &profile);
        TEST_ASSERT(!func, "%s", cases[i]);
        TEST_ASSERT(cctx->n_err > 0, "%s", cases[i]);
        tkn_ctx_delete(from);
        cctx_delete(cctx);
    }
    TEST_OK();
}

int main() {
#if !defined NDEBUG && defined __GNUC__
    size_t before = lilycc_total_alloc;
#endif
    TEST_RETRHOW(basic());
    TEST_RETRHOW(typed_ast());
    TEST_RETRHOW(invalid());
#if !defined NDEBUG && defined __GNUC__
    TEST_EXPECT_UINT(lilycc_total_alloc, before);
#endif
    TEST_OK();
}
