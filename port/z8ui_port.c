/**
 * @file z8ui_port.c
 * Freestanding LVGL 9.6.1 port implementation (zero .data/.bss on EL1).
 */
#include "z8ui_port.h"
#include "src/display/lv_display_private.h"

/* Bare-metal AArch64 EL1 stores the active z8ui_context_t pointer in a fixed
 * caller-owned DRAM slot (zero .data/.bss in the ELF image). Hosted tests
 * provide a static slot only when __STDC_HOSTED__ == 1. */
#if defined(__STDC_HOSTED__) && (__STDC_HOSTED__ == 1)
static z8ui_context_t *s_hosted_ctx = NULL;

void z8ui_port_bind_context(z8ui_context_t *ctx)
{
    s_hosted_ctx = ctx;
}

z8ui_context_t *z8ui_port_current_context(void)
{
    return s_hosted_ctx;
}
#else
#ifndef Z8UI_DRAM_CTX_SLOT_VA
/* Caller overrides via -DZ8UI_DRAM_CTX_SLOT_VA=... when linking into firmware. */
#define Z8UI_DRAM_CTX_SLOT_VA UINT64_C(0xA11724500)
#endif

void z8ui_port_bind_context(z8ui_context_t *ctx)
{
    *(z8ui_context_t * volatile *)(uintptr_t)Z8UI_DRAM_CTX_SLOT_VA = ctx;
}

z8ui_context_t *z8ui_port_current_context(void)
{
    return *(z8ui_context_t * volatile *)(uintptr_t)Z8UI_DRAM_CTX_SLOT_VA;
}
#endif

lv_global_t *z8ui_port_get_global(void)
{
    z8ui_context_t *ctx = z8ui_port_current_context();
    return ctx ? &ctx->lv_global : NULL;
}

void *z8ui_port_get_mem_pool(size_t size)
{
    z8ui_context_t *ctx = z8ui_port_current_context();
    if (!ctx || !ctx->mem_pool || ctx->mem_pool_bytes < size) {
        return NULL;
    }
    return ctx->mem_pool;
}

static void z8ui_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    (void)area;
    (void)px_map;
    z8ui_context_t *ctx = (z8ui_context_t *)lv_display_get_user_data(disp);
    if (ctx) {
        ++ctx->flush_count;
    }
    lv_display_flush_ready(disp);
}

int z8ui_init(z8ui_context_t *ctx,
              void *mem_pool,
              size_t mem_pool_bytes,
              uint32_t width,
              uint32_t height,
              uint32_t (*clock_cb)(void))
{
    if (!ctx || !mem_pool || mem_pool_bytes < LV_MEM_SIZE || width == 0u || height == 0u) {
        return -1;
    }

    uint8_t *raw = (uint8_t *)ctx;
    for (size_t i = 0; i < sizeof(*ctx); ++i) {
        raw[i] = 0u;
    }
    ctx->mem_pool = mem_pool;
    ctx->mem_pool_bytes = mem_pool_bytes;
    ctx->width = width;
    ctx->height = height;

    z8ui_port_bind_context(ctx);
    lv_init();
    if (clock_cb) {
        lv_tick_set_cb(clock_cb);
    }

    ctx->draw_unit = z8ui_draw_openvg_init();
    if (!ctx->draw_unit) {
        lv_deinit();
        z8ui_port_bind_context(NULL);
        return -1;
    }

    ctx->disp = lv_display_create((int32_t)width, (int32_t)height);
    if (!ctx->disp) {
        lv_deinit();
        z8ui_port_bind_context(NULL);
        return -1;
    }

    /* lv_display_create() sets bottom_layer bg_opa=255 (default white) when
     * LV_COLOR_FORMAT_DEFAULT has no alpha channel. Keep it transparent so
     * LV_OPA_TRANSP LiveView overlays (Guide, Enrollment HUD) never get painted
     * over with an opaque white backdrop while keeping dummy_buf untouched. */
    lv_obj_t *bottom_layer = lv_display_get_layer_bottom(ctx->disp);
    if (bottom_layer) {
        lv_obj_set_style_bg_opa(bottom_layer, LV_OPA_TRANSP, 0);
    }

    lv_display_set_user_data(ctx->disp, ctx);
    lv_display_set_flush_cb(ctx->disp, z8ui_flush_cb);
    /* Direct-command OpenVG draw unit does not write into a software pixel buffer.
     * Pass caller-owned 4-byte dummy buffer in FULL render mode so clean frames
     * (inv_p == 0) emit zero draw tasks and dirty frames repaint cleanly. */
    lv_display_set_buffers(ctx->disp, &ctx->dummy_buf, NULL,
                           width * height * 4u,
                           LV_DISPLAY_RENDER_MODE_FULL);

    /* Remove LVGL's internal refresh timer so lv_timer_handler() in update()
     * never triggers rendering outside Nikon's paint() callback. */
    lv_display_delete_refr_timer(ctx->disp);

    ctx->initialized = 1u;
    return 0;
}

