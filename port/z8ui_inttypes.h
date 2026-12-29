/**
 * @file z8ui_inttypes.h
 * Minimal freestanding PRI* format macros for AArch64 EL1 (-ffreestanding).
 */
#ifndef Z8UI_INTTYPES_H
#define Z8UI_INTTYPES_H

#include <stdint.h>

#if defined(__STDC_HOSTED__) && (__STDC_HOSTED__ == 1)
#include <inttypes.h>
#else
#define PRId8   "d"
#define PRIu8   "u"
#define PRIx8   "x"
#define PRIX8   "X"
#define PRId16  "d"
#define PRIu16  "u"
#define PRIx16  "x"
#define PRIX16  "X"
#define PRId32  "d"
#define PRIu32  "u"
#define PRIx32  "x"
#define PRIX32  "X"
#define PRId64  "ld"
#define PRIu64  "lu"
#define PRIx64  "lx"
#define PRIX64  "lX"
#define PRIdPTR "ld"
#define PRIuPTR "lu"
#define PRIxPTR "lx"
#define PRIXPTR "lX"
#endif

#endif /* Z8UI_INTTYPES_H */
