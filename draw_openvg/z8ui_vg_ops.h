/**
 * @file z8ui_vg_ops.h
 * Integer-only OpenVG 1.1 function table and IEEE-754 bit helpers.
 *
 * Strictly safe under AArch64 -mgeneral-regs-only (zero FP registers in C).
 */
#ifndef Z8UI_VG_OPS_H
#define Z8UI_VG_OPS_H

#include <stdint.h>

/* OpenVG 1.1 enum constants (EXPEED 7 / Khronos OpenVG 1.1). */
#define Z8UI_VG_MATRIX_MODE           0x1100u
#define Z8UI_VG_FILL_RULE             0x1101u
#define Z8UI_VG_IMAGE_QUALITY         0x1102u
#define Z8UI_VG_BLEND_MODE            0x1104u
#define Z8UI_VG_IMAGE_MODE            0x1105u
#define Z8UI_VG_SCISSOR_RECTS         0x1106u
#define Z8UI_VG_STROKE_LINE_WIDTH     0x1110u
#define Z8UI_VG_STROKE_CAP_STYLE      0x1111u
#define Z8UI_VG_STROKE_JOIN_STYLE     0x1112u
#define Z8UI_VG_STROKE_MITER_LIMIT    0x1113u
#define Z8UI_VG_CLEAR_COLOR           0x1121u
#define Z8UI_VG_MASKING               0x1130u
#define Z8UI_VG_SCISSORING            0x1131u
#define Z8UI_VG_COLOR_TRANSFORM       0x1170u

#define Z8UI_VG_MATRIX_PATH           0x1400
#define Z8UI_VG_MATRIX_IMAGE          0x1401

#define Z8UI_VG_CAP_BUTT              0x1700
#define Z8UI_VG_CAP_ROUND             0x1701
#define Z8UI_VG_CAP_SQUARE            0x1702

#define Z8UI_VG_JOIN_MITER            0x1800
#define Z8UI_VG_JOIN_ROUND            0x1801
#define Z8UI_VG_JOIN_BEVEL            0x1802

#define Z8UI_VG_EVEN_ODD              0x1900
#define Z8UI_VG_NON_ZERO              0x1901

#define Z8UI_VG_PAINT_TYPE            0x1A00u
#define Z8UI_VG_PAINT_COLOR           0x1A01u
#define Z8UI_VG_PAINT_TYPE_COLOR      0x1B00

#define Z8UI_VG_DRAW_IMAGE_NORMAL     0x1F00
#define Z8UI_VG_DRAW_IMAGE_MULTIPLY   0x1F01
#define Z8UI_VG_DRAW_IMAGE_STENCIL    0x1F02

#define Z8UI_VG_BLEND_SRC_OVER        0x2001

#define Z8UI_VG_STROKE_PATH           (1u << 0)
#define Z8UI_VG_FILL_PATH             (1u << 1)

#define Z8UI_VG_BAD_HANDLE_ERROR      0x1000u

/* Path segment commands (absolute). */
#define Z8UI_VG_CLOSE_PATH            0x00u
#define Z8UI_VG_MOVE_TO_ABS           0x02u
#define Z8UI_VG_LINE_TO_ABS           0x04u
#define Z8UI_VG_HLINE_TO_ABS          0x06u
#define Z8UI_VG_VLINE_TO_ABS          0x08u
#define Z8UI_VG_SCCWARC_TO_ABS        0x14u
#define Z8UI_VG_SCWARC_TO_ABS         0x16u

#define Z8UI_VG_FMT_SABGR_8888        193u
#define Z8UI_VG_IMG_QUALITY_NONAA     (1u << 0)
#define Z8UI_VG_IMG_QUALITY_FASTER    (1u << 1)
#define Z8UI_VG_IMG_QUALITY_BETTER    (1u << 2)

#define Z8UI_VG_F32_ZERO              0x00000000u
#define Z8UI_VG_F32_HALF              0x3F000000u
#define Z8UI_VG_F32_ONE               0x3F800000u

