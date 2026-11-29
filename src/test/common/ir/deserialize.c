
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

static int combinator_roundtrip() {
    char const source[] = "ssa_function <phi>\n"
                          "var %input i32\n"
                          "var %value i32\n"
                          "arg %input\n"
                          "entry %left\n"
                          "code %left\n"
                          "jump (%join)\n"
                          "code %right\n"
                          "jump (%join)\n"
                          "code %other\n"
                          "jump (%join)\n"
                          "code %join\n"
                          "%value = comb %left signext %input, %right zeroext i32'7, %other signext i32'?\n"
                          "return %value\n";
    ir_func_t *func     = ir_func_deserialize_str(source, sizeof(source) - 1, "phi.lily_ir", NULL);
    TEST_ASSERT(func);
    FILE *serialized = tmpfile();
    TEST_ASSERT(serialized);
    ir_func_serialize(func, NULL, serialized);
    TEST_ASSERT(!ferror(serialized));
    rewind(serialized);
    char   text[4096] = {0};
    size_t len        = fread(text, 1, sizeof(text) - 1, serialized);
    TEST_ASSERT(len < sizeof(text) - 1 && !ferror(serialized));
    fclose(serialized);
    TEST_ASSERT(strstr(text, "%value = comb %left signext %input, %right zeroext i32'7, %other signext i32'?\n"));
    ir_func_t *copy = ir_func_deserialize_str(text, len, "phi-roundtrip.lily_ir", NULL);
    TEST_ASSERT(copy);
    TEST_ASSERT(copy->enforce_ssa != 0);
    ir_code_t const *join = map_get(&copy->code_by_name, "join");
    TEST_ASSERT(join);
    ir_insn_t const *comb = (ir_insn_t const *)join->insns.head;
    TEST_ASSERT(comb && comb->type == IR_INSN_COMBINATOR);
    TEST_EXPECT_UINT(comb->combinators_len, 3u);
    TEST_ASSERT(comb->combinators[0].pred == map_get(&copy->code_by_name, "left"));
    TEST_ASSERT(comb->combinators[0].bind.type == IR_OPERAND_TYPE_VAR);
    TEST_EXPECT_STR(comb->combinators[0].bind.var->name, "input");
    TEST_ASSERT(comb->combinators[0].bind.sign == IR_SIGN_SIGNEXT);
    TEST_ASSERT(comb->combinators[1].pred == map_get(&copy->code_by_name, "right"));
    TEST_ASSERT(comb->combinators[1].bind.type == IR_OPERAND_TYPE_CONST);
    TEST_EXPECT_UINT(comb->combinators[1].bind.iconst.constl, 7u);
    TEST_ASSERT(comb->combinators[1].bind.sign == IR_SIGN_ZEROEXT);
    TEST_ASSERT(comb->combinators[2].pred == map_get(&copy->code_by_name, "other"));
    TEST_ASSERT(comb->combinators[2].bind.type == IR_OPERAND_TYPE_UNDEF);
    TEST_ASSERT(comb->combinators[2].bind.undef_type == IR_PRIM_i32);
    TEST_ASSERT(comb->combinators[2].bind.sign == IR_SIGN_SIGNEXT);
    ir_func_delete(copy);
    ir_func_delete(func);
    TEST_OK();
}

