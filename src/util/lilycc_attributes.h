
// SPDX-FileCopyrightText: 2025 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#pragma once

#if !defined __GNUC__ && !defined __attribute__
#define __attribute__(x)
#endif

#ifdef __has_attribute
#define LILYCC_CHECK_GNU_ATTRIBUTE(x) __has_attribute(x)
#else
#define LILYCC_CHECK_GNU_ATTRIBUTE(x) 0
#endif

#if __STDC__ >= 202311L && defined __has_c_attribute
#define LILYCC_CHECK_C23_ATTRIBUTE(x) __has_c_attribute(x)
#else
#define LILYCC_CHECK_C23_ATTRIBUTE(x) 0
#endif



#if LILYCC_CHECK_C23_ATTRIBUTE(gnu::fallthrough)
#define LILYCC_FALLTHROUGH [[gnu::fallthrough]]
#elif LILYCC_CHECK_C23_ATTRIBUTE(fallthrough)
#define LILYCC_FALLTHROUGH [[fallthrough]]
#elif LILYCC_CHECK_GNU_ATTRIBUTE(fallthrough)
#define LILYCC_FALLTHROUGH __attribute__((fallthrough))
#else
#define LILYCC_FALLTHROUGH
#endif

#if LILYCC_CHECK_C23_ATTRIBUTE(gnu::pure)
#define LILYCC_PURE [[gnu::pure]]
#elif LILYCC_CHECK_C23_ATTRIBUTE(reproducible)
#define LILYCC_PURE [[reproducible]]
#elif LILYCC_CHECK_GNU_ATTRIBUTE(pure)
#define LILYCC_PURE __attribute__((pure))
#else
#define LILYCC_PURE
#endif

#if LILYCC_CHECK_C23_ATTRIBUTE(gnu::const)
#define LILYCC_CONST [[gnu::const]]
#elif LILYCC_CHECK_C23_ATTRIBUTE(unsequenced)
#define LILYCC_CONST [[unsequenced]]
#elif LILYCC_CHECK_GNU_ATTRIBUTE(const)
#define LILYCC_CONST __attribute__((const))
#else
#define LILYCC_CONST
#endif

#if LILYCC_CHECK_C23_ATTRIBUTE(gnu::packed)
#define LILYCC_PACKED [[gnu::packed]]
#elif LILYCC_CHECK_GNU_ATTRIBUTE(packed)
#define LILYCC_PACKED __attribute__((packed))
#else
#define LILYCC_PACKED
#endif

#if LILYCC_CHECK_C23_ATTRIBUTE(gnu::noreturn)
#define LILYCC_NORETURN [[gnu::noreturn]]
#elif LILYCC_CHECK_C23_ATTRIBUTE(noreturn)
#define LILYCC_NORETURN [[noreturn]]
#elif LILYCC_CHECK_GNU_ATTRIBUTE(noreturn)
#define LILYCC_NORETURN __attribute__((noreturn))
#else
#define LILYCC_NORETURN
#endif

#if LILYCC_CHECK_C23_ATTRIBUTE(gnu::always_inline)
#define LILYCC_ALWAYS_INLINE [[gnu::always_inline]]
#elif LILYCC_CHECK_GNU_ATTRIBUTE(always_inline)
#define LILYCC_ALWAYS_INLINE __attribute__((always_inline))
#else
#define LILYCC_ALWAYS_INLINE
#endif

#if LILYCC_CHECK_C23_ATTRIBUTE(gnu::deprecated)
#define LILYCC_DEPRECATED(reason) [[gnu::deprecated(reason)]]
#elif LILYCC_CHECK_C23_ATTRIBUTE(deprecated)
#define LILYCC_DEPRECATED(reason) [[deprecated(reason)]]
#elif LILYCC_CHECK_GNU_ATTRIBUTE(deprecated)
#define LILYCC_DEPRECATED(reason) __attribute__((deprecated(reason)))
#else
#define LILYCC_DEPRECATED(reason)
#endif
