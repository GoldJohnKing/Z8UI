/**
 * @file z8ui_entry.h
 * Fixed-address read-only entry table and overlay host for Z8UI ROM bank integration.
 *
 * Placed in section ".z8ui.entry" at the start of the Z8UI ROM bank (currently
 * auto-placed feature_zone) so Stage 1 firmware code can
 * discover and validate Z8UI without circular linker dependencies.
 */
#ifndef Z8UI_ENTRY_H
#define Z8UI_ENTRY_H

#include <stddef.h>
#include <stdint.h>

#if defined(Z8_UI_DIRECT_PAINT) && Z8_UI_DIRECT_PAINT
#include "z8ui_backend.h"
#include "z8ui_font.h"
#include "z8ui_z8ext_bridge.h"
#include "z8ui_face_lvgl.h"

#define Z8UI_ENTRY_MAGIC   0x4955385Au /* "Z8UI" in little-endian */
#define Z8UI_ENTRY_VERSION 1u

/* Single-source-of-truth model provider implemented by host firmware.
 * Returns 0 on success, 1 if safe_bypass is active, or <0 on error. */
typedef struct {
    int (*build_model)(void *user_data, z8ui_page_model_t *out_model);
    void *user_data;
} z8ui_page_provider_t;

typedef struct {
    ZpNative               native;
    ZpSession              session;
    z8ui_backend_ctx_t     backend;
    z8ui_menu_controller_t controller;
    ZpView                 view;
    void                  *page;
    uint32_t               output_epoch;
    uint32_t               pending_focus;
    uint8_t                attached;
    uint8_t                ctrl_ready;
    uint8_t                has_pending_focus;
    uint8_t                has_fonts;
    uint8_t                has_provider;
    uint8_t                skip_model_rebuild;
    uint8_t                face_active;
    uint8_t                overlay_busy;
    uint8_t                defer_open;
    z8ui_page_provider_t   provider;
    z8ui_font_provider_t   font_provs[3];
    lv_font_t              fonts[3];
    int32_t                font_lh[3];
    int32_t                font_bl[3];
    z8ui_vg_ops_t          default_vg;
    z8ui_face_view_t       face_view;
    z8ui_face_model_t      face_model;
    _Alignas(16) uint8_t   lvgl_pool[LV_MEM_SIZE];
} z8ui_overlay_host_t;
_Static_assert(offsetof(z8ui_overlay_host_t, native) == 0u, "z8ui_overlay_host_t.native must be at offset 0");

/* Open or retarget a Z8UI overlay host on a native Nikon menu page.
 * Returns FX_OK on success, FX_EMPTY if safe_bypass or non-config view,
 * or an FxResult error code on failure. */
FxResult z8ui_host_open(z8ui_overlay_host_t *host,
                        void *page,
                        const ZpOutput *output,
                        uint32_t initial_view,
                        uint32_t lang,
                        void (*read_snapshot)(void *user_data, ExtSnapshot *out),
                        void *user_data);

/* Synchronize ExtSnapshot and present an updated LVGL frame.
 * Automatically detaches (returning FX_EMPTY) if safe_bypass activates
 * or if the active view transitions to a non-config UI. */
FxResult z8ui_host_sync(z8ui_overlay_host_t *host);

/* Update active view, language, and focused row from native Page 0x5D5 host,
 * sync ExtSnapshot, and present an updated LVGL frame. */
FxResult z8ui_host_sync_state(z8ui_overlay_host_t *host,
                              uint32_t view_id,
                              uint32_t lang,
                              uint32_t focus_row);

/* Route a ZpEvent through LVGL input handling and re-present if needed.
 * Returns FX_OK normally, FX_EMPTY if exited/bypassed/non-config, or error. */
FxResult z8ui_host_input(z8ui_overlay_host_t *host, ZpEvent ev);

/* Route a portable z8ui_page_input_t (including Z8UI_INPUT_HELP) directly. */
FxResult z8ui_host_input_page(z8ui_overlay_host_t *host, const z8ui_page_input_t *in);