static int small_fixes_roundtrip() {
    char const source[] = "ssa_function <dotted.function>\n"
                          "var %..in.put.. i32\nvar %out.put. i32\nvar %ptr i64\n"
                          "frame %buf. i64'16 i64'8\n"
                          "arg i8\narg %..in.put..\narg struct %buf.\narg f64\n"
                          "entry %.entry.\ncode %.entry.\n"
                          "mark_used %..in.put.., struct %buf., (i8 <dotted.symbol>), $scratch\n"
                          "%ptr = alloca i64'16\n"
                          "memset (i8 %buf.), i8'0, i64'16\n"
                          "memset (i8 %buf.), $scratch, $result\n"
                          "%out.put. = mov %..in.put..\nreturn %out.put.\n";
    ir_func_t *func     = ir_func_deserialize_str(source, sizeof(source) - 1, "small-fixes.lily_ir", &profile);
    TEST_ASSERT(func);
    TEST_EXPECT_UINT(func->args_len, 4u);
    TEST_ASSERT(func->args[0].arg_type == IR_FUNCARG_TYPE_IGNORED && func->args[0].ignored_prim == IR_PRIM_i8);
    TEST_EXPECT_INT(func->args[1].var->arg_index, 1);
    TEST_EXPECT_INT(func->args[2].struct_frame->arg_index, 2);
    TEST_ASSERT(func->args[3].arg_type == IR_FUNCARG_TYPE_IGNORED && func->args[3].ignored_prim == IR_PRIM_f64);
    TEST_EXPECT_STR(func->entry->name, ".entry.");
    ir_insn_t const *marker = (ir_insn_t const *)func->entry->insns.head;
    TEST_ASSERT(marker->type == IR_INSN_MARK_USED);
    TEST_EXPECT_UINT(marker->operands_len, 4u);
    TEST_EXPECT_STR(marker->operands[2].mem.base_sym, "dotted.symbol");
    FILE *out = tmpfile();
    TEST_ASSERT(out);
    ir_func_serialize(func, &profile, out);
    TEST_ASSERT(!ferror(out));
    rewind(out);
    char   text[4096];
    size_t len = fread(text, 1, sizeof(text), out);
    TEST_ASSERT(len < sizeof(text) && !ferror(out));
    fclose(out);
    ir_func_t *copy = ir_func_deserialize_str(text, len, "small-fixes-roundtrip.lily_ir", &profile);
    TEST_ASSERT(copy);
    TEST_EXPECT_UINT(copy->args_len, func->args_len);
    TEST_EXPECT_UINT(copy->entry->insns.len, func->entry->insns.len);
    TEST_EXPECT_STR(copy->args[1].var->name, "..in.put..");
    TEST_EXPECT_STR(copy->args[2].struct_frame->name, "buf.");
    TEST_ASSERT(((ir_insn_t *)copy->entry->insns.head)->type == IR_INSN_MARK_USED);
    ir_func_delete(copy);
    ir_func_delete(func);
    TEST_OK();
}

