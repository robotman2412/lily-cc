
# Lily-CC profiles

Lily-CC uses a relatively flexible target configuration system dubbed "profiles".
A profile is a file (format TBD) that tells Lily-CC key information about the target, including both distrubution details such as library and include paths, as well as machine information such as the size of a pointer, the sign of C's `char`, etc.

While Lily-CC aims to support multiple front-ends, it is intrinsically tied to the C front-end via its profiles.
The rationale is that every user of Lily-CC that would use an alternative front-end would like to introduce C inter-operability to said front-end.

## Overview of all options
- `short16` specifies that C `short` is 16-bit instead of 8-bit
- `int32` specifies that C `int` is 32-bit instead of 16-bit
- `long64` specifies that C `long` is 64-bit instead of 32-bit
- `size_type` specifies the unsigned size type and raw pointer type
- `big_endian` specifies big-endian storage of scalar values

## C types in the profile

In Lily-CC, some integer types are fixed:
  - `char` is 8-bit
  - `long long` is 64-bit
  - `uint8_t` is `unsigned char`
  - `int8_t` is `signed char`

Other integer types are variable:
  - `short` may be 8-bit or 16-bit
  - `int` may be 16-bit or 32-bit; the latter implies 16-bit `short`
  - `long` may be 32-bit or 64-bit; the latter implies 32-bit `int`
  - `size_t` may be 8, 16, 32 or 64-bit

Remaining `<stdint.h>` and `<stddef.h>` types are derived as follows:
  - `ptrdiff_t` takes the signed integer counterpart to `size_t`
  - `uin16_t` is `short` if that is 16-bit; `int` otherwise
  - `uin32_t` is `int` if that is 32-bit; `long` otherwise
  - `uin64_t` is `long` if that is 64-bit; `long long` otherwise

### A note on `uintmax_t`

The usage of `uintmax_t` and `intmax_t` by programmers is strongly discouraged; the C specification describes them as the largest supported integer type, but in practice they tend to be 64-bit despite compilers such as MSVC, GCC and Clang supporting 128-bit integers.
They do so because changing `intmax_t` would break all software that ever exposes an `intmax_t` in an API or ABI bounary.
Programs that trust `intmax_t` to be what it proports to be are broken and should be fixed by substituting `uint64_t`.
Lily-CC's definition of `uintmax_t` has yet to be established, but it will likely be 64-bit for the aforementioned API and ABI compatibility.

## Fundamental limits

[Lily-CC's IR](ir.md) provides 8, 16, 32, 64 and 128-bit integers, 32 and 64-bit floats and a boolean type.
Any Lily-CC target is free to use any of the types provided by the IR; if the machine does not support them, the compiler will synthesize arithmetic as necessary.

However, Lily-CC is not infinitely flexible:
- Pointers must not be 128-bit
- The memory must address 8-bit bytes
- Integers must be two's complement
- Floating-point types must be compatible with IEEE754-2008

Furthermore, the following operations on integers MUST have hardware support:
- Arithmetic comparison between two integers
- Arithmetic comparison between an integer and zero
- Addition and subtraction
- Bit-shifts by one position
- Bitwise AND, OR and XOR
- Bitwise negation
- Arithmetic negation

Support for IEEE754-2008 can be done via liblily, but a machine that fails to uphold any of the other requirements cannot be a Lily-CC target.
