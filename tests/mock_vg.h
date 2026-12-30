/**
 * @file mock_vg.h
 * Stateful OpenVG 1.1 mock for host unit and integration testing.
 */
#ifndef Z8UI_MOCK_VG_H
#define Z8UI_MOCK_VG_H

#include <stdint.h>
#include "z8ui_vg_ops.h"

#define MOCK_VG_MAX_HANDLES 512u
#define MOCK_VG_MAX_SEGS    64u
#define MOCK_VG_MAX_COORDS  128u
#define MOCK_VG_MAX_DRAWS   256u

typedef struct {
    uint8_t kind; /* 1 = path, 2 = image */
    uint32_t paint_modes;
    int32_t num_segs;
    uint8_t segs[MOCK_VG_MAX_SEGS];
    int32_t num_coords;
    uint32_t coords_f32[MOCK_VG_MAX_COORDS];
    uint32_t fill_rgba_f32[4];
    uint32_t stroke_rgba_f32[4];
    uint32_t stroke_width_f32;
    int32_t stroke_cap;
    int32_t image_mode;
    uint32_t image_handle;
    uint32_t image_mtx_f32[9];
    int32_t scissoring;
    int32_t scissor_rect[4];
} mock_vg_draw_rec_t;

typedef struct {
    /* Current VG context state. */
    int32_t  matrix_mode;
    uint32_t path_mtx[9];
    uint32_t image_mtx[9];
    uint32_t fill_paint;
    uint32_t stroke_paint;
    uint32_t stroke_width_f32;
    uint32_t stroke_miter_f32;
    int32_t  stroke_cap;
    int32_t  stroke_join;
    int32_t  fill_rule;
    int32_t  image_mode;
    int32_t  image_quality;
    int32_t  blend_mode;
    int32_t  masking;
    int32_t  color_transform;
    int32_t  scissoring;
    int32_t  scissor_rect[4];
    uint32_t clear_color[4];
    uint32_t clear_calls;
    uint32_t error;

    /* Handle tracking. */
    uint8_t  path_alive[MOCK_VG_MAX_HANDLES];
    uint8_t  path_segs[MOCK_VG_MAX_HANDLES][MOCK_VG_MAX_SEGS];
    int32_t  path_num_segs[MOCK_VG_MAX_HANDLES];
    uint32_t path_coords[MOCK_VG_MAX_HANDLES][MOCK_VG_MAX_COORDS];
    int32_t  path_num_coords[MOCK_VG_MAX_HANDLES];

    uint8_t  paint_alive[MOCK_VG_MAX_HANDLES];
    uint32_t paint_rgba[MOCK_VG_MAX_HANDLES][4];
    int32_t  paint_type[MOCK_VG_MAX_HANDLES];

    uint8_t  image_alive[MOCK_VG_MAX_HANDLES];
    int32_t  image_w[MOCK_VG_MAX_HANDLES];
    int32_t  image_h[MOCK_VG_MAX_HANDLES];
    uint32_t image_uploads[MOCK_VG_MAX_HANDLES];

    uint32_t live_paths;
    uint32_t live_paints;
    uint32_t live_images;
    uint32_t total_create_path;
    uint32_t total_create_paint;
    uint32_t total_create_image;
    uint32_t total_subdata_calls;
    uint32_t total_draw_path;
    uint32_t total_draw_image;
    uint32_t total_vg_calls;
    uint32_t invalid_handle_errs;

    /* Recorded draws. */
    mock_vg_draw_rec_t draws[MOCK_VG_MAX_DRAWS];
    uint32_t draw_count;
} mock_vg_state_t;

void mock_vg_init(mock_vg_state_t *st);
void mock_vg_bind(mock_vg_state_t *st);
void mock_vg_fill_ops(z8ui_vg_ops_t *ops, int enable_scissor_iv);
void mock_vg_reset_draws(mock_vg_state_t *st);

/* Direct C functions matching Nikon OpenVG signatures (for FxNativeDisplayProfile). */
uint32_t mock_vg_create_path_f32(uintptr_t raw_fn);
void     mock_vg_clear_path(uint32_t path, uint32_t caps);
void     mock_vg_destroy_path(uint32_t path);
void     mock_vg_append_path_data(uint32_t path, int32_t num_segs,
                                  const uint8_t *segs, const void *coords);
void     mock_vg_draw_path(uint32_t path, uint32_t paint_modes);
uint32_t mock_vg_create_paint(void);
void     mock_vg_destroy_paint(uint32_t paint);
void     mock_vg_set_paint(uint32_t paint, uint32_t paint_modes);
uint32_t mock_vg_get_paint(uint32_t paint_mode);
void     mock_vg_set_parameteri(uint32_t obj, uint32_t param, int32_t val);
void     mock_vg_set_parameterfv(uint32_t obj, uint32_t param, int32_t cnt, const void *vals);
uint32_t mock_vg_create_image(uint32_t fmt, int32_t w, int32_t h, uint32_t quality);
void     mock_vg_destroy_image(uint32_t img);
void     mock_vg_image_sub_data(uint32_t img, const void *data, int32_t stride,
                                uint32_t fmt, int32_t x, int32_t y, int32_t w, int32_t h);
void     mock_vg_draw_image(uint32_t img);
uint32_t mock_vg_get_error(void);
void     mock_vg_seti(uint32_t param, int32_t val);
uint32_t mock_vg_geti(uint32_t param);
void     mock_vg_setfv(uint32_t param, int32_t cnt, const void *vals);
void     mock_vg_getfv(uint32_t param, int32_t cnt, void *vals);
void     mock_vg_setiv(uint32_t param, int32_t cnt, const int32_t *vals);
void     mock_vg_getiv(uint32_t param, int32_t cnt, int32_t *vals);
void     mock_vg_load_matrix(const void *m);
void     mock_vg_get_matrix(void *m);
void     mock_vg_clear(int32_t x, int32_t y, int32_t w, int32_t h);

#endif /* Z8UI_MOCK_VG_H */