void z8ui_resize(z8ui_context_t *ctx, uint32_t width, uint32_t height)
{
    if (!ctx || !ctx->initialized || !ctx->disp || width == 0u || height == 0u) {
        return;
    }
    if (ctx->width == width && ctx->height == height) {
        return;
    }
    z8ui_port_bind_context(ctx);
    ctx->width = width;
    ctx->height = height;
    lv_display_set_resolution(ctx->disp, (int32_t)width, (int32_t)height);
    z8ui_invalidate_all(ctx);
}

uint32_t z8ui_update(z8ui_context_t *ctx)
{
    if (!ctx || !ctx->initialized) {
        return UINT32_MAX;
    }
    z8ui_port_bind_context(ctx);
    uint32_t next_ms = lv_timer_handler();
    if (next_ms == LV_NO_TIMER_READY) {
        return UINT32_MAX;
    }
    return next_ms;
}

int z8ui_paint(z8ui_context_t *ctx,
               const z8ui_vg_ops_t *vg,
               int32_t vp_x, int32_t vp_y,
               int32_t vp_w, int32_t vp_h,
               int32_t surf_h)
{
    if (!ctx || !ctx->initialized || !ctx->disp || !ctx->draw_unit || !vg) {
        return -1;
    }
    z8ui_port_bind_context(ctx);

    /* If nothing is dirty, skip touching OpenVG entirely. */
    if (ctx->disp->inv_p == 0u) {
        return 0;
    }

    if (z8ui_draw_openvg_begin_frame(ctx->draw_unit, vg, vp_x, vp_y, vp_w, vp_h, surf_h) != 0) {
        (void)z8ui_draw_openvg_end_frame(ctx->draw_unit);
        return -1;
    }

    lv_display_refr_timer(NULL);

    return z8ui_draw_openvg_end_frame(ctx->draw_unit);
}

void z8ui_invalidate_all(z8ui_context_t *ctx)
{
    if (!ctx || !ctx->initialized || !ctx->disp) {
        return;
    }
    z8ui_port_bind_context(ctx);
    lv_obj_t *scr = lv_display_get_screen_active(ctx->disp);
    if (scr) {
        lv_obj_invalidate(scr);
    }
}

void z8ui_invalidate_area(z8ui_context_t *ctx,
                          int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    if (!ctx || !ctx->initialized || !ctx->disp) {
        return;
    }
    z8ui_port_bind_context(ctx);
    lv_obj_t *scr = lv_display_get_screen_active(ctx->disp);
    if (scr) {
        lv_area_t area = { .x1 = x1, .y1 = y1, .x2 = x2, .y2 = y2 };
        lv_obj_invalidate_area(scr, &area);
    }
}

void z8ui_release_vg(z8ui_context_t *ctx, const z8ui_vg_ops_t *vg)
{
    if (!ctx || !ctx->initialized || !ctx->draw_unit || !vg) {
        return;
    }
    z8ui_port_bind_context(ctx);
    z8ui_draw_openvg_release_vg(ctx->draw_unit, vg);
}

void z8ui_detach_vg(z8ui_context_t *ctx, z8ui_vg_detached_handles_t *out)
{
    if (!ctx || !ctx->initialized || !ctx->draw_unit || !out) {
        return;
    }
    z8ui_port_bind_context(ctx);
    z8ui_draw_openvg_detach_vg(ctx->draw_unit, out);
}

void z8ui_destroy_detached_vg(z8ui_vg_detached_handles_t *h, const z8ui_vg_ops_t *vg)
{
    z8ui_draw_openvg_destroy_detached(h, vg);
}

void z8ui_deinit(z8ui_context_t *ctx)
{
    if (!ctx || !ctx->initialized) {
        return;
    }
    z8ui_port_bind_context(ctx);
    lv_deinit();
    ctx->disp = NULL;
    ctx->draw_unit = NULL;
    ctx->initialized = 0u;
    z8ui_port_bind_context(NULL);
}
