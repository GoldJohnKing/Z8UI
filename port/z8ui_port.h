/**
 * @file z8ui_port.h
 * Caller-owned freestanding LVGL 9.6.1 runtime context for Z8UI.
 */
#ifndef Z8UI_PORT_H
#define Z8UI_PORT_H

#include <stddef.h>
#include <stdint.h>
#include "lvgl/lvgl.h"
#include "src/core/lv_global.h"
#include "z8ui_draw_openvg.h"

typedef struct {
    lv_global_t lv_global;
    void *mem_pool;
    size_t mem_pool_bytes;
    uint32_t dummy_buf;
    lv_display_t *disp;
    z8ui_vg_draw_unit_t *draw_unit;
    uint32_t width;
    uint32_t height;
    uint32_t flush_count;
    uint8_t initialized;
} z8ui_context_t;

/* Bare-metal EL1 binds the active z8ui_context_t pointer in a caller-owned
 * DRAM slot (zero .data/.bss in ROM). On hosted builds a runtime hook binds it. */
void z8ui_port_bind_context(z8ui_context_t *ctx);
z8ui_context_t *z8ui_port_current_context(void);

/* Initialize LVGL 9.6.1, bind monotonic millisecond clock, delete LVGL's
 * automatic refresh timer, and register the OpenVG Draw Unit. */
int z8ui_init(z8ui_context_t *ctx,
              void *mem_pool,
              size_t mem_pool_bytes,
              uint32_t width,
              uint32_t height,
              uint32_t (*clock_cb)(void));

/* Update viewport resolution (e.g. LCD <-> EVF retarget). */
void z8ui_resize(z8ui_context_t *ctx, uint32_t width, uint32_t height);

/* Phase 1 (outside GUI lock): run lv_timer_handler() and return next delay ms
 * (UINT32_MAX when no timer is pending). Never flushes or calls OpenVG. */
uint32_t z8ui_update(z8ui_context_t *ctx);

/* Phase 2 (inside GUI + graphics + VG RPC locks): synchronously flush any
 * dirty LVGL areas through the OpenVG Draw Unit. Does nothing if clean. */
int z8ui_paint(z8ui_context_t *ctx,
               const z8ui_vg_ops_t *vg,
               int32_t vp_x, int32_t vp_y,
               int32_t vp_w, int32_t vp_h,
               int32_t surf_h);

/* Force full-screen or partial dirty invalidation (e.g. after native overwrite). */
void z8ui_invalidate_all(z8ui_context_t *ctx);
void z8ui_invalidate_area(z8ui_context_t *ctx,
                          int32_t x1, int32_t y1, int32_t x2, int32_t y2);

/* Release all retained OpenVG handles (call while VG context is valid) and
 * tear down LVGL cleanly. */
void z8ui_release_vg(z8ui_context_t *ctx, const z8ui_vg_ops_t *vg);
void z8ui_detach_vg(z8ui_context_t *ctx, z8ui_vg_detached_handles_t *out);
void z8ui_destroy_detached_vg(z8ui_vg_detached_handles_t *h, const z8ui_vg_ops_t *vg);
void z8ui_deinit(z8ui_context_t *ctx);

#endif /* Z8UI_PORT_H */
