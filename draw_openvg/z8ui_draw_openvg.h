/**
 * @file z8ui_draw_openvg.h
 * Native OpenVG 1.1 Draw Unit for LVGL 9.6.1.
 */
#ifndef Z8UI_DRAW_OPENVG_H
#define Z8UI_DRAW_OPENVG_H

#include <stdint.h>
#include "lvgl/lvgl.h"
#include "z8ui_vg_ops.h"

#define Z8UI_DRAW_UNIT_ID_OPENVG 10u
#define Z8UI_VG_IMG_CACHE_SLOTS  320u

typedef struct {
    uint32_t handle;
    const void *key_ptr;
    uint32_t key_id;
    uint32_t tint_rgba;
    uint16_t width;
    uint16_t height;
    uint8_t kind;     /* 1 = tinted glyph RGBA, 2 = image, 3 = 1x1 solid RGBA */
    uint8_t format;   /* lv_color_format_t */
    uint8_t used;
    uint8_t _pad;
    uint32_t last_use;
} z8ui_vg_img_slot_t;

typedef struct z8ui_vg_draw_unit_s z8ui_vg_draw_unit_t;

/* Orphaned OpenVG handles extracted before LVGL teardown outside a VG context,
 * to be destroyed deterministically on the next valid OpenVG paint/release call. */
typedef struct {
    uint32_t paths[2];
    uint32_t path_count;
    uint32_t paints[4];
    uint32_t paint_count;
    uint32_t images[Z8UI_VG_IMG_CACHE_SLOTS];
    uint32_t image_count;
} z8ui_vg_detached_handles_t;

typedef struct {
    uint32_t draw_tasks;
    uint32_t fill_tasks;
    uint32_t border_tasks;
    uint32_t line_tasks;
    uint32_t label_tasks;
    uint32_t image_tasks;
    uint32_t cache_hits;
    uint32_t cache_misses;
    uint32_t cache_evictions;
    uint32_t vg_errors;
} z8ui_vg_stats_t;

/* Register the OpenVG draw unit with LVGL (must be called after lv_init()). */
z8ui_vg_draw_unit_t *z8ui_draw_openvg_init(void);

/* Begin/end a synchronous OpenVG paint frame (called inside host VG locks). */
int z8ui_draw_openvg_begin_frame(z8ui_vg_draw_unit_t *u,
                                 const z8ui_vg_ops_t *vg,
                                 int32_t vp_x, int32_t vp_y,
                                 int32_t vp_w, int32_t vp_h,
                                 int32_t surf_h);
int z8ui_draw_openvg_end_frame(z8ui_vg_draw_unit_t *u);

/* Destroy all retained VGPath, VGPaint, and cached VGImage handles.
 * Must be called while a valid OpenVG context is active before page teardown. */
void z8ui_draw_openvg_release_vg(z8ui_vg_draw_unit_t *u, const z8ui_vg_ops_t *vg);
void z8ui_draw_openvg_detach_vg(z8ui_vg_draw_unit_t *u, z8ui_vg_detached_handles_t *out);
void z8ui_draw_openvg_destroy_detached(z8ui_vg_detached_handles_t *h, const z8ui_vg_ops_t *vg);

/* Configure logical-to-physical rotation (0, 90 CW, or 270 CCW degrees). */
void z8ui_draw_openvg_set_rotation(z8ui_vg_draw_unit_t *u, uint16_t rot_deg);

/* Enable/disable transparent clear of viewport at begin_frame() for overlays. */
void z8ui_draw_openvg_set_clear_transparent(z8ui_vg_draw_unit_t *u, uint8_t enable);

/* Evict cached VGImage entries referencing data_ptr (must be called under VG lock). */
void z8ui_draw_openvg_invalidate_img(z8ui_vg_draw_unit_t *u, const z8ui_vg_ops_t *vg,
                                     const void *data_ptr);

/* Query draw/cache statistics for testing and profiling. */
void z8ui_draw_openvg_get_stats(const z8ui_vg_draw_unit_t *u, z8ui_vg_stats_t *out);
void z8ui_draw_openvg_reset_stats(z8ui_vg_draw_unit_t *u);

#endif /* Z8UI_DRAW_OPENVG_H */
