# Lily Intermediate Representation
Lily-CC employs an assembly-like intermediate representation for optimization and code generation. The most notable structures are functions (`ir_func_t`), code within said functions (`ir_code_t`) and pseudo-registers (`ir_var_t`). Lily-CC is built out of multiple smaller libraries and the intermediate representation is the very core of the compiler. It is found in the library [`lilycc`](../src/compiler/common/). It is expected that languages targeting Lily-CC IR depend directly on this library.

This specification will use simplified snippets from [ir/ir_types.h](../src/compiler/common/ir/ir_types.h). The declarations below retain public field and type names while omitting bookkeeping fields. The text parser and serializer live in [ir/serialization](../src/compiler/common/ir/serialization/); their supported syntax is described separately from the in-memory API.

## Table of Contents

- [Examples](#examples)
    - [Example: for loop](#example-for-loop)
- [IR Library](#ir-library)
    - [Data types](#data-types)
    - [Structures overview](#structures-overview)
    - [Struct: Function](#struct-function)
    - [Struct: Function return](#struct-function-return)
    - [Struct: Function argument](#struct-function-argument)
    - [Struct: Code block](#struct-code-block)
    - [Struct: Instruction](#struct-instruction)
    - [Struct: Operand](#struct-operand)
    - [Struct: Return value](#struct-return-value)
    - [Struct: Variable](#struct-variable)
    - [Struct: Constant](#struct-constant)
    - [Struct: Memory reference](#struct-memory-reference)
    - [Struct: Combinator entry](#struct-combinator-entry)
    - [Struct: Stack frame](#struct-stack-frame)
    - [Enumeration: Primitive type](#enumeration-primitive-type)
    - [Enumeration: Binary operator](#enumeration-binary-operator)
    - [Enumeration: Unary operator](#enumeration-unary-operator)
    - [Enumeration: Instruction type](#enumeration-instruction-type)
    - [Enumeration: Operand type](#enumeration-operand-type)
    - [Enumeration: Base address type](#enumeration-base-address-type)
    - [Enumeration: Argument type](#enumeration-argument-type)
    - [Enumeration: Return value type](#enumeration-return-value-type)
    - [Enumeration: Function return type](#enumeration-function-return-type)
    - [Enumeration: Extension preference](#enumeration-extension-preference)
- [Instructions](#instructions)
    - [Binary computation instructions](#binary-computation-instructions)
        - [Instruction: `sgtu`](#instruction-sgtu)
        - [Instruction: `sleu`](#instruction-sleu)
        - [Instruction: `sltu`](#instruction-sltu)
        - [Instruction: `sgeu`](#instruction-sgeu)
        - [Instruction: `sgts`](#instruction-sgts)
        - [Instruction: `sles`](#instruction-sles)
        - [Instruction: `slts`](#instruction-slts)
        - [Instruction: `sges`](#instruction-sges)
        - [Instruction: `seq`](#instruction-seq)
        - [Instruction: `sne`](#instruction-sne)
        - [Instruction: `add`](#instruction-add)
        - [Instruction: `sub`](#instruction-sub)
        - [Instruction: `mul`](#instruction-mul)
        - [Instruction: `divu`](#instruction-divu)
        - [Instruction: `remu`](#instruction-remu)
        - [Instruction: `divs`](#instruction-divs)
        - [Instruction: `rems`](#instruction-rems)
        - [Instruction: `shl`](#instruction-shl)
        - [Instruction: `shru`](#instruction-shru)
        - [Instruction: `shrs`](#instruction-shrs)
        - [Instruction: `band`](#instruction-band)
        - [Instruction: `bor`](#instruction-bor)
        - [Instruction: `bxor`](#instruction-bxor)
    - [Unary computation instructions](#unary-computation-instructions)
        - [Instruction: `mov`](#instruction-mov)
        - [Instruction: `zeroext`](#instruction-zeroext)
        - [Instruction: `signext`](#instruction-signext)
        - [Instruction: `bitcast`](#instruction-bitcast)
        - [Instruction: `seqz`](#instruction-seqz)
        - [Instruction: `snez`](#instruction-snez)
        - [Instruction: `neg`](#instruction-neg)
        - [Instruction: `bneg`](#instruction-bneg)
    - [Memory instructions](#memory-instructions)
        - [Instruction: `lea`](#instruction-lea)
        - [Instruction: `load`](#instruction-load)
        - [Instruction: `store`](#instruction-store)
    - [Control flow instructions](#control-flow-instructions)
        - [Instruction: `jump`](#instruction-jump)
        - [Instruction: `branch`](#instruction-branch)
        - [Instruction: `call`](#instruction-call)
        - [Instruction: `return`](#instruction-return)
    - [Intrinsics instructions](#intrinsics-instructions)
        - [Instruction: `memcpy`](#instruction-memcpy)
        - [Instruction: `memset`](#instruction-memset)
        - [Instruction: `clobber`](#instruction-clobber)
        - [Instruction: `alloca`](#instruction-alloca)
        - [Instruction: `callframe_enter`](#instruction-callframe_enter)
        - [Instruction: `callframe_exit`](#instruction-callframe_exit)
        - [Instruction: `mark_used`](#instruction-mark_used)
        - [Instruction: `epilogue`](#instruction-epilogue)
    - [Misc instructions](#misc-instructions)
        - [Instruction: `comb`](#instruction-comb)
- [Text representation](#text-representation)
    - [Parser and serializer APIs](#parser-and-serializer-apis)
    - [Literals](#literals)
    - [Operands](#operands)
        - [Phi-Node Bindings](#phi-node-bindings)
    - [Instructions](#instructions-1)
    - [Directives](#directives)
        - [Directive: Function Entrypoint](#directive-function-entrypoint)
        - [Directive: Function Return Type](#directive-function-return-type)
        - [Directive: Function Argument](#directive-function-argument)
        - [Directive: Code Block](#directive-code-block)
        - [Directive: Variable Definition](#directive-variable-definition)
        - [Directive: Stack Frame Definition](#directive-stack-frame-definition)
    - [Phrase Structure Grammar](#phrase-structure-grammar)
    - [Token Syntax](#token-syntax)
    - [List of keywords](#list-of-keywords)
        - [Keywords alphabetically](#keywords-alphabetically)
        - [Keywords in order](#keywords-in-order)
- [Known Issues](#known-issues)
    - [Text-format limitations](#text-format-limitations)
    - [Struct ABI note](#struct-abi-note)
    - [Long double note](#long-double-note)

# Examples

## Example: For loop
The following C code:
```c
void functor() {
    ...
    for (int i = 0; i < 10; i++) {
        ...
    }
}
```

Might be compiled into the following IR (with the loop body omitted):
```lily_ir
function <functor>
    entry %setup
    var %i i32
    var %condition bool
code %setup
    %i = mov i32'0
    jump (%cond)
code %loop
    %i = add %i, i32'1
    jump (%cond)
code %cond
    %condition = slts %i, i32'10
    branch (%loop), %condition
    jump (%exit)
code %exit
    return
```

And produce an in-memory representation as shown:

![An example showing a simple function containing a for loop](img/func-example.png)

# IR Library
The [ir](../src/compiler/common/ir/) subfolder of the [`lilycc`](../src/compiler/common/) library is the intended way of interacting with the IR from the perspective of both the frontend and the backend. It is to be treated as the source of truth for the IR specification. This section presents an overview of the specification in a more human-readable format.

## Data types
The types that values (e.g. variables and constants) can have. Every data type has a fixed size and alignment equal to the size. All integer types are to be stored in two's complement. The size of a byte is exactly 8 bits and a byte must be the minimum addressable unit of memory.

Lily-CC IR does not tag integer types with a sign directly. Instead, specific sites w.r.t. function calls can be tagged with a sign-extension preference to the register width. If unspecified, the value will not be truncated (i.e. assumes no overflow). This applies to `call` instruction operands (in `ir_operand_t`), function arguments (`ir_funcarg_t`) and function returns (`ir_funcret_t`). For instructions where sign-extension matters (e.g. `divs` vs `divu`), Lily-CC emits `signext` and `zeroext` automatically as needed.

Note: Lily-CC support for floating-point numbers is unfinished and thereby not currently completely usable.

| Type   | C equivalent                 | Size (bytes) | Description
| :----- | :--------------------------- | -----------: | :----------
| `i8`   | `int8_t`     / `uint8_t`     |            1 | 8-bit integer.
| `i16`  | `int16_t`    / `uint16_t`    |            2 | 16-bit integer.
| `i32`  | `int32_t`    / `uint32_t`    |            4 | 32-bit integer.
| `i64`  | `int64_t`    / `uint64_t`    |            8 | 64-bit integer.
| `i128` | `__int128_t` / `__uint128_t` |           16 | 128-bit integer.
| `bool` | `bool`                       |            1 | One-bit truth value.
| `f32`  | `float`                        |            4 | IEEE 754 binary32 floating-point number.
| `f64`  | `double`                        |            8 | IEEE 754 binary64 floating-point number.

## Structures overview

The IR consists of the following structs:
| Name              | Struct            | Brief
| :---------------- | :---------------- | :----
| Function          | `ir_func_t`       | A collection of code blocks with calling convention information.
| Function return   | `ir_funcret_t`    | How a function returns a primitive, a struct, or no value.
| Function argument | `ir_funcarg_t`    | How an argument is passed to a function.
| Code block        | `ir_code_t`       | A single node in the control-flow graph.
| Instruction       | `ir_insn_t`       | One abstract operation to perform at run-time.
| Operand           | `ir_operand_t`    | Operand for an instruction. Could be memory, variables, constants, etc.
| Return value      | `ir_retval_t`     | Destination of an instruction; for most, this is a variable.
| Variable          | `ir_var_t`        | Pseudo-register with a fixed data type.
| Constant          | `ir_const_t`      | A value known at compile-time.
| Memory reference  | `ir_memref_t`     | Describes a location in memory with optional data type.
| Combinator entry  | `ir_combinator_t` | Tuple of predecessor node and value binding for phi-nodes.
| Stack frame       | `ir_frame_t`      | Abstract fixed-size stack allocation.

And the following enumerations:
| Name              | Enumeration         | Brief
| :---------------- | :------------------ | :----
| Primitive type    | `ir_prim_t`         | Data types for IR operations
| Binary operator   | `ir_op2_type_t`     | Operator type for `IR_INSN_EXPR2`.
| Unary operator    | `ir_op1_type_t`     | Operator type for `IR_INSN_EXPR1`.
| Instruction type  | `ir_insn_type_t`    | Instruction type
| Operand type      | `ir_operand_type_t` | Union tag for `ir_operand_t`.
| Base address type | `ir_membase_t`      | Union tag for `base_*` in `ir_memref_t`.
| Argument type     | `ir_funcarg_type_t` | Union tag for `ir_funcarg_t`.
| Return value type | `ir_retval_type_t`  | Union tag for an instruction destination.
| Function return type | `ir_funcret_type_t` | Union tag for `ir_funcret_t`.
| Extension preference | `ir_sign_t` | Sign-extension, zero-extension, or agnostic.

The following diagram shows ownership and embedded values with solid arrows, and borrowed references with dotted arrows.

```mermaid
flowchart LR
    func["ir_func_t"] -->|args array| arg["ir_funcarg_t"]
    func -->|rettype| funcret["ir_funcret_t"]
    func -->|code_list| code["ir_code_t"]
    func -->|vars_list| var["ir_var_t"]
    func -->|frames_list| frame["ir_frame_t"]
    func -.->|entry| code
    code -->|insns list| insn["ir_insn_t"]
    insn -->|returns array| retval["ir_retval_t"]
    insn -->|operands array| operand["ir_operand_t"]
    insn -->|combinators array| comb["ir_combinator_t"]
    comb -->|bind| operand
    comb -.->|pred| code
    operand -->|iconst variant| constant["ir_const_t"]
    operand -->|mem variant| memref["ir_memref_t"]
    operand -.->|var variant| var
    operand -.->|struct variant| frame
    retval -.->|variable destination| var
    retval -.->|struct destination| frame
    arg -.->|primitive argument| var
    arg -.->|struct argument| frame
    memref -.->|variable base| var
    memref -.->|frame base| frame
    memref -.->|code base| code
```

See also: [Long double note](#long-double-note).

## Struct: Function
A collection of code blocks with calling convention information.

```c
struct ir_func {
    char         *name;
    ir_funcret_t  rettype;
    size_t        args_len;
    ir_funcarg_t *args;
    ir_code_t    *entry;
    dlist_t       code_list;
    dlist_t       vars_list;
    dlist_t       frames_list;
    // ... private fields omitted ...
    uint32_t      enforce_ssa      : 1;
    uint32_t      enforce_cmp_bool : 1;
};
```

Functions own stack frames, variables (pseudo-registers) and code blocks. The code blocks are stored in an unordered doubly-linked list; `entry` selects the entrypoint. Backend scheduling determines their emitted order. In turn, the code blocks own linked lists of instructions, the abstract unit of run-time action. Functions can optionally be in SSA (Static Single Assignment) form, where the IR library will enforce that every variable is assigned at most once; function arguments already count as assigned. A function may be converted into SSA form by calling `ir_func_to_ssa`, though there is no need for front-ends to do this.

Creating a function using `ir_func_create` will create an empty code block and assign it to `entry`. However, it is legal to replace `entry` with some other code block and it is also legal to then delete the original using `ir_code_delete`. Similarly, `args` is initialized to ignored `i32` arguments that the frontend can replace. `ir_func_create_empty` creates a function without arguments or code blocks. Both constructors initially set `rettype.type` to `IR_FUNCRET_NONE`.

## Struct: Function return
The declared return convention for a function.

```c
struct ir_funcret {
    ir_funcret_type_t type;
    union {
        struct {
            ir_prim_t prim_type;
            ir_sign_t sign;
        };
        struct {
            uint64_t size, align;
        } struct_type;
    };
};
```

`IR_FUNCRET_NONE` describes a void return, `IR_FUNCRET_PRIM` selects `prim_type` and `sign`, and `IR_FUNCRET_STRUCT` selects `struct_type`. These fields describe the function ABI; `ir_retval_t` instead describes the destination of an individual instruction. The [`rettype` directive](#directive-function-return-type) declares this metadata in textual IR; omitting it preserves the `IR_FUNCRET_NONE` default.

## Struct: Function argument
How an argument is passed to a function.

```c
struct ir_funcarg {
    ir_funcarg_type_t arg_type;
    ir_sign_t         sign;
    union {
        ir_var_t   *var;
        ir_frame_t *struct_frame;
        ir_prim_t   ignored_prim;
    };
};
```

Tagged union of variable, stack frame and data type. The information conveyed is used by the back-end to implement the calling convention of the function. Variable arguments are treated as the corresponding C type in the target ABI, and stack frame arguments are used to pass structs.

**WARNING: There are issues with structs in IR, please read the [struct ABI note](#struct-abi-note).**

## Struct: Code block
A single node in the control-flow graph.

```c
struct ir_code {
    // ... private fields omitted ...
    char        *name;
    ir_func_t   *func;
    // ... private fields omitted ...
};
```

The primary type used while emitting code. Most instructions are written by appending them to a code block, though it is also possible to prepend them or place them relative to an existing instruction. Created using `ir_code_create`, a new empty, disconnected code block is available for writing code into. It is legal for a code block to be unreachable, in which case it is optimized out. However, all reachable code blocks must end with either a `jump` or a `return` IR instruction.

## Struct: Instruction
One abstract operation to perform at run-time.

```c
struct ir_insn {
    ir_code_t     *code;
    uint32_t       flags;
    ir_insn_type_t type;
    union {
        ir_op1_type_t op1;
        ir_op2_type_t op2;
    };
    size_t       returns_len;
    ir_retval_t *returns;
    union {
        struct {
            size_t        operands_len;
            ir_operand_t *operands;
        };
        struct {
            size_t           combinators_len;
            ir_combinator_t *combinators;
        };
    };
    insn_proto_t const *prototype;
    // ... list node omitted ...
};
```

`IR_INSN_COMBINATOR` uses `combinators_len` and `combinators` in place of the ordinary operand array. `IR_INSN_MACHINE` uses a backend instruction prototype. The `IR_INSN_FLAG_*` definitions in `ir_types.h` describe side effects, volatility, ordering constraints, register copies, and integer clamping.

## Struct: Operand
Operand for an instruction. Could be memory, variables, constants, etc.

```c
struct ir_operand {
    ir_operand_type_t type;
    ir_sign_t         sign;
    union {
        ir_const_t  iconst;
        ir_prim_t   undef_type;
        ir_var_t   *var;
        ir_frame_t *struct_frame;
        ir_memref_t mem;
        size_t      regno;
    };
};
```


## Struct: Return value
Destination of an instruction; for most, this is a variable.

```c
struct ir_retval {
    ir_retval_type_t type;
    union {
        ir_var_t   *dest_var;
        ir_frame_t *dest_struct;
        regno_t     dest_regno;
    };
};
```

Construct destinations with `IR_RETVAL_VAR`, `IR_RETVAL_STRUCT`, or `IR_RETVAL_REG`. A struct destination identifies the frame receiving a function call's result. In the IR library, `regno_t` is `uint16_t`, with `REGNO_NONE` reserved for an unassigned register. Register operands use `size_t`; the text AST also stores both operand and destination register indices as `size_t`.

## Struct: Variable
Pseudo-register with a fixed data type.

```c
struct ir_var {
    char        *name;
    ir_func_t   *func;
    ir_prim_t    prim_type;
    ptrdiff_t    arg_index;
    set_t        assigned_at;
    set_t        used_at;
    // ... private fields omitted ...
};
```

`ir_var_create` creates a variable in a function. `arg_index` is negative for non-arguments. The library tracks defining and reading instructions through `assigned_at` and `used_at`; `orig_prim_type` retains the type before code-generation promotion.

## Struct: Constant
A value known at compile-time.

```c
struct ir_const {
    ir_prim_t prim_type;
    union {
        float  constf32;
        double constf64;
        struct {
            // Note: These fields are swapped on big-endian hosts.
            uint64_t constl;
            uint64_t consth;
        };
        i128_t const128;
    };
};
```

Constants can be constructed with `IR_CONST_*` macros or calculated through `ir_calc1`, `ir_calc2`, and `ir_cast`. The `IR_CONST_*` macros construct typed values; `ir_trim_const` explicitly normalizes an integer constant to its primitive width. A `bool` constant must have `consth = 0` and `constl <= 1`.

## Struct: Memory reference
Describes a location in memory with optional data type. The data type is relevant for certain memory-access instructions, as registers may be larger than a byte. This allows the IR to retain the information needed for memory access in the code generation phase where variables are resized to the minimum register width.

```c
struct ir_memref {
    ir_membase_t base_type;
    ir_prim_t    data_type;
    union {
        char       *base_sym;
        ir_frame_t *base_frame;
        ir_code_t  *base_code;
        ir_var_t   *base_var;
        regno_t     base_regno;
    };
    int64_t offset;
};
```


## Struct: Combinator entry
Tuple of predecessor node and value binding for phi-nodes.

```c
struct ir_combinator {
    ir_code_t   *pred;
    ir_operand_t bind;
};
```

`ir_add_combinator` takes ownership of an array of bindings. The bound value must have the destination variable's primitive type.

## Struct: Stack frame
Abstract fixed-size stack allocation.

```c
struct ir_frame {
    ptrdiff_t  arg_index;
    set_t      ref_at;
    char      *name;
    ir_func_t *func;
    uint64_t   align;
    uint64_t   size;
    uint64_t   offset;
    uint32_t   flags;
    // ... list and traversal bookkeeping omitted ...
};
```

`ir_frame_create` adds a frame to a function. `ref_at` tracks referencing instructions. Backend stack layout assigns `offset`; `IR_FRAME_FLAG_CALL_FRAME` identifies a call frame.

## Enumeration: Primitive type
Data types for IR operations

```c
typedef enum {
    IR_PRIM_<type>, // for all IR data types
    IR_N_PRIM,
} ir_prim_t;
```

Use `ir_prim_size(type)` for the size in bytes and `ir_prim_bits(type)` for the value width. `ir_prim_name[type]` gives the text spelling. `ir_prim_size(IR_N_PRIM)` returns zero; `ir_prim_bits` requires a concrete primitive type. `IR_N_PRIM` is a sentinel and must not be used as an index into the name or size arrays. The older `ir_prim_sizes` array is deprecated.

See also: [Data types](#data-types).

## Enumeration: Binary operator
Operator type for `IR_INSN_EXPR2`.

```c
typedef enum {
    IR_OP2_<operator>, // for all binary expression instructions
    IR_N_OP2,
} ir_op2_type_t;
```

Distinguishes computation instructions that take two values as operands and return one value.

See also: [Binary computation instructions](#binary-computation-instructions).

## Enumeration: Unary operator
Operator type for `IR_INSN_EXPR1`.

```c
typedef enum {
    IR_OP1_<operator>, // for all unary expression instructions
    IR_N_OP1,
} ir_op1_type_t;
```

Distinguishes computations instructions that take one value as an operand and return one value.

See also: [Unary computation instructions](#unary-computation-instructions).

## Enumeration: Instruction type
Instruction type.

```c
typedef enum {
    IR_INSN_EXPR2,
    IR_INSN_EXPR1,
    IR_INSN_JUMP,
    IR_INSN_BRANCH,
    IR_INSN_LEA,
    IR_INSN_LOAD,
    IR_INSN_STORE,
    IR_INSN_COMBINATOR,
    IR_INSN_CALL,
    IR_INSN_RETURN,
    IR_INSN_MEMCPY,
    IR_INSN_MEMSET,
    IR_INSN_MACHINE,
    IR_INSN_CLOBBER,
    IR_INSN_ALLOCA,
    IR_INSN_CALLFRAME_ENTER,
    IR_INSN_CALLFRAME_EXIT,
    IR_INSN_MARK_USED,
    IR_INSN_EPILOGUE,
} ir_insn_type_t;
```

Distinguishes major categories of instruction and indirectly specifies their preconditions and invariants.

See also: [Instruction](#struct-instruction).

## Enumeration: Operand type
Union tag for `ir_operand_t`.

```c
typedef enum {
    IR_OPERAND_TYPE_CONST,
    IR_OPERAND_TYPE_UNDEF,
    IR_OPERAND_TYPE_VAR,
    IR_OPERAND_TYPE_MEM,
    IR_OPERAND_TYPE_STRUCT,
    IR_OPERAND_TYPE_REG,
} ir_operand_type_t;
```

See also: [Operand](#struct-operand).

## Enumeration: Base address type
Union tag for `base_*` in `ir_memref_t`.

```c
typedef enum {
    IR_MEMBASE_ABS,
    IR_MEMBASE_SYM,
    IR_MEMBASE_FRAME,
    IR_MEMBASE_CODE,
    IR_MEMBASE_VAR,
    IR_MEMBASE_REG,
} ir_membase_t;
```

See also: [Memory reference](#struct-memory-reference).

## Enumeration: Argument type
Union tag for `ir_funcarg_t`.

```c
typedef enum {
    IR_FUNCARG_TYPE_VAR,
    IR_FUNCARG_TYPE_STRUCT,
    IR_FUNCARG_TYPE_IGNORED,
} ir_funcarg_type_t;
```

See also: [Function argument](#struct-function-argument)

## Enumeration: Return value type
Union tag for `ir_retval_t`.

```c
typedef enum {
    IR_RETVAL_TYPE_VAR,
    IR_RETVAL_TYPE_REG,
    IR_RETVAL_TYPE_STRUCT,
} ir_retval_type_t;
```

## Enumeration: Function return type
Union tag for `ir_funcret_t`.

```c
typedef enum {
    IR_FUNCRET_NONE,
    IR_FUNCRET_PRIM,
    IR_FUNCRET_STRUCT,
} ir_funcret_type_t;
```

## Enumeration: Extension preference
Extension preference at ABI boundaries.

```c
typedef enum {
    IR_SIGN_AGNOSTIC,
    IR_SIGN_ZEROEXT,
    IR_SIGN_SIGNEXT,
} ir_sign_t;
```

# Instructions
Unless otherwise specified, most instructions can accept an undefined operand, CPU register operand, variable operand or constant operand.

## Binary computation instructions
Instructions taking two scalar operands and returning one scalar value. They have no side effects. Typed operands must have identical types. A CPU register operand carries no primitive type, so its interpretation comes from the instruction and surrounding code. Comparison results are normally `bool`; the library also permits integer comparison destinations while `enforce_cmp_bool` is clear, whereas the text deserializer requires `bool` for variable comparison destinations.

### Instruction: `sgtu`
Unsigned comparison: set if the first operand is greater than the second operand. Returns a `bool`.

### Instruction: `sleu`
Unsigned comparison: set if the first operand is less than or equal to the second operand. Returns a `bool`.

### Instruction: `sltu`
Unsigned comparison: set if the first operand is less than the second operand. Returns a `bool`.

### Instruction: `sgeu`
Unsigned comparison: set if the first operand is greater than or equal to the second operand. Returns a `bool`.

### Instruction: `sgts`
Signed comparison: set if the first operand is greater than the second operand. Returns a `bool`.

### Instruction: `sles`
Signed comparison: set if the first operand is less than or equal to the second operand. Returns a `bool`.

### Instruction: `slts`
Signed comparison: set if the first operand is less than the second operand. Returns a `bool`.

### Instruction: `sges`
Signed comparison: set if the first operand is greater than or equal to the second operand. Returns a `bool`.

### Instruction: `seq`
Set if the first operand is equal to the second operand. Returns a `bool`.

### Instruction: `sne`
Set if the first operand is not equal to the second operand. Returns a `bool`.

### Instruction: `add`
Add both operands; returns the same type.

### Instruction: `sub`
Subtract the second from the first operand; returns the same type.

### Instruction: `mul`
Multiply the operands; returns the same type.

### Instruction: `divu`
Unsigned division: divide the first operand by the second; returns the same type. Rounds down for integer types.

Equivalent to the C `/` operator in an unsigned context.

### Instruction: `remu`
Unsigned division: integer division remainder such that `a / b * b + remainder = a`; returns the same type.

Equivalent to the C `%` operator in an unsigned context.

### Instruction: `divs`
Signed division: divide the first operand by the second; returns the same type. Integer division truncates toward zero.

Equivalent to the C `/` operator in a signed context.

### Instruction: `rems`
Signed division remainder such that `a / b * b + remainder = a`, using division truncated toward zero; returns the same type. A nonzero remainder has the dividend's sign.

Equivalent to the C `%` operator in a signed context.

### Instruction: `shl`
Bitwise shift left; the result of shift overflow is **undefined**; returns the same type. Legal on integer types and `bool`.

### Instruction: `shru`
Bitwise logical shift right; the result of shift overflow is **undefined**; returns the same type. Legal on integer types and `bool`. Zero-extends the result.

### Instruction: `shrs`
Bitwise arithmetic shift right; the result of shift overflow is **undefined**; returns the same type. Legal on integer types and `bool`. Sign-extends the result.

### Instruction: `band`
Bitwise AND; returns the same type. Legal on integer types and `bool`.

### Instruction: `bor`
Bitwise OR; returns the same type. Legal on integer types and `bool`.

### Instruction: `bxor`
Bitwise exclusive-or; returns the same type. Legal on integer types and `bool`.

## Unary computation instructions
Instructions taking one value operand and returning one value. They have no side-effects.

### Instruction: `mov`
Copy ("move") the operand to the destination of identical type.

### Instruction: `zeroext`
Resize an integer value with zero-extension. Both operand and return type must be an integer type or `bool`.

### Instruction: `signext`
Resize an integer value with sign-extension. Both operand and return type must be an integer type or `bool`.

### Instruction: `bitcast`
Convert the value by reinterpreting its binary representation. Valid between any two types, but it is undefined behaviour if the value supplied is out of range or invalid for the destination.

### Instruction: `seqz`
Set if equal to zero; returns a `bool` that indicates whether the operand is arithmetically equal to zero.

### Instruction: `snez`
Set if not equal to zero; opposite of `seqz` for integer data types and `bool`.

### Instruction: `neg`
Arithmetic negation of the operand; returns the same type.

### Instruction: `bneg`
Negate all the bits in the bitwise representation of the operand; returns the same type. Legal on integer types and `bool`.

## Memory instructions

### Instruction: `lea`
Takes one operand: a memory reference. Load the effective address of a memory reference. The return type must be integer.

### Instruction: `load`
Takes one operand: a memory reference. Load data from memory. The return type must match the data type of the memory reference, and the memory reference must have a data type.

### Instruction: `store`
Takes two operands: a memory reference and a value. Store data to memory. The value's type must match the data type of the memory reference, and the memory reference must have a data type.

## Control flow instructions

### Instruction: `jump`
Takes one operand: a memory reference. The memory reference must be to a code block, and the offset must be zero. The data type is ignored.

### Instruction: `branch`
Like `jump`, but takes a second operand that determines whether to branch. The data type of the second operand must be `bool`.

### Instruction: `call`
Takes at least one operand: a memory reference. Any remaining operands are to be passed to the callee. They may either be a value or a struct operand. May optionally return one value or struct. The operands and return types specified here indicate the calling convention that will be used.

This instruction may accept struct operands and may return struct values.

### Instruction: `return`
Takes one optional operand: a value or struct. Returns from this function. Any instructions past this one are unreachable.

This instruction may accept a struct operand.

## Intrinsics instructions

### Instruction: `memcpy`
Takes three operands: a memory reference (destination), another memory reference (source) and a value (size in bytes). Intrinsic that copies memory between two locations like `memcpy` would. May generate implicit call to `memcpy`.

### Instruction: `memset`
Takes three operands: a memory reference (destination), a value (fill) and another value (size in bytes). Intrinsic that fills memory like `memset` would. The fill value must be of `i8` type. May generate implicit call to `memset`.

### Instruction: `clobber`
Marks all destination registers as clobbered. To be used by function call ABIs and inline assembly to tell the register allocator which registers are not usable.

### Instruction: `alloca`
Takes one integer size operand and returns one address. Allocates memory on the stack of the current function. Memory is released on return. Should be avoided if possible due to unpredictable stack growth effects. Forces the usage of a frame pointer within the current function.

### Instruction: `callframe_enter`
Temporary marker inserted by Lily-CC during code generation. Takes a memory reference to a stack frame with offset zero and returns nothing. Marks the start of a function call, preventing re-ordering of operations that resize the stack across it.

### Instruction: `callframe_exit`
Temporary marker inserted by Lily-CC during code generation. Takes a memory reference to a stack frame with offset zero and returns nothing. Marks the end of a function call, preventing re-ordering of operations that resize the stack across it.

### Instruction: `mark_used`
Marks its operands as used without producing a value. Used by ABI lowering and inline assembly to retain otherwise implicit uses.

### Instruction: `epilogue`
Temporary marker inserted by Lily-CC during code generation. Marks a location where the function epilogue is to be written. There may be more than one.

## Misc instructions

### Instruction: `comb`
Unlike all other instructions, this instruction does not directly take operands or perform an action. It is a phi-node as seen in SSA-form functions. It must be placed at the start of a code block. Instead of taking operands, it takes one or more bindings that specify which value to return based on the predecessor code block.

# Text Representation
Lily-CC IR looks very similar to an assembly language and extensively uses directives to encode meta-data about the program.

Textual IR is split into a list of functions (and in the future, global data). IR functions can be in one of two forms: `function` and `ssa_function`. The latter enforces [Static Single Assignment](https://en.wikipedia.org/wiki/Static_single-assignment_form) by restricting each variable to be written at most once, and adding the `comb` instruction to resolve non-linear control flow interactions with variables.

A new function is started by writing `function` *name* or `ssa_function` *name*. The *name* must be a symbol, for example `function <main>`.

## Parser and serializer APIs
The [IR AST schema](../src/compiler/common/ir/serialization/ir_ast.inc) defines dedicated `ir_ast_*_t` structs, operand wrappers with a sign preference and a tagged `ir_ast_operand_value_t` child, return-value unions, statement unions, and typed lists. A struct value is an operand or return-value variant; a struct function argument is wrapped by an `arg` statement. The `arg` statement owns an `ir_ast_argoperand_t` tagged union with variable, struct-frame, or ignored-primitive-type variants. It is distinct from instruction operands and return destinations. `ir_ast_rettype_t` is a separate tagged node for primitive return metadata or a struct layout, with source positions for types, extension preferences, sizes, and alignments. `ir_ast_membase_t` distinguishes named bases from CPU register indices; a null memory base represents an absolute address. Each node has a `pos_t` source span. AST constructors own strings, child nodes, and vector storage; source files are borrowed and must outlive the AST. Delete a tree with its generated `ir_ast_*_delete` helper.

`ir_parse_func(tokenizer_t *from, backend_profile_t const *profile_opt)` parses one function into `ir_ast_function_t *`. It reports diagnostics and returns `NULL` on failure, freeing partial nodes. Statement recovery stops at line or function boundaries. `ir_func_deserialize(from, profile_opt)` additionally resolves names and constructs an `ir_func_t`; `ir_func_deserialize_str(data, data_len, virt_filename, profile_opt)` creates and deletes the tokenizer and source context for a string input. The caller owns the resulting function.

`ir_func_serialize(func, profile_opt, to)` writes the text representation to a `FILE *`. A profile may be `NULL` when no CPU registers occur. Named CPU registers require an initialized profile with `gpr_names` and `gpr_count`; for RISC-V these are populated by `profile->backend->init_codegen(profile)`.

The format is line-oriented: each directive and instruction occupies one logical line, with an optional final newline at EOF. Blank lines and `// ...` or `/* ... */` comments are ignored. A function ends at EOF or at the next `function` / `ssa_function` header. Line comments may end at EOF; an unterminated block comment produces an error diagnostic.

## Literals
There are literal formats for `bool` and integers. There is currently no support for float; their literal format is yet to be defined.

There is a special literal syntax for undefined values: *type* `'?`. This tells the compiler that the value is undefined. At runtime, this can expand to any bit-pattern, *legal or illegal!* An undefined literal is not a valid constant value; for example, the size-align of [`frame`](#directive-stack-frame-definition) will reject it.

Boolean literals are the keywords `true` and `false` for values 1 and 0 respectively.

Integer literals are written as *integer-type* `'` *sign-opt* *numeric*. The optional `-` precedes the radix prefix, for example `i32'-0x10`. At least one digit is required. Out-of-range values generate a warning and are truncated.

| Radix       | Spellings  |
| :---------- | :--------- |
| Hexadecimal | `0x`, `0X` |
| Decimal     | (default)  |
| Octal       | `0o`, `0O` |
| Binary      | `0b`, `0B` |

| Type   | Example literal            |
| :----- | :------------------------- |
| `bool` | `true`, `false`            |
| `i8`   | `i8'0o377`                 |
| `i16`  | `i16'512`                  |
| `i32`  | `i32'-100000`              |
| `i64`  | `i64'0xdeadbeefcafebabe`   |
| `i128` | `i128'0x1000000000000002a` |

## Operands
Operands can be a constant, undefined, a variable, memory reference, struct frame or a CPU register. A single optional `signext` or `zeroext` prefix sets the operand's extension preference, for example `call (<callee>), signext %small, zeroext i8'7`. Without a prefix, the preference is `IR_SIGN_AGNOSTIC`. These prefixes set metadata on the operand; in the mnemonic position, `signext` and `zeroext` retain their existing conversion-instruction meaning.

Constants and undefined are written as specified by [literals](#literals).

[IR variables](#directive-variable-definition) are referenced by their names prefixed by `%`, for example `%.var0`.

Memory references are written as `(` [*type*] *base* [(`+` | `-`) *offset*] `)`, or as `(` [*type*] *absolute-address* `)`. The optional *type* is a primitive type keyword. Omitting it stores `IR_N_PRIM`; specify it for data accesses such as `load` and `store`. The *base* may be a local variable, stack frame, code block, global symbol, or CPU register such as `$a0`. Local names are resolved against the containing function; global symbols use `<name>` and register names use the backend profile. Offsets and absolute addresses are typed integer literals, for example `(i32 %addr + i64'4)` or `(i32 i64'4096)`. The library stores an `int64_t` offset. Offset and absolute-address literals must fit a signed or unsigned 64-bit representation; wider values are rejected. Unsigned 64-bit values retain their bit pattern in the signed offset field. All `ir_membase_t` base types are supported. For example, `(i32 $a0 - i64'8)` uses a CPU register base and `(i32 i64'4096)` uses an absolute address. The alternative `offset + base` order is not supported; put a named or register base first.

Struct frame operands, which are used specifically for `call` and `return`, are written as `struct` *base*. The *base* must be a stack frame, whose size and alignment match exactly the struct type you wish to pass. Subject to change due to the [Struct ABI note](#struct-abi-note).

CPU register operands and instruction destinations are written as `$` *cpu-register*, for example `$a0` on RISC-V. The register names match case-sensitive and depend on the current backend profile.

| Example operand       | Example spelling       |
| :-------------------- | :--------------------- |
| Constant              | `i32'-3`               |
| Undefined             | `bool'?`               |
| Variable `%foo`       | `%foo`                 |
| Memory reference      | `(i64 <foo> + i64'16)` |
| Register-based memory | `(i32 $s10 - i64'8)` |
| Struct passing        | `struct %.frame0`      |
| Register named `s10`  | `$s10`                 |

### Phi-Node Bindings
Combinator bindings are written as *predecessor* *operand*, for example `%.code0 i32'?` or `%.code1 %.var42`.
Such bindings may only be a constant, undefined value, or local variable, optionally preceded by an extension preference. The text parser rejects CPU register, memory, and struct bindings.

## Instructions
Syntax: see *instruction* in [Phrase Structure Grammar](#phrase-structure-grammar)

Some examples of various forms of instruction:
```
%.var70 = comb %.code0 %.var0, %.code1 i32'?
%.var1 = seqz %.var0
%.var2 = shrs %.var0, i32'12
%.var3 = sub i32'0, %.var0
%.var31 = remu %.var29, %.var30
%addr = lea (<myglobal>)
%.var9 = load (i8 %addr + i64'3)
%mem = call (<malloc>), i32'64
store (i64 %mem + i64'8), i64'-1
call (<free>), %mem
call (<foo>), struct %.frame0
struct %.frame1 = call (<bar>)
return
return i32'1
return struct %.frame2
```

*Note: It is very unlikely you'll need to manually write a phi-node, but we show an example of* `comb` *just in case you do.*

## Directives
Directives define several objects and attributes in functions, such as function arguments and code blocks (also called basic blocks). Anything that is defined by a directive may be forward-referenced so long as the object in question is defined later in the same function. Variables, code blocks, and frames share a function-local definition namespace. Instructions must occur after a `code` directive.

### Directive: Function Entrypoint
Spelling: `entry` `%`*name*

Specifies that the entrypoint of the function shall be *name*. There must be exactly one such directive per function.

### Directive: Function Return Type
Spellings:

- `rettype` *type*
- `rettype` `signext` *type*
- `rettype` `zeroext` *type*
- `rettype` `struct` *size* *alignment*

Declares `ir_func_t.rettype`, which describes the function's return ABI. At most one `rettype` directive is allowed per function. Omitting it leaves `IR_FUNCRET_NONE` (void), preserving compatibility with existing textual IR. Instruction return destinations and the `return` instruction remain separate from this declaration.

A primitive return uses a type keyword, for example `rettype i32` or `rettype f64`. An optional `signext` or `zeroext` prefix specifies extension to the register width at the ABI boundary; it is valid only for integer and `bool` types. Without a prefix, extension is agnostic.

A struct return specifies typed integer size and alignment literals, for example `rettype struct i64'16 i64'8`. Both must be nonnegative 64-bit values. Alignment must be a nonzero power of two, and size must be a multiple of alignment. These describe the returned struct's layout, not a local stack frame name.

### Directive: Function Argument
Spellings:

- `arg` `%`*name*
- `arg` `struct` `%`*name*
- `arg` *type*

The Nth `arg` directive specifies the disposition of the Nth argument to the containing function. The first form specifies the IR variable to store the argument to by *name*. The second specifies the stack frame to store the struct argument to by *name*. The third form declares an ignored primitive argument (`IR_FUNCARG_TYPE_IGNORED`). CPU registers are not valid operands to an `arg` directive.

### Directive: Code Block
Spelling: `code` `%`*name*

Marks the beginning of a new code block denoted by *name*. Any subsequently written instructions are added to the end of this code block.

### Directive: Variable Definition
Spelling: `var` `%`*name* *type*

Defines a new variable (also called pseudo-register or virtual register) denoted by *name* with the given *type*. In SSA-form functions (`ssa_function`), a variable may be written at most once, and an argument variable may not be reassigned.

### Directive: Stack Frame Definition
Spelling: `frame` `%`*name* *size* *alignment*

Defines a new abstract stack frame denoted by *name* with the given *size* and *alignment* in bytes, both written as typed integer literals; for example `frame %buffer i64'32 i64'8`. The *size* may be zero, but the *alignment* may not. The *alignment* must be a power of two, and *size* must be an integer multiple of *alignment*.

## Phrase Structure Grammar
This grammar describes the current text parser. Bracketed options are expressed by named `-opt` rules; a line may end at a newline or EOF. Blank lines are permitted between statements. Instruction-specific operand and return counts are checked during deserialization.

*function*: *function-keyword* *symbol-identifier* *line-end* *function-body*

*function-keyword*: `function` | `ssa_function`

*function-body*: (empty) | *function-body* *statement* *line-end*

*statement*: *directive* | *instruction*

*line-end*: newline | EOF

---

*instruction*: *assignment-list-opt* *ordinary-mnemonic* *operand-list-opt* <br>
*instruction*: *assignment-list-opt* `comb` *binding-list*

*assignment-list-opt*: (empty) | *assignment-list* `=`

*assignment-list*: *assignment* | *assignment-list* `,` *assignment*

*operand-list-opt*: (empty) | *operand-list*

*operand-list*: *operand* | *operand-list* `,` *operand*

*binding-list*: *binding* | *binding-list* `,` *binding*

*binding*: *local-identifier* *extension-opt* *bound-value*

*bound-value*: *local-identifier* | *constant-literal* | *undefined-literal*

---

*directive*: `entry` *local-identifier* <br>
*directive*: `arg` *local-identifier* <br>
*directive*: `arg` `struct` *local-identifier* <br>
*directive*: `arg` *type* <br>
*directive*: `rettype` *extension-opt* *type* <br>
*directive*: `rettype` `struct` *integer-literal* *integer-literal* <br>
*directive*: `var` *local-identifier* *type* <br>
*directive*: `frame` *local-identifier* *integer-literal* *integer-literal* <br>
*directive*: `code` *local-identifier*

---

*assignment*: *local-identifier* | `struct` *local-identifier* | *cpu-register*

*operand*: *extension-opt* *operand-value*

*operand-value*: *constant-literal* | *undefined-literal* | *local-identifier* <br>
*operand-value*: `struct` *local-identifier* <br>
*operand-value*: `(` *type-opt* *base-address* *offset-opt* `)` <br>
*operand-value*: `(` *type-opt* *integer-literal* `)` <br>
*operand-value*: *cpu-register*

*base-address*: *local-identifier* | *symbol-identifier* | *cpu-register*

*offset-opt*: (empty) | `+` *integer-literal* | `-` *integer-literal*

*type-opt*: (empty) | *type*

*extension-opt*: (empty) | `signext` | `zeroext`

## Token Syntax

*local-identifier*: `%` *plain-identifier*

*symbol-identifier*: `<` *plain-identifier* `>`

*cpu-register*: `$` *plain-identifier*

*plain-identifier*: *plain-identifier-first* | *plain-identifier* *plain-identifier-second*

*plain-identifier-first*: One of `a`-`z`, `A`-`Z`, `0`-`9`, `_` or `.`.

*plain-identifier-second*: One of `a`-`z`, `A`-`Z`, `0`-`9`, `_` or `.`.

*type*: One of `i8` `i16` `i32` `i64` `i128` `bool` `f32` `f64`.

*integer-type*: One of `i8` `i16` `i32` `i64` `i128`.

*undefined-literal*: *type* `'?`

*constant-literal*: `true` | `false` | *integer-literal*

*integer-literal*: *integer-type* `'` *sign-opt* *numeric*

*sign-opt*: (empty) | `-`

*ordinary-mnemonic*: One of the following:
    `mov` `zeroext` `signext` `bitcast`
    `seqz` `snez` `neg` `bneg`
    `sgtu` `sleu` `sltu` `sgeu` `sgts` `sles` `slts` `sges` `seq` `sne`
    `add` `sub` `mul` `divu` `remu` `divs` `rems` `shl` `shru` `shrs` `band` `bor` `bxor`
    `jump` `branch` `load` `store` `lea` `call` `return`
    `memcpy` `memset` `clobber` `alloca` `callframe_enter` `callframe_exit` `mark_used` `epilogue`

---
Numeric constants can include `_` as a separator, and require at least one non-separator digit.

*numeric*: `0x` *hexadecimal-literal* | `0X` *hexadecimal-literal* <br>
*numeric*: *decimal-literal* <br>
*numeric*: `0o` *octal-literal* | `0O` *octal-literal* <br>
*numeric*: `0b` *binary-literal* | `0B` *binary-literal*

*hexadecimal-literal*: *hexadecimal-digit* | *hexadecimal-literal* *hexadecimal-digit*

*decimal-literal*: *decimal-digit* | *decimal-literal* *decimal-digit*

*octal-literal*: *octal-digit* | *octal-literal* *octal-digit*

*binary-literal*: *binary-digit* | *binary-literal* *binary-digit*

*hexadecimal-digit*: One of `0`-`9`, `a`-`f`, `A`-`F` or `_`.

*decimal-digit*: One of `0`-`9` or `_`.

*octal-digit*: One of `0`-`7` or `_`.

*binary-digit*: One of `0`, `1` or `_`.

## List of keywords

### Keywords alphabetically

[`add`](#instruction-add)
[`alloca`](#instruction-alloca)
[`arg`](#directive-function-argument)
[`band`](#instruction-band)
[`bitcast`](#instruction-bitcast)
[`bneg`](#instruction-bneg)
[`bool`](#data-types)
[`bor`](#instruction-bor)
[`branch`](#instruction-branch)
[`bxor`](#instruction-bxor)
[`call`](#instruction-call)
[`callframe_enter`](#instruction-callframe_enter)
[`callframe_exit`](#instruction-callframe_exit)
[`clobber`](#instruction-clobber)
[`code`](#directive-code-block)
[`comb`](#instruction-comb)
[`divs`](#instruction-divs)
[`divu`](#instruction-divu)
[`entry`](#directive-function-entrypoint)
[`epilogue`](#instruction-epilogue)
[`f32`](#data-types)
[`f64`](#data-types)
[`false`](#literals)
[`frame`](#directive-stack-frame-definition)
[`function`](#text-representation)
[`i128`](#data-types)
[`i16`](#data-types)
[`i32`](#data-types)
[`i64`](#data-types)
[`i8`](#data-types)
[`jump`](#instruction-jump)
[`lea`](#instruction-lea)
[`load`](#instruction-load)
[`mark_used`](#instruction-mark_used)
[`memcpy`](#instruction-memcpy)
[`memset`](#instruction-memset)
[`mov`](#instruction-mov)
[`mul`](#instruction-mul)
[`neg`](#instruction-neg)
[`rems`](#instruction-rems)
[`remu`](#instruction-remu)
[`rettype`](#directive-function-return-type)
[`return`](#instruction-return)
[`seq`](#instruction-seq)
[`seqz`](#instruction-seqz)
[`sges`](#instruction-sges)
[`sgeu`](#instruction-sgeu)
[`sgts`](#instruction-sgts)
[`sgtu`](#instruction-sgtu)
[`shl`](#instruction-shl)
[`shrs`](#instruction-shrs)
[`shru`](#instruction-shru)
[`signext`](#instruction-signext)
[`sles`](#instruction-sles)
[`sleu`](#instruction-sleu)
[`slts`](#instruction-slts)
[`sltu`](#instruction-sltu)
[`sne`](#instruction-sne)
[`snez`](#instruction-snez)
[`ssa_function`](#text-representation)
[`store`](#instruction-store)
[`struct`](#operands)
[`sub`](#instruction-sub)
[`true`](#literals)
[`var`](#directive-variable-definition)
[`zeroext`](#instruction-zeroext)

### Keywords in order
[`function`](#text-representation)
[`ssa_function`](#text-representation)
[`code`](#directive-code-block)
[`var`](#directive-variable-definition)
[`arg`](#directive-function-argument)
[`rettype`](#directive-function-return-type)
[`frame`](#directive-stack-frame-definition)
[`entry`](#directive-function-entrypoint)

[`true`](#literals)
[`false`](#literals)

[`struct`](#operands)

[`i8`](#data-types)
[`i16`](#data-types)
[`i32`](#data-types)
[`i64`](#data-types)
[`i128`](#data-types)
[`bool`](#data-types)
[`f32`](#data-types)
[`f64`](#data-types)

[`comb`](#instruction-comb)
[`mov`](#instruction-mov)
[`zeroext`](#instruction-zeroext)
[`signext`](#instruction-signext)
[`bitcast`](#instruction-bitcast)

[`seqz`](#instruction-seqz)
[`snez`](#instruction-snez)
[`neg`](#instruction-neg)
[`bneg`](#instruction-bneg)

[`sgtu`](#instruction-sgtu)
[`sleu`](#instruction-sleu)
[`sltu`](#instruction-sltu)
[`sgeu`](#instruction-sgeu)
[`sgts`](#instruction-sgts)
[`sles`](#instruction-sles)
[`slts`](#instruction-slts)
[`sges`](#instruction-sges)
[`seq`](#instruction-seq)
[`sne`](#instruction-sne)

[`add`](#instruction-add)
[`sub`](#instruction-sub)
[`mul`](#instruction-mul)
[`divu`](#instruction-divu)
[`remu`](#instruction-remu)
[`divs`](#instruction-divs)
[`rems`](#instruction-rems)
[`shl`](#instruction-shl)
[`shru`](#instruction-shru)
[`shrs`](#instruction-shrs)
[`band`](#instruction-band)
[`bor`](#instruction-bor)
[`bxor`](#instruction-bxor)

[`jump`](#instruction-jump)
[`branch`](#instruction-branch)
[`load`](#instruction-load)
[`store`](#instruction-store)
[`lea`](#instruction-lea)
[`call`](#instruction-call)
[`return`](#instruction-return)

[`memcpy`](#instruction-memcpy)
[`memset`](#instruction-memset)
[`clobber`](#instruction-clobber)
[`alloca`](#instruction-alloca)
[`callframe_enter`](#instruction-callframe_enter)
[`callframe_exit`](#instruction-callframe_exit)
[`mark_used`](#instruction-mark_used)
[`epilogue`](#instruction-epilogue)

# Known Issues

## Text-format limitations
Backend `IR_INSN_MACHINE` instructions cannot be parsed back from text. The serializer emits `mach ...`, but the parser has no corresponding mnemonic.

## Struct ABI note
Issue: [lily-cc #2](https://github.com/robotman2412/lily-cc/issues/2)

Structs with exactly two scalar members, at least one of which is floating-point, will currently use the incorrect calling convention. On x86_64 ABI sysv and on RISC-V ABIs ilp32f, ilp32d and lp64d, this type of struct would use floating-point or SIMD registers to pass the float arguments. Due to a lack of struct type information in the IR, Lily-CC does not support this and will instead pass the struct through integer registers and/or the stack.

## Long double note
Issue: [lily-cc #3](https://github.com/robotman2412/lily-cc/issues/3)

Lily-CC does not support `long double` and the IR supports neither the 80-bit nor the 128-bit primitives this would need.
