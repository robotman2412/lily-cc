
// Poly-fill function until Lily-CC supports enough to natively use stdlib.

#pragma once

#include "stdbool.h"
#include "stddef.h"
#include "stdint.h"

// Poly-fill functions.

void print_str(char const *str);
void print_char(int v);
void fmt_uchar(unsigned char v);
void fmt_ushort(unsigned short v);
void fmt_uint(unsigned int v);
void fmt_ulong(unsigned long v);
void fmt_ullong(unsigned long long v);
void fmt_char(char v);
void fmt_short(short v);
void fmt_int(int v);
void fmt_long(long v);
void fmt_llong(long long v);

// Test case functions.

int  check_exit_status(void);
void check_arith_uint8_t_impl(int line, bool is_const, uint8_t lhs, uint8_t rhs, uint8_t result, uint8_t expect);
void check_arith_uint16_t_impl(int line, bool is_const, uint16_t lhs, uint16_t rhs, uint16_t result, uint16_t expect);
void check_arith_uint32_t_impl(int line, bool is_const, uint32_t lhs, uint32_t rhs, uint32_t result, uint32_t expect);
void check_arith_uint64_t_impl(int line, bool is_const, uint64_t lhs, uint64_t rhs, uint64_t result, uint64_t expect);
void check_arith_int8_t_impl(int line, bool is_const, int8_t lhs, int8_t rhs, int8_t result, int8_t expect);
void check_arith_int16_t_impl(int line, bool is_const, int16_t lhs, int16_t rhs, int16_t result, int16_t expect);
void check_arith_int32_t_impl(int line, bool is_const, int32_t lhs, int32_t rhs, int32_t result, int32_t expect);
void check_arith_int64_t_impl(int line, bool is_const, int64_t lhs, int64_t rhs, int64_t result, int64_t expect);

// Glibc functions.

void exit(int status);

void  *memcpy(void *dest, void const *src, size_t len);
void  *memset(void *dest, int val, size_t len);
size_t strlen(char const *str);

void *malloc(size_t size);
void *calloc(size_t nmemb, size_t size);
void *realloc(void *p, size_t newsize);
void  free(void *p);

int rand(void);

// Deliberately left with incomplete arguments because Lily-CC doesn't support variadics yet.
int printf();