/* Detach and release all LVGL / ZpNative resources.
 * Returns FX_BUSY if a paint callback is currently in flight; caller must
 * retain host storage and retry later. */
FxResult z8ui_host_close(z8ui_overlay_host_t *host);

/* Configure optional external font providers (title / body / small) on the host.
 * Preserved across z8ui_host_open(); safe to call before open or on language change. */
FxResult z8ui_host_set_fonts(z8ui_overlay_host_t *host,
                             const z8ui_font_provider_t *title_prov,
                             int32_t title_lh, int32_t title_bl,
                             const z8ui_font_provider_t *body_prov,
                             int32_t body_lh, int32_t body_bl,
                             const z8ui_font_provider_t *small_prov,
                             int32_t small_lh, int32_t small_bl);

/* Attach a host-owned single-source-of-truth page model provider (preserved across open).
 * Pass NULL to revert to built-in z8ui_menu_controller_t. */
FxResult z8ui_host_set_provider(z8ui_overlay_host_t *host,
                                const z8ui_page_provider_t *provider);

/* Query current LVGL focused row index (0-based). */
uint32_t z8ui_host_get_focus(const z8ui_overlay_host_t *host);

/* Return 1 if help or alert modal overlay is currently open on the host view. */
int z8ui_host_is_modal_open(const z8ui_overlay_host_t *host);

/* Display or clear a modal alert dialog on the active view and repaint immediately. */
FxResult z8ui_host_set_alert(z8ui_overlay_host_t *host,
                             const char *title_utf8,
                             const char *body_utf8);

/* Route UP/DOWN/DIAL/HELP/BACK/TAP directly to z8ui_page_view_handle_input() and repaint.
 * Returns FX_OK normally, or FX_EMPTY if BACK was triggered with no modal open. */
FxResult z8ui_host_view_input(z8ui_overlay_host_t *host,
                              const z8ui_page_input_t *in);

/* Return pointer to heap-backed face scene model inside host (0 GUI stack usage). */
z8ui_face_model_t *z8ui_host_face_model_buf(z8ui_overlay_host_t *host);

/* Render host->face_model directly onto active OpenVG target (reuses shared LVGL pool).
 * Returns FX_BUSY if Menu 0x5D5 owns the host or a reentrant paint is in flight. */
FxResult z8ui_host_paint_face_overlay(z8ui_overlay_host_t *host,
                                      const z8ui_vg_ops_t *vg,
                                      int32_t vp_x, int32_t vp_y,
                                      int32_t vp_w, int32_t vp_h,
                                      int32_t surf_h,
                                      uint8_t clear_transp);

/* Release all LVGL widgets and cached VGImage handles owned by face overlay mode. */
FxResult z8ui_host_release_face_overlay(z8ui_overlay_host_t *host,
                                        const z8ui_vg_ops_t *vg);

int z8ui_host_prepare_face_overlay(z8ui_overlay_host_t *host,
                                   uint32_t status, uint32_t vw, uint32_t vh,
                                   uint16_t rot_deg, uint8_t *out_clear_transp);

