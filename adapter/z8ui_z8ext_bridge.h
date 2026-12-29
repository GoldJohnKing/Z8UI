/**
 * @file z8ui_z8ext_bridge.h
 * Bridge connecting z8-extended Z8UiPage / ExtSnapshot to z8ui_page_lvgl.
 */
#ifndef Z8UI_Z8EXT_BRIDGE_H
#define Z8UI_Z8EXT_BRIDGE_H

#include <stdint.h>
#include "z8_ui.h"
#include "z8ui_page_lvgl.h"

#if defined(Z8_UI_DIRECT_PAINT) && Z8_UI_DIRECT_PAINT
#include "z8ui_backend.h"
#endif

/* Pure-integer UTF-16LE (BMP) to UTF-8 encoder. Always NUL-terminates dst. */
size_t z8ui_utf16_to_utf8(char *dst, size_t dst_cap, const uint16_t *src);

/* Build a portable z8ui_page_model_t from any Z8UiPage + ExtSnapshot. */
int z8ui_build_page_model(z8ui_page_model_t *out,
                          uint16_t page_id,
                          const char *title_utf8,
                          const Z8UiPage *page,
                          const ExtSnapshot *snap,
                          uint32_t lang,
                          uint8_t shown_out[EXT_CHILD_ROWS]);

/* Stateful LVGL menu controller driving any table-described Z8UiPage. */
typedef struct {
    z8ui_page_view_t view;
    void (*read_snapshot)(void *user_data, ExtSnapshot *out);
    void *user_data;
    uint32_t current_page;
    uint32_t lang;
    uint8_t shown[EXT_CHILD_ROWS];
    uint8_t focus_memory[Z8UI_VIEW_COUNT];
    uint8_t exited;
    uint8_t bypass_active;
} z8ui_menu_controller_t;

int z8ui_menu_controller_init(z8ui_menu_controller_t *ctrl,
                              z8ui_context_t *ui,
                              uint32_t initial_page,
                              uint32_t lang,
                              void (*read_snapshot)(void *user_data, ExtSnapshot *out),
                              void *user_data);

void z8ui_menu_controller_deinit(z8ui_menu_controller_t *ctrl);

/* Pull latest ExtSnapshot and incrementally update LVGL widgets.
 * Returns 0 on success, 1 if safe_bypass is active (caller should fall back). */
int z8ui_menu_controller_sync(z8ui_menu_controller_t *ctrl);

/* Handle user input, execute z8ui_press() when activated, re-read snapshot,
 * navigate subpages or parent pages, and sync LVGL widgets.
 * Returns 0 normally, 1 if menu exited or safe_bypass active. */
int z8ui_menu_controller_input(z8ui_menu_controller_t *ctrl,
                               const z8ui_page_input_t *in);

#if defined(Z8_UI_DIRECT_PAINT) && Z8_UI_DIRECT_PAINT
/* Translate a z8-ui ZpEvent into a z8ui_page_input_t. */
z8ui_page_input_t z8ui_input_from_zp_event(ZpEvent ev);
#endif

#endif /* Z8UI_Z8EXT_BRIDGE_H */