static int return_type_roundtrip() {
    struct {
        char const  *directive;
        char const  *body;
        ir_funcret_t expected;
    } const cases[] = {
        {"", "return", {.type = IR_FUNCRET_NONE}},
        {"rettype i8\n", "return i8'0", {.type = IR_FUNCRET_PRIM, .prim_type = IR_PRIM_i8}},
        {"rettype i16\n", "return i16'0", {.type = IR_FUNCRET_PRIM, .prim_type = IR_PRIM_i16}},
        {"rettype i32\n", "return i32'0", {.type = IR_FUNCRET_PRIM, .prim_type = IR_PRIM_i32}},
        {"rettype i64\n", "return i64'0", {.type = IR_FUNCRET_PRIM, .prim_type = IR_PRIM_i64}},
        {"rettype i128\n", "return i128'0", {.type = IR_FUNCRET_PRIM, .prim_type = IR_PRIM_i128}},
        {"rettype bool\n", "return false", {.type = IR_FUNCRET_PRIM, .prim_type = IR_PRIM_bool}},
        {"rettype f32\n", "return f32'?", {.type = IR_FUNCRET_PRIM, .prim_type = IR_PRIM_f32}},
        {"rettype f64\n", "return f64'?", {.type = IR_FUNCRET_PRIM, .prim_type = IR_PRIM_f64}},
        {"rettype signext i8\n",
         "return i8'0",
         {.type = IR_FUNCRET_PRIM, .prim_type = IR_PRIM_i8, .sign = IR_SIGN_SIGNEXT}},
        {"rettype zeroext bool\n",
         "return false",
         {.type = IR_FUNCRET_PRIM, .prim_type = IR_PRIM_bool, .sign = IR_SIGN_ZEROEXT}},
        {"rettype struct i64'16 i64'8\nframe %ret i64'16 i64'8\n",
         "return struct %ret",
         {.type = IR_FUNCRET_STRUCT, .struct_type = {.size = 16, .align = 8}}},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
        char source[256];
        snprintf(
            source,
            sizeof(source),
            "function <rettype>\n%sentry %%e\ncode %%e\n%s\n",
            cases[i].directive,
            cases[i].body
        );
        ir_func_t *func = ir_func_deserialize_str(source, strlen(source), "rettype.lily_ir", NULL);
        TEST_ASSERT(func, "%s", cases[i].directive);
        FILE *out = tmpfile();
        TEST_ASSERT(out);
        ir_func_serialize(func, NULL, out);
        TEST_ASSERT(!ferror(out));
        fseek(out, 0, SEEK_SET);
        char   text[4096] = {0};
        size_t len        = fread(text, 1, sizeof(text) - 1, out);
        TEST_ASSERT(len < sizeof(text) - 1 && !ferror(out));
        fclose(out);
        if (cases[i].expected.type == IR_FUNCRET_NONE) {
            TEST_ASSERT(!strstr(text, "    rettype "));
        } else {
            TEST_ASSERT(strstr(text, "    rettype "));
        }
        ir_func_t *copy = ir_func_deserialize_str(text, len, "rettype-roundtrip.lily_ir", NULL);
        TEST_ASSERT(copy);
        ir_funcret_t actual[] = {func->rettype, copy->rettype};
        for (size_t j = 0; j < 2; j++) {
            TEST_ASSERT(actual[j].type == cases[i].expected.type);
            if (actual[j].type == IR_FUNCRET_PRIM) {
                TEST_ASSERT(actual[j].prim_type == cases[i].expected.prim_type);
                TEST_ASSERT(actual[j].sign == cases[i].expected.sign);
            } else if (actual[j].type == IR_FUNCRET_STRUCT) {
                TEST_EXPECT_UINT(actual[j].struct_type.size, cases[i].expected.struct_type.size);
                TEST_EXPECT_UINT(actual[j].struct_type.align, cases[i].expected.struct_type.align);
            }
        }
        ir_func_delete(copy);
        ir_func_delete(func);
    }
    TEST_OK();
}

static int check_memory_bases(ir_func_t const *func) {
    ir_membase_t const kinds[] = {
        IR_MEMBASE_ABS,
        IR_MEMBASE_SYM,
        IR_MEMBASE_FRAME,
        IR_MEMBASE_CODE,
        IR_MEMBASE_VAR,
        IR_MEMBASE_REG,
        IR_MEMBASE_REG,
    };
    int64_t const    offsets[] = {0, 8, -8};
    ir_insn_t const *insn      = (ir_insn_t const *)func->entry->insns.head;
    for (size_t i = 0; i < sizeof(kinds) / sizeof(*kinds); i++) {
        for (size_t j = 0; j < sizeof(offsets) / sizeof(*offsets); j++) {
            TEST_ASSERT(insn && insn->type == IR_INSN_LOAD);
            TEST_ASSERT(insn->returns[0].type == IR_RETVAL_TYPE_REG);
            TEST_EXPECT_UINT(insn->returns[0].dest_regno, 4u);
            ir_memref_t const *mem = &insn->operands[0].mem;
            TEST_ASSERT(mem->data_type == IR_PRIM_i32);
            TEST_ASSERT(mem->base_type == kinds[i]);
            TEST_EXPECT_INT(mem->offset, offsets[j] + (i == 0 ? 4096 : 0));
            switch (mem->base_type) {
                case IR_MEMBASE_ABS: break;
                case IR_MEMBASE_SYM: TEST_EXPECT_STR(mem->base_sym, "global.symbol"); break;
                case IR_MEMBASE_FRAME: TEST_ASSERT(mem->base_frame == map_get(&func->frame_by_name, "frame")); break;
                case IR_MEMBASE_CODE: TEST_ASSERT(mem->base_code == map_get(&func->code_by_name, "target")); break;
                case IR_MEMBASE_VAR: TEST_ASSERT(mem->base_var == map_get(&func->var_by_name, "ptr")); break;
                case IR_MEMBASE_REG: TEST_EXPECT_UINT(mem->base_regno, (regno_t)(i == 5 ? 3 : 0)); break;
            }
            insn = (ir_insn_t const *)insn->node.next;
        }
    }
    TEST_ASSERT(insn && insn->type == IR_INSN_RETURN);
    TEST_ASSERT(!insn->node.next);
    TEST_OK();
}

