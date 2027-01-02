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
#include "z8ui_entry_abi.h"
#include "z8ui_backend.h"
#include "z8ui_font.h"
#include "z8ui_z8ext_bridge.h"
#include "z8ui_face_lvgl.h"

#define Z8UI_ENTRY_MAGIC   Z8UI_ENTRY_ABI_MAGIC
#define Z8UI_ENTRY_VERSION Z8UI_ENTRY_ABI_VERSION

enum {
    Z8UI_OWNER_IDLE      = 0u,
    Z8UI_OWNER_MENU_BUSY = 1u,
    Z8UI_OWNER_MENU      = 2u,
    Z8UI_OWNER_FACE_BUSY = 3u
};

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
    /* Tail fields preserved across z8ui_host_open() reset (never zeroed mid-transition). */
    z8ui_vg_detached_handles_t detached_vg;
    uint8_t                owner_state;
    uint8_t                has_menu_fonts;
    z8ui_font_provider_t   menu_provs[3];  /* number screen, rows and titles, help */
    lv_font_t              menu_fonts[3];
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

/* Fonts of the menu pages alone: number screen, rows and titles, help. Without them the
 * pages use the three fonts of z8ui_host_set_fonts(), which face overlays always use.
 * NULL clears them. */
FxResult z8ui_host_set_menu_fonts(z8ui_overlay_host_t *host,
                                  const z8ui_font_provider_t *provs,
                                  const int32_t *line_heights,
                                  const int32_t *base_lines);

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

/* Pure read-only entry table placed in .z8ui.entry (auto-placed in feature_zone).
 * Instantiated from the shared Z8UI_ENTRY_TABLE_FIELDS macro in core/ui/z8ui_entry_abi.h. */
typedef struct {
    Z8UI_ENTRY_TABLE_FIELDS(
        FxResult, z8ui_overlay_host_t, ZpOutput, ZpBackend, ZpNative, ZpSession,
        ZpPlugin, ZpView, ExtSnapshot, z8ui_menu_controller_t, z8ui_context_t,
        z8ui_backend_ctx_t, z8ui_font_provider_t, z8ui_page_provider_t,
        z8ui_page_input_t, z8ui_face_model_t, z8ui_vg_ops_t,
        FxResult (*host_input)(z8ui_overlay_host_t *host, ZpEvent ev),
        z8ui_page_input_t (*input_from_zp)(ZpEvent ev));
} z8ui_entry_table_t;

_Static_assert(sizeof(z8ui_entry_table_t) == sizeof(Z8UiEntryTableAbi), "Z8UI entry table ABI size mismatch");
_Static_assert(offsetof(z8ui_entry_table_t, host_open) == offsetof(Z8UiEntryTableAbi, host_open), "host_open ABI");
_Static_assert(offsetof(z8ui_entry_table_t, host_close) == offsetof(Z8UiEntryTableAbi, host_close), "host_close ABI");
_Static_assert(offsetof(z8ui_entry_table_t, zp_native_wait) == offsetof(Z8UiEntryTableAbi, zp_native_wait), "zp_native_wait ABI");
_Static_assert(offsetof(z8ui_entry_table_t, host_set_fonts) == offsetof(Z8UiEntryTableAbi, host_set_fonts), "host_set_fonts ABI");
_Static_assert(offsetof(z8ui_entry_table_t, host_paint_face_overlay) == offsetof(Z8UiEntryTableAbi, host_paint_face_overlay), "paint_face ABI");
_Static_assert(offsetof(z8ui_entry_table_t, host_is_defer_pending) == offsetof(Z8UiEntryTableAbi, host_is_defer_pending), "defer_pending ABI");
_Static_assert(offsetof(z8ui_entry_table_t, host_set_menu_fonts) == offsetof(Z8UiEntryTableAbi, host_set_menu_fonts), "menu_fonts ABI");
_Static_assert(sizeof(ZpOutput) == sizeof(Z8UiAbiOutput), "ZpOutput ABI size");
_Static_assert(sizeof(z8ui_font_provider_t) == sizeof(Z8UiAbiFontProvider), "font_provider ABI size");
_Static_assert(offsetof(z8ui_page_row_t, label) == offsetof(Z8UiAbiPageRow, label), "page_row ABI label");
_Static_assert(offsetof(z8ui_page_model_t, rows) == offsetof(Z8UiAbiPageModel, rows), "page_model ABI rows");
_Static_assert(sizeof(z8ui_page_row_t) == sizeof(Z8UiAbiPageRow), "page_row ABI size");
_Static_assert(sizeof(z8ui_page_model_t) == sizeof(Z8UiAbiPageModel), "page_model ABI size");
_Static_assert(sizeof(z8ui_page_input_t) == sizeof(Z8UiAbiPageInput), "page_input ABI size");
_Static_assert(sizeof(z8ui_page_provider_t) == sizeof(Z8UiAbiPageProvider), "page_provider ABI size");

extern const z8ui_entry_table_t z8ui_entry_table;

#endif /* Z8_UI_DIRECT_PAINT */
#endif /* Z8UI_ENTRY_H */
