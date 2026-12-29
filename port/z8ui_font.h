/**
 * @file z8ui_font.h
 * Isolated font adapter for Z8UI.
 *
 * Provides a zero-.data/.bss built-in ASCII font for Phase 1 bringing-up and
 * an optional runtime provider hook for future face_outline.h or upstream
 * native font integration without modifying the OpenVG Draw Unit.
 */
#ifndef Z8UI_FONT_H
#define Z8UI_FONT_H

#include <stdbool.h>
#include <stdint.h>
#include "lvgl/lvgl.h"

typedef struct {
    bool (*get_glyph_dsc)(void *user_data, uint32_t unicode,
                          uint16_t *adv_w, uint16_t *box_w, uint16_t *box_h,
                          int16_t *ofs_x, int16_t *ofs_y);
    bool (*rasterize_a8)(void *user_data, uint32_t unicode,
                         uint8_t *dst, uint32_t stride,
                         uint16_t box_w, uint16_t box_h);
    void *user_data;
} z8ui_font_provider_t;

/* Default 16px LVGL font used when LV_FONT_DEFAULT is selected. */
extern const lv_font_t z8ui_font_default;

/* Attach or clear an optional external glyph provider on a caller-owned font
 * instance without static mutable state. */
void z8ui_font_init_with_provider(lv_font_t *out_font,
                                  const z8ui_font_provider_t *provider,
                                  int32_t line_height,
                                  int32_t base_line);

#endif /* Z8UI_FONT_H */
