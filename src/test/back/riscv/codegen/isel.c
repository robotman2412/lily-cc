#include "backend.h"
#include "codegen.h"
#include "ir.h"
#include "ir_serialization.h"
#include "ir_types.h"
#include "rv_backend.h"
#include "testcase.h"



int main() {
    // clang-format off
    char const ir_src[] =
    "ssa_function <test_rv_isel>\n"
    "    entry %code0\n"
    "    var %a i32\n"
    "    var %tmp1 i32\n"
    "    var %tmp2 i32\n"
    "    var %tmp3 i8\n"
    "    var %tmp4 bool\n"
    "    arg %a\n"
    "code %code0\n"
    "    %tmp1 = add %a, i32'0xf00\n"
    "    %tmp2 = add %tmp1, i32'0xcafebabe\n"
    "    %tmp4 = sgts i32'0x1000, %tmp2\n"
    "    branch (%code1), %tmp4\n"
    "    jump (%code2)\n"
    "code %code2\n"
    "    %tmp3 = load (i8 %tmp2)\n"
    "code %code1\n"
    ;
    // clang-format on

    backend_profile_t *profile = rv_create_profile();
    profile->backend->init_codegen(profile);
    ir_func_t *func = ir_func_deserialize_str(ir_src, sizeof(ir_src), "<test_rv_isel>", profile);
    TEST_ASSERT(func);

    char const named_regs[] = "function <named_regs>\n"
                              "entry %entry\n"
                              "code %entry\n"
                              "$a0 = mov $a1\n"
                              "return $a0\n";
    ir_func_t *regs         = ir_func_deserialize_str(named_regs, sizeof(named_regs) - 1, "<named_regs>", profile);
    TEST_ASSERT(regs);
    ir_insn_t const *mov = (ir_insn_t const *)regs->entry->insns.head;
    TEST_ASSERT(mov->returns[0].type == IR_RETVAL_TYPE_REG);
    TEST_EXPECT_UINT(mov->returns[0].dest_regno, (regno_t)RV_REG_A(0));
    TEST_ASSERT(mov->operands[0].type == IR_OPERAND_TYPE_REG);
    TEST_EXPECT_UINT(mov->operands[0].regno, (size_t)RV_REG_A(1));
    ir_func_delete(regs);

    codegen(profile, func);

    ir_func_delete(func);
    profile->backend->delete_profile(profile);

    TEST_OK();
}