/* Pure read-only entry table placed at offset 0 of the Z8UI ROM bank. */
typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t struct_size;
    uint32_t host_bytes;
    uint32_t context_bytes;
    uint32_t backend_bytes;
    uint32_t controller_bytes;
    uint32_t zp_native_bytes;
    uint32_t zp_session_bytes;
    uint32_t reserved0;

    const ZpBackend *zp_backend;
    int (*view_is_config)(uint32_t view_id);

    FxResult (*host_open)(z8ui_overlay_host_t *host,
                          void *page,
                          const ZpOutput *output,
                          uint32_t initial_view,
                          uint32_t lang,
                          void (*read_snapshot)(void *user_data, ExtSnapshot *out),
                          void *user_data);
    FxResult (*host_sync)(z8ui_overlay_host_t *host);
    FxResult (*host_sync_state)(z8ui_overlay_host_t *host,
                                uint32_t view_id,
                                uint32_t lang,
                                uint32_t focus_row);
    FxResult (*host_input)(z8ui_overlay_host_t *host, ZpEvent ev);
    FxResult (*host_input_page)(z8ui_overlay_host_t *host, const z8ui_page_input_t *in);
    FxResult (*host_close)(z8ui_overlay_host_t *host);

    int (*ctrl_init)(z8ui_menu_controller_t *ctrl,
                     z8ui_context_t *ui,
                     uint32_t initial_page,
                     uint32_t lang,
                     void (*read_snapshot)(void *user_data, ExtSnapshot *out),
                     void *user_data);
    int (*ctrl_sync)(z8ui_menu_controller_t *ctrl);
    int (*ctrl_input)(z8ui_menu_controller_t *ctrl, const z8ui_page_input_t *in);
    void (*ctrl_deinit)(z8ui_menu_controller_t *ctrl);
    z8ui_page_input_t (*input_from_zp)(ZpEvent ev);
    void (*request_repaint)(z8ui_backend_ctx_t *bctx, ZpNative *native);

    int (*zp_open)(ZpSession *s, const ZpPlugin *plugin, const ZpView *view);
    void (*zp_close)(ZpSession *s);
    FxResult (*zp_native_retarget)(ZpNative *n, ZpSession *s,
                                   const ZpView *old, const ZpOutput *next);
    FxResult (*zp_native_set_backend)(ZpNative *n, const ZpBackend *b, void *ctx);
    FxResult (*zp_native_present)(ZpNative *n, void *page, ZpSession *s,
                                  const ZpView *view, uint32_t now_ms);
    FxResult (*zp_native_release)(ZpNative *n);
    void (*zp_native_request)(ZpNative *n);
    uint32_t (*zp_native_wait)(const ZpNative *n, uint32_t now, uint32_t stock);

    /* Appended after offset 208 (preserves all existing ABI offsets 0..208). */
    FxResult (*host_set_fonts)(z8ui_overlay_host_t *host,
                               const z8ui_font_provider_t *title_prov,
                               int32_t title_lh, int32_t title_bl,
                               const z8ui_font_provider_t *body_prov,
                               int32_t body_lh, int32_t body_bl,
                               const z8ui_font_provider_t *small_prov,
                               int32_t small_lh, int32_t small_bl);
    FxResult (*host_set_provider)(z8ui_overlay_host_t *host,
                                  const z8ui_page_provider_t *provider);
    uint32_t (*host_get_focus)(const z8ui_overlay_host_t *host);
    int      (*host_is_modal_open)(const z8ui_overlay_host_t *host);
    FxResult (*host_set_alert)(z8ui_overlay_host_t *host,
                               const char *title_utf8,
                               const char *body_utf8);
    FxResult (*host_view_input)(z8ui_overlay_host_t *host,
                                const z8ui_page_input_t *in);
    size_t   (*utf16_to_utf8)(char *dst, size_t dst_cap, const uint16_t *src);
    z8ui_face_model_t *(*host_face_model_buf)(z8ui_overlay_host_t *host);
    FxResult (*host_paint_face_overlay)(z8ui_overlay_host_t *host,
                                        const z8ui_vg_ops_t *vg,
                                        int32_t vp_x, int32_t vp_y,
                                        int32_t vp_w, int32_t vp_h,
                                        int32_t surf_h,
                                        uint8_t clear_transp);
    FxResult (*host_release_face_overlay)(z8ui_overlay_host_t *host,
                                          const z8ui_vg_ops_t *vg);
    int (*host_prepare_face_overlay)(z8ui_overlay_host_t *host,
                                     uint32_t status, uint32_t vw, uint32_t vh,
                                     uint16_t rot_deg, uint8_t *out_clear_transp);
    void (*host_set_defer_open)(z8ui_overlay_host_t *host, uint8_t defer, uint32_t initial_focus);
    int  (*host_is_defer_pending)(const z8ui_overlay_host_t *host);
} z8ui_entry_table_t;

extern const z8ui_entry_table_t z8ui_entry_table;

#endif /* Z8_UI_DIRECT_PAINT */
#endif /* Z8UI_ENTRY_H */