typedef struct {
    /* Path creation wrapper: either ZpVg's zero-arg create_path() or a raw trampoline. */
    uint32_t (*create_path)(void);
    uint32_t (*create_path_f32)(uintptr_t raw_fn);
    uintptr_t vgCreatePath_raw;

    /* Required OpenVG 1.1 entries (all present in FxNativeDisplayProfile). */
    void     (*vgClearPath)(uint32_t path, uint32_t capabilities);
    void     (*vgDestroyPath)(uint32_t path);
    void     (*vgAppendPathData)(uint32_t path, int32_t num_segments,
                                 const uint8_t *segments, const void *coords);
    void     (*vgDrawPath)(uint32_t path, uint32_t paint_modes);

    uint32_t (*vgCreatePaint)(void);
    void     (*vgDestroyPaint)(uint32_t paint);
    void     (*vgSetPaint)(uint32_t paint, uint32_t paint_modes);
    uint32_t (*vgGetPaint)(uint32_t paint_mode);
    void     (*vgSetParameteri)(uint32_t obj, uint32_t param_type, int32_t value);
    void     (*vgSetParameterfv)(uint32_t obj, uint32_t param_type,
                                 int32_t count, const void *values_f32);

    uint32_t (*vgCreateImage)(uint32_t format, int32_t width, int32_t height,
                              uint32_t allowed_quality);
    void     (*vgDestroyImage)(uint32_t image);
    void     (*vgImageSubData)(uint32_t image, const void *data, int32_t data_stride,
                               uint32_t data_format, int32_t x, int32_t y,
                               int32_t width, int32_t height);
    void     (*vgDrawImage)(uint32_t image);

    uint32_t (*vgGetError)(void);
    void     (*vgSeti)(uint32_t param_type, int32_t value);
    uint32_t (*vgGeti)(uint32_t param_type);
    void     (*vgSetfv)(uint32_t param_type, int32_t count, const void *values_f32);
    void     (*vgGetfv)(uint32_t param_type, int32_t count, void *values_f32);
    void     (*vgLoadMatrix)(const void *matrix_f32);
    void     (*vgGetMatrix)(void *matrix_f32);
    void     (*vgClear)(int32_t x, int32_t y, int32_t width, int32_t height);

    /* Optional OpenVG 1.1 entries (may be NULL until added to FxNativeDisplayProfile). */
    void     (*vgSetiv)(uint32_t param_type, int32_t count, const int32_t *values);
    void     (*vgGetiv)(uint32_t param_type, int32_t count, int32_t *values);
    uint32_t (*vgChildImage)(uint32_t parent, int32_t x, int32_t y,
                             int32_t width, int32_t height);
} z8ui_vg_ops_t;

#ifdef __aarch64__
uint32_t z8ui_vg_create_path_f32_tramp(uintptr_t vg_create_path_fn);
#endif

/* Pure integer IEEE-754 binary32 conversions (zero FP registers). */
static inline uint32_t z8ui_u32_to_f32(uint32_t v)
{
    if (v == 0u) {
        return 0u;
    }
    uint32_t msb = 31u - (uint32_t)__builtin_clz(v);
    uint32_t frac = (msb <= 23u) ? ((v << (23u - msb)) & 0x7FFFFFu)
                                 : ((v >> (msb - 23u)) & 0x7FFFFFu);
    return ((127u + msb) << 23) | frac;
}

static inline uint32_t z8ui_i32_to_f32(int32_t v)
{
    if (v == 0) {
        return 0u;
    }
    uint32_t sign = 0u;
    uint32_t mag;
    if (v < 0) {
        sign = 0x80000000u;
        mag = (uint32_t)(-(int64_t)v);
    } else {
        mag = (uint32_t)v;
    }
    return sign | z8ui_u32_to_f32(mag);
}

/* Convert fixed-point half-pixel value (2 * x, i.e., units of 0.5) to IEEE-754 f32. */
static inline uint32_t z8ui_half_i32_to_f32(int32_t v_times_2)
{
    if (v_times_2 == 0) {
        return 0u;
    }
    uint32_t bits = z8ui_i32_to_f32(v_times_2);
    /* Subtract 1 from exponent (multiply by 0.5). Safe for all |v_times_2| >= 1. */
    return bits - (1u << 23);
}

/* Convert ratio num/den (num > 0, den > 0) to nearest IEEE-754 f32. */
static inline uint32_t z8ui_ratio_to_f32(uint32_t num, uint32_t den)
{
    if (num == 0u || den == 0u) {
        return 0u;
    }
    int32_t exp = (int32_t)__builtin_clz(den) - (int32_t)__builtin_clz(num);
    int less = (exp >= 0) ? ((uint64_t)num < ((uint64_t)den << exp))
                          : (((uint64_t)num << -exp) < (uint64_t)den);
    if (less) {
        --exp;
    }
    uint64_t scaled = (exp >= 0) ? (((uint64_t)num << 23) >> exp)
                                 : ((uint64_t)num << (23 - exp));
    /* Use exact 64-bit shift when exp >= 0 by scaling den instead if needed. */
    if (exp > 0) {
        uint64_t s_num = (uint64_t)num << 23;
        uint64_t s_den = (uint64_t)den << exp;
        uint64_t quot = s_num / s_den;
        uint64_t rem = s_num % s_den;
        if (rem * 2u > s_den || (rem * 2u == s_den && (quot & 1u) != 0u)) {
            ++quot;
            if (quot == (1ULL << 24)) {
                quot >>= 1;
                ++exp;
            }
        }
        return ((uint32_t)(127 + exp) << 23) | ((uint32_t)quot & 0x7FFFFFu);
    } else {
        uint64_t quot = scaled / den;
        uint64_t rem = scaled % den;
        if (rem * 2u > den || (rem * 2u == den && (quot & 1u) != 0u)) {
            ++quot;
            if (quot == (1ULL << 24)) {
                quot >>= 1;
                ++exp;
            }
        }
        return ((uint32_t)(127 + exp) << 23) | ((uint32_t)quot & 0x7FFFFFu);
    }
}

static inline uint32_t z8ui_u8_norm_to_f32(uint8_t c)
{
    if (c == 0u) {
        return 0u;
    }
    if (c == 255u) {
        return Z8UI_VG_F32_ONE;
    }
    return z8ui_ratio_to_f32((uint32_t)c, 255u);
}

#endif /* Z8UI_VG_OPS_H */