static int memory_bases_roundtrip() {
    char const source[] = "function <memory_bases>\n"
                          "var %ptr i64\n"
                          "arg %ptr\n"
                          "frame %frame i64'32 i64'8\n"
                          "entry %entry\n"
                          "code %entry\n"
                          "$result = load (i32 i64'4096)\n"
                          "$result = load (i32 i64'4104)\n"
                          "$result = load (i32 i64'4088)\n"
                          "$result = load (i32 <global.symbol>)\n"
                          "$result = load (i32 <global.symbol> + i64'8)\n"
                          "$result = load (i32 <global.symbol> - i64'8)\n"
                          "$result = load (i32 %frame)\n"
                          "$result = load (i32 %frame + i64'8)\n"
                          "$result = load (i32 %frame - i64'8)\n"
                          "$result = load (i32 %target)\n"
                          "$result = load (i32 %target + i64'8)\n"
                          "$result = load (i32 %target - i64'8)\n"
                          "$result = load (i32 %ptr)\n"
                          "$result = load (i32 %ptr + i64'8)\n"
                          "$result = load (i32 %ptr - i64'8)\n"
                          "$result = load (i32 $scratch)\n"
                          "$result = load (i32 $scratch + i64'8)\n"
                          "$result = load (i32 $scratch - i64'8)\n"
                          "$result = load (i32 $zero)\n"
                          "$result = load (i32 $zero + i64'8)\n"
                          "$result = load (i32 $zero - i64'8)\n"
                          "return\n"
                          "code %target\n"
                          "return\n";
    ir_func_t *func     = ir_func_deserialize_str(source, sizeof(source) - 1, "memory-bases.lily_ir", &profile);
    TEST_ASSERT(func);
    TEST_RETRHOW(check_memory_bases(func));
    FILE *out = tmpfile();
    TEST_ASSERT(out);
    ir_func_serialize(func, &profile, out);
    TEST_ASSERT(!ferror(out));
    fseek(out, 0, SEEK_SET);
    char   text[4096] = {0};
    size_t len        = fread(text, 1, sizeof(text) - 1, out);
    TEST_ASSERT(len < sizeof(text) - 1 && !ferror(out));
    fclose(out);
    TEST_ASSERT(strstr(text, "(i32 $scratch)"));
    TEST_ASSERT(strstr(text, "(i32 $scratch + i64'8)"));
    TEST_ASSERT(strstr(text, "(i32 $zero)"));
    ir_func_t *copy = ir_func_deserialize_str(text, len, "memory-bases-roundtrip.lily_ir", &profile);
    TEST_ASSERT(copy);
    TEST_RETRHOW(check_memory_bases(copy));
    ir_func_delete(copy);
    ir_func_delete(func);
    TEST_OK();
}

