/**
 * @file z8ui_backend.c
 * ZpBackend bridge implementation against z8-ui sdk/z8_backend.h (zero .data/.bss).
 */
#include "z8ui_backend.h"

#if defined(Z8_UI_DIRECT_PAINT) && Z8_UI_DIRECT_PAINT

void z8ui_vg_ops_from_zp_vg(z8ui_vg_ops_t *out, const ZpVg *zp_vg)
{
    if (!out || !zp_vg) {
        return;
    }
    uint8_t *raw = (uint8_t *)out;
    for (size_t i = 0; i < sizeof(*out); ++i) {
        raw[i] = 0u;
    }
    out->create_path      = zp_vg->create_path;
    out->vgClearPath      = zp_vg->vgClearPath;
    out->vgDestroyPath    = zp_vg->vgDestroyPath;
    out->vgAppendPathData = zp_vg->vgAppendPathData;
    out->vgDrawPath       = zp_vg->vgDrawPath;
    out->vgCreatePaint    = zp_vg->vgCreatePaint;
    out->vgDestroyPaint   = zp_vg->vgDestroyPaint;
    out->vgSetPaint       = zp_vg->vgSetPaint;
    out->vgGetPaint       = zp_vg->vgGetPaint;
    out->vgSetParameteri  = zp_vg->vgSetParameteri;
    out->vgSetParameterfv = zp_vg->vgSetParameterfv;
    out->vgCreateImage    = zp_vg->vgCreateImage;
    out->vgDestroyImage   = zp_vg->vgDestroyImage;
    out->vgImageSubData   = zp_vg->vgImageSubData;
    out->vgDrawImage      = zp_vg->vgDrawImage;
    out->vgGetError       = zp_vg->vgGetError;
    out->vgSeti           = zp_vg->vgSeti;
    out->vgGeti           = zp_vg->vgGeti;
    out->vgSetfv          = zp_vg->vgSetfv;
    out->vgGetfv          = zp_vg->vgGetfv;
    out->vgLoadMatrix     = zp_vg->vgLoadMatrix;
    out->vgGetMatrix      = zp_vg->vgGetMatrix;
    out->vgClear          = zp_vg->vgClear;
    out->vgSetiv          = zp_vg->vgSetiv;
    out->vgGetiv          = zp_vg->vgGetiv;
    out->vgChildImage     = zp_vg->vgChildImage;
}

static FxResult backend_update(void *ctx_ptr, const ZpView *view,
                               uint32_t now_ms, uint32_t *next_ms)
{
    z8ui_backend_ctx_t *bctx = (z8ui_backend_ctx_t *)ctx_ptr;
    if (!bctx || !bctx->ui.initialized || !view || !next_ms) {
        return FX_ARGUMENT;
    }

    if (view->width > 0u && view->height > 0u) {
        z8ui_resize(&bctx->ui, view->width, view->height);
    }

    if (bctx->release_vg_pending) {
        *next_ms = UINT32_MAX;
        return FX_OK;
    }

    if (bctx->on_update) {
        FxResult rc = bctx->on_update(bctx->user_data, &bctx->ui, view, now_ms);
        if (rc != FX_OK) {
            return rc;
        }
    }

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
    z8ui_vg_ops_from_zp_vg(&vg, target->vg);

    if (bctx->detached_vg) {
        z8ui_destroy_detached_vg(bctx->detached_vg, &vg);
    }

    if (bctx->release_vg_pending) {
        z8ui_release_vg(&bctx->ui, &vg);
        bctx->release_vg_pending = 0u;
        return FX_EMPTY;
    }

    if (bctx->reset_vg_cache_pending) {
        z8ui_release_vg(&bctx->ui, &vg);
        bctx->reset_vg_cache_pending = 0u;
        z8ui_invalidate_all(&bctx->ui);
    }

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
