/**
 * @file z8ui_backend.c
 * ZpBackend bridge implementation (pure .text/.rodata, zero .data/.bss).
 */
#include "z8ui_backend.h"

#if defined(Z8_UI_DIRECT_PAINT) && Z8_UI_DIRECT_PAINT

static uint32_t profile_create_path_f32(uintptr_t raw_fn)
{
    return fx_native_vg_create_path(raw_fn);
}

void z8ui_vg_ops_from_profile(z8ui_vg_ops_t *out,
                              const FxNativeDisplayProfile *prof,
                              const z8ui_backend_ctx_t *bctx)
{
    if (!out || !prof) {
        return;
    }
    uint8_t *raw = (uint8_t *)out;
    for (size_t i = 0; i < sizeof(*out); ++i) {
        raw[i] = 0u;
    }
    out->create_path_f32  = profile_create_path_f32;
    out->vgCreatePath_raw = prof->vgCreatePath;
    out->vgClearPath      = (void (*)(uint32_t, uint32_t))(uintptr_t)prof->vgClearPath;
    out->vgDestroyPath    = (void (*)(uint32_t))(uintptr_t)prof->vgDestroyPath;
    out->vgAppendPathData = (void (*)(uint32_t, int32_t, const uint8_t *, const void *))(uintptr_t)prof->vgAppendPathData;
    out->vgDrawPath       = (void (*)(uint32_t, uint32_t))(uintptr_t)prof->vgDrawPath;
    out->vgCreatePaint    = (uint32_t (*)(void))(uintptr_t)prof->vgCreatePaint;
    out->vgDestroyPaint   = (void (*)(uint32_t))(uintptr_t)prof->vgDestroyPaint;
    out->vgSetPaint       = (void (*)(uint32_t, uint32_t))(uintptr_t)prof->vgSetPaint;
    out->vgGetPaint       = (uint32_t (*)(uint32_t))(uintptr_t)prof->vgGetPaint;
    out->vgSetParameteri  = (void (*)(uint32_t, uint32_t, int32_t))(uintptr_t)prof->vgSetParameteri;
    out->vgSetParameterfv = (void (*)(uint32_t, uint32_t, int32_t, const void *))(uintptr_t)prof->vgSetParameterfv;
    out->vgCreateImage    = (uint32_t (*)(uint32_t, int32_t, int32_t, uint32_t))(uintptr_t)prof->vgCreateImage;
    out->vgDestroyImage   = (void (*)(uint32_t))(uintptr_t)prof->vgDestroyImage;
    out->vgImageSubData   = (void (*)(uint32_t, const void *, int32_t, uint32_t, int32_t, int32_t, int32_t, int32_t))(uintptr_t)prof->vgImageSubData;
    out->vgDrawImage      = (void (*)(uint32_t))(uintptr_t)prof->vgDrawImage;
    out->vgGetError       = (uint32_t (*)(void))(uintptr_t)prof->vgGetError;
    out->vgSeti           = (void (*)(uint32_t, int32_t))(uintptr_t)prof->vgSeti;
    out->vgGeti           = (uint32_t (*)(uint32_t))(uintptr_t)prof->vgGeti;
    out->vgSetfv          = (void (*)(uint32_t, int32_t, const void *))(uintptr_t)prof->vgSetfv;
    out->vgGetfv          = (void (*)(uint32_t, int32_t, void *))(uintptr_t)prof->vgGetfv;
    out->vgLoadMatrix     = (void (*)(const void *))(uintptr_t)prof->vgLoadMatrix;
    out->vgGetMatrix      = (void (*)(void *))(uintptr_t)prof->vgGetMatrix;
    out->vgClear          = (void (*)(int32_t, int32_t, int32_t, int32_t))(uintptr_t)prof->vgClear;

    if (bctx) {
        out->vgSetiv      = bctx->opt_vgSetiv;
        out->vgGetiv      = bctx->opt_vgGetiv;
        out->vgChildImage = bctx->opt_vgChildImage;
    }
}

static FxResult backend_update(void *ctx_ptr, const ZpView *view,
                               uint32_t now_ms, uint32_t *next_ms)
{
    z8ui_backend_ctx_t *bctx = (z8ui_backend_ctx_t *)ctx_ptr;
    if (!bctx || !bctx->ui.initialized || !view || !next_ms) {
        return FX_ARGUMENT;
    }

    /* Resize LVGL display if view bounds changed (e.g. LCD <-> EVF). */
    if (view->width > 0u && view->height > 0u) {
        z8ui_resize(&bctx->ui, view->width, view->height);
    }

    if (bctx->on_update) {
        FxResult rc = bctx->on_update(bctx->user_data, &bctx->ui, view, now_ms);
        if (rc != FX_OK) {
            return rc;
        }
    }

    /* On generation change, force full repaint so native overlay starts clean. */
    if (bctx->last_generation != view->generation) {
        bctx->last_generation = view->generation;
        z8ui_invalidate_all(&bctx->ui);
    }

    *next_ms = z8ui_update(&bctx->ui);
    return FX_OK;
}

static FxResult backend_paint(void *ctx_ptr, const ZpPaintTarget *target)
{
    z8ui_backend_ctx_t *bctx = (z8ui_backend_ctx_t *)ctx_ptr;
    if (!bctx || !bctx->ui.initialized || !target || !target->vg) {
        return FX_ARGUMENT;
    }
    z8ui_vg_ops_t vg;
    z8ui_vg_ops_from_profile(&vg, target->vg, bctx);

    if (bctx->last_output_epoch != target->output.epoch) {
        bctx->last_output_epoch = target->output.epoch;
        z8ui_invalidate_all(&bctx->ui);
    }

    int rc = z8ui_paint(&bctx->ui, &vg,
                        (int32_t)target->viewport.x,
                        (int32_t)target->viewport.y,
                        (int32_t)target->viewport.w,
                        (int32_t)target->viewport.h,
                        (int32_t)target->output.height);
    return (rc == 0) ? FX_OK : FX_IO;
}

const ZpBackend z8ui_zp_backend = {
    .update = backend_update,
    .paint  = backend_paint,
};

void z8ui_backend_request_repaint(z8ui_backend_ctx_t *bctx, ZpNative *native)
{
    if (bctx && bctx->ui.initialized) {
        z8ui_invalidate_all(&bctx->ui);
    }
    if (native) {
        zp_native_request(native);
    }
}

#endif /* Z8_UI_DIRECT_PAINT */
