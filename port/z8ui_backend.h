/**
 * @file z8ui_backend.h
 * ZpBackend bridge connecting Z8UI to z8-extended direct-paint host hooks.
 */
#ifndef Z8UI_BACKEND_H
#define Z8UI_BACKEND_H

#include "z8ui_port.h"

#if defined(Z8_UI_DIRECT_PAINT) && Z8_UI_DIRECT_PAINT
#include "z8_present_native.h"

typedef struct {
    z8ui_context_t ui;
    /* Optional per-frame view sync callback run inside update() outside GUI lock. */
    FxResult (*on_update)(void *user_data, z8ui_context_t *ui,
                          const ZpView *view, uint32_t now_ms);
    void *user_data;
    /* Optional extended VG hooks not yet in FxNativeDisplayProfile (NULL if absent). */
    void (*opt_vgSetiv)(uint32_t param_type, int32_t count, const int32_t *values);
    void (*opt_vgGetiv)(uint32_t param_type, int32_t count, int32_t *values);
    uint32_t (*opt_vgChildImage)(uint32_t parent, int32_t x, int32_t y,
                                 int32_t width, int32_t height);
    uint32_t last_generation;
    uint32_t last_output_epoch;
} z8ui_backend_ctx_t;

/* Populate a z8ui_vg_ops_t table from FxNativeDisplayProfile. */
void z8ui_vg_ops_from_profile(z8ui_vg_ops_t *out,
                              const FxNativeDisplayProfile *prof,
                              const z8ui_backend_ctx_t *bctx);

/* Constant ZpBackend callback table (pure .rodata, zero .data/.bss). */
extern const ZpBackend z8ui_zp_backend;

/* Mark LVGL dirty and schedule repaint on ZpNative (e.g. after native overwrite). */
void z8ui_backend_request_repaint(z8ui_backend_ctx_t *bctx, ZpNative *native);

#endif /* Z8_UI_DIRECT_PAINT */
#endif /* Z8UI_BACKEND_H */