static int operand_preferences_roundtrip() {
    char const source[]
        = "function <preferences>\n"
          "var %small i8\narg %small\nframe %frame i64'8 i64'8\n"
          "entry %entry\ncode %entry\n"
          "call (<callee>), signext %small, zeroext i8'7, signext i8'?, zeroext $scratch, signext true, struct %frame\n"
          "return\n";
    ir_sign_t const signs[] = {
        IR_SIGN_AGNOSTIC,
        IR_SIGN_SIGNEXT,
        IR_SIGN_ZEROEXT,
        IR_SIGN_SIGNEXT,
        IR_SIGN_ZEROEXT,
        IR_SIGN_SIGNEXT,
        IR_SIGN_AGNOSTIC,
    };
    ir_func_t *func = ir_func_deserialize_str(source, sizeof(source) - 1, "preferences.lily_ir", &profile);
    TEST_ASSERT(func);
    FILE *out = tmpfile();
    TEST_ASSERT(out);
    ir_func_serialize(func, &profile, out);
    TEST_ASSERT(!ferror(out));
    fseek(out, 0, SEEK_SET);
    char   text[4096] = {0};
    size_t len        = fread(text, 1, sizeof(text) - 1, out);
    TEST_ASSERT(len < sizeof(text) - 1 && !ferror(out));
    fclose(out);
    TEST_ASSERT(strstr(
        text,
        "call (<callee>), signext %small, zeroext i8'7, signext i8'?, zeroext $scratch, signext true, struct %frame\n"
    ));
    ir_func_t *copy = ir_func_deserialize_str(text, len, "preferences-roundtrip.lily_ir", &profile);
    TEST_ASSERT(copy);
    ir_func_t const *functions[] = {func, copy};
    for (size_t i = 0; i < 2; i++) {
        ir_insn_t const *call = (ir_insn_t const *)functions[i]->entry->insns.head;
        TEST_ASSERT(call->type == IR_INSN_CALL);
        TEST_EXPECT_UINT(call->operands_len, sizeof(signs) / sizeof(*signs));
        for (size_t j = 0; j < sizeof(signs) / sizeof(*signs); j++) {
            TEST_ASSERT(call->operands[j].sign == signs[j]);
        }
    }
    ir_func_delete(copy);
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
        "rettype i32\nrettype i32\nentry %e\ncode %e\nreturn\n",
        "rettype signext f32\nentry %e\ncode %e\nreturn\n",
        "rettype zeroext f64\nentry %e\ncode %e\nreturn\n",
        "rettype struct i64'16 i64'0\nentry %e\ncode %e\nreturn\n",
        "rettype struct i64'16 i64'3\nentry %e\ncode %e\nreturn\n",
        "rettype struct i64'15 i64'8\nentry %e\ncode %e\nreturn\n",
        "rettype struct i64'-1 i64'1\nentry %e\ncode %e\nreturn\n",
        "rettype struct i128'0x10000000000000000 i64'8\nentry %e\ncode %e\nreturn\n",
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
        "frame %f i64'8 i64'0\nentry %e\ncode %e\nreturn\n",
        "frame %f i64'8 i64'3\nentry %e\ncode %e\nreturn\n",
        "frame %f i64'3 i64'2\nentry %e\ncode %e\nreturn\n",
        "frame %f i64'-1 i64'1\nentry %e\ncode %e\nreturn\n",
        "frame %f i128'0x10000000000000000 i64'1\nentry %e\ncode %e\nreturn\n",
        "frame %f i64'0 i128'0x10000000000000000\nentry %e\ncode %e\nreturn\n",
        "entry %e\ncode %e\n$result = load (i32 i128'0x10000000000000000)\n",
        "entry %e\ncode %e\n$result = load (i32 i128'-18446744073709551616)\n",
        "frame %f i64'8 i64'8\nentry %e\ncode %e\n$result = load (i32 %f + i128'0x10000000000000000)\n",
        "frame %f i64'8 i64'8\nentry %e\ncode %e\nmemset (i8 %f), i32'1, i8'4\n",
        "frame %f i64'8 i64'8\nentry %e\ncode %e\nmemset (i8 %f), i8'0, true\n",
        "frame %f i64'8 i64'8\narg struct %f\narg struct %f\nentry %e\ncode %e\nreturn\n",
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
    TEST_RETRHOW(combinator_roundtrip());
    TEST_RETRHOW(small_fixes_roundtrip());
    TEST_RETRHOW(return_type_roundtrip());
    TEST_RETRHOW(memory_bases_roundtrip());
    TEST_RETRHOW(operand_preferences_roundtrip());
    TEST_RETRHOW(invalid());
#if !defined NDEBUG && defined __GNUC__
    TEST_EXPECT_UINT(lilycc_total_alloc, before);
#endif
    TEST_OK();
}
