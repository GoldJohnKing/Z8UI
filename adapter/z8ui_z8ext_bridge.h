/**
 * @file z8ui_z8ext_bridge.h
 * Full configuration-UI bridge connecting z8-extended pages & ExtSnapshot to LVGL.
 *
 * Covers all table-driven Z8UI_PAGE views (ROOT, LIVE, LIVE_FORMAT, FILMSIM,
 * LUT, and optional PLUGINS..PICK_EVF) plus all configuration-class legacy
 * views (C64, C64_DEL, DIAG, SQ, AF_OPT, AF_MORE, and FACEPRIO config items).
 * Explicitly excludes non-config face enrollment views (FACE_LIST, FACE_DETAIL,
 * PHOTO_SOURCE) via z8ui_view_is_config().
 */
#ifndef Z8UI_Z8EXT_BRIDGE_H
#define Z8UI_Z8EXT_BRIDGE_H

#include <stdint.h>
#include "z8_ui.h"
#include "z8ui_page_lvgl.h"

#if defined(Z8_UI_DIRECT_PAINT) && Z8_UI_DIRECT_PAINT
#include "z8ui_backend.h"
#endif

/* Return 1 if view_id is a configuration page handled by Z8UI, 0 for special
 * non-config UIs (face enrollment list/detail/photo source). */
int z8ui_view_is_config(uint32_t view_id);

/* Pure-integer UTF-16LE (BMP) to UTF-8 encoder. Always NUL-terminates dst. */
size_t z8ui_utf16_to_utf8(char *dst, size_t dst_cap, const uint16_t *src);

/* Populate missing title, footer_hint, and help_close_hint strings on a model. */
void z8ui_fill_page_chrome(z8ui_page_model_t *m, uint32_t page_id, uint32_t lang);

/* Build a portable z8ui_page_model_t from any table-driven Z8UiPage + ExtSnapshot. */
int z8ui_build_page_model(z8ui_page_model_t *out,
                          uint16_t page_id,
                          const char *title_utf8,
                          const Z8UiPage *page,
                          const ExtSnapshot *snap,
                          uint32_t lang,
                          uint8_t shown_out[EXT_CHILD_ROWS]);

/* Stateful LVGL menu controller driving all z8-extended configuration pages. */
typedef struct {
    z8ui_page_view_t view;
    void (*read_snapshot)(void *user_data, ExtSnapshot *out);
    void *user_data;
    uint32_t current_page;
    uint32_t lang;
    uint8_t shown[EXT_CHILD_ROWS];
    uint8_t focus_memory[Z8UI_VIEW_COUNT];
    /* Per-session interactive state for legacy config pages. */
    uint8_t diag_reset_armed;
    uint8_t diag_reset_done;
    uint32_t c64_del_page;
    uint32_t c64_del_armed_idx; /* 1-based slot idx, 0 = unarmed */
    ExtC64SlotSummary c64_del_items[64];
    uint32_t c64_del_count;
    uint8_t exited;
    uint8_t bypass_active;
    uint8_t non_config_requested;
    /* Heap-backed scratch buffers so EL1 GUI tasks (8-16 KiB stack) never
     * allocate z8ui_page_model_t (~15 KiB) or ExtSnapshot (~864 B) on stack. */
    ExtSnapshot scratch_snap;
    z8ui_page_model_t scratch_model;
} z8ui_menu_controller_t;

int z8ui_menu_controller_init(z8ui_menu_controller_t *ctrl,
                              z8ui_context_t *ui,
                              uint32_t initial_page,
                              uint32_t lang,
                              void (*read_snapshot)(void *user_data, ExtSnapshot *out),
                              void *user_data);

void z8ui_menu_controller_deinit(z8ui_menu_controller_t *ctrl);

/* Pull latest ExtSnapshot and incrementally update LVGL widgets.
 * Returns 0 on success, 1 if safe_bypass active, -2 if view is non-config. */
int z8ui_menu_controller_sync(z8ui_menu_controller_t *ctrl);

/* Handle user input, execute settings apply / navigation, re-read snapshot,
 * and sync LVGL widgets. Returns 0 normally, 1 if menu exited/bypassed. */
int z8ui_menu_controller_input(z8ui_menu_controller_t *ctrl,
                               const z8ui_page_input_t *in);

#if defined(Z8_UI_DIRECT_PAINT) && Z8_UI_DIRECT_PAINT
/* Translate a z8-ui ZpEvent into a z8ui_page_input_t. */
z8ui_page_input_t z8ui_input_from_zp_event(ZpEvent ev);
#endif

#endif /* Z8UI_Z8EXT_BRIDGE_H */
