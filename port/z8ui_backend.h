/**
 * @file z8ui_backend.h
 * ZpBackend bridge connecting Z8UI to z8-ui / z8-extended direct-paint hooks.
 */
#ifndef Z8UI_BACKEND_H
#define Z8UI_BACKEND_H

#include "z8ui_port.h"

#if defined(Z8_UI_DIRECT_PAINT) && Z8_UI_DIRECT_PAINT
#include "z8_backend.h"
#include "z8_present_native.h"

typedef struct {
    z8ui_context_t ui;
    /* Optional per-frame view sync callback run inside update() outside GUI lock. */
    FxResult (*on_update)(void *user_data, z8ui_context_t *ui,
                          const ZpView *view, uint32_t now_ms);
    void *user_data;
    uint32_t last_generation;
    uint32_t last_output_epoch;
    uint8_t  release_vg_pending;
    uint8_t  reset_vg_cache_pending;
    z8ui_vg_detached_handles_t *detached_vg;
} z8ui_backend_ctx_t;

/* Populate z8ui_vg_ops_t directly from upstream ZpVg (includes vgSetiv/vgGetiv/vgChildImage). */
void z8ui_vg_ops_from_zp_vg(z8ui_vg_ops_t *out, const ZpVg *zp_vg);

/* Constant ZpBackend callback table (pure .rodata, zero .data/.bss). */
extern const ZpBackend z8ui_zp_backend;

/* Mark LVGL dirty and schedule repaint on ZpNative (e.g. after native overwrite). */
void z8ui_backend_request_repaint(z8ui_backend_ctx_t *bctx, ZpNative *native);

#endif /* Z8_UI_DIRECT_PAINT */
#endif /* Z8UI_BACKEND_H */
