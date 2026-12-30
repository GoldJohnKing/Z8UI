/**
 * @file z8ui_page_lvgl.h
 * Portable LVGL 9 configuration page renderer and input controller (zero .data/.bss).
 */
#ifndef Z8UI_PAGE_LVGL_H
#define Z8UI_PAGE_LVGL_H

#include <stdint.h>
#include "lvgl/lvgl.h"
#include "z8ui_port.h"

#define Z8UI_PAGE_MAX_ROWS    32u
#define Z8UI_PAGE_LABEL_MAX   96u
#define Z8UI_PAGE_VALUE_MAX   96u
#define Z8UI_PAGE_HELP_MAX    256u

typedef enum {
    Z8UI_ROW_BACK = 0,
    Z8UI_ROW_LINK,
    Z8UI_ROW_INFO,
    Z8UI_ROW_ACTION,
    Z8UI_ROW_TOGGLE,
    Z8UI_ROW_CHOICE,
    Z8UI_ROW_NUMBER,
    Z8UI_ROW_PICK
} z8ui_row_kind_t;

typedef enum {
    Z8UI_ROW_SHOW = 0,
    Z8UI_ROW_GREY = 1
} z8ui_row_state_t;

typedef struct {
    uint16_t id;
    uint8_t kind;     /* z8ui_row_kind_t */
    uint8_t state;    /* z8ui_row_state_t */
    uint8_t checked;  /* 0 or 1 (TOGGLE / PICK) */
    char label[Z8UI_PAGE_LABEL_MAX];
    char value[Z8UI_PAGE_VALUE_MAX];
    char help[Z8UI_PAGE_HELP_MAX];
} z8ui_page_row_t;

typedef struct {
    uint16_t page_id;
    uint8_t count;
    char title[Z8UI_PAGE_LABEL_MAX];
    char footer_hint[Z8UI_PAGE_LABEL_MAX];
    char footer_status[Z8UI_PAGE_VALUE_MAX];
    char help_close_hint[32];
    z8ui_page_row_t rows[Z8UI_PAGE_MAX_ROWS];
} z8ui_page_model_t;

typedef enum {
    Z8UI_INPUT_NONE = 0,
    Z8UI_INPUT_UP,
    Z8UI_INPUT_DOWN,
    Z8UI_INPUT_LEFT,
    Z8UI_INPUT_RIGHT,
    Z8UI_INPUT_OK,
    Z8UI_INPUT_BACK,
    Z8UI_INPUT_HELP,
    Z8UI_INPUT_REAR_DIAL,
    Z8UI_INPUT_FRONT_DIAL,
    Z8UI_INPUT_TOUCH_TAP
} z8ui_input_kind_t;

typedef struct {
    z8ui_input_kind_t kind;
    int16_t x;
    int16_t y;
    int16_t steps;
} z8ui_page_input_t;

typedef enum {
    Z8UI_ACTION_NONE = 0,
    Z8UI_ACTION_ACTIVATE,
    Z8UI_ACTION_BACK
} z8ui_action_kind_t;

typedef struct {
    z8ui_action_kind_t kind;
    uint8_t row_index;
    uint16_t row_id;
} z8ui_page_action_t;

typedef struct {
    lv_obj_t *row_obj;
    lv_obj_t *label_obj;
    lv_obj_t *right_group; /* optional right flex group for TOGGLE / LINK */
    lv_obj_t *right_obj;   /* value label or ON/OFF label */
    lv_obj_t *chevron_obj; /* '>' indicator for LINK rows */
    lv_obj_t *switch_obj;  /* lv_switch for TOGGLE rows or radio dot for PICK rows */
    uint8_t kind;
    uint8_t state;
    uint8_t checked;
    uint16_t id;
    char cached_label[Z8UI_PAGE_LABEL_MAX];
    char cached_value[Z8UI_PAGE_VALUE_MAX];
} z8ui_row_slot_t;

typedef struct {
    z8ui_context_t *ui;
    const lv_font_t *font_title;
    const lv_font_t *font_body;
    const lv_font_t *font_small;

    lv_obj_t *root;
    lv_obj_t *header;
    lv_obj_t *title_lbl;
    lv_obj_t *counter_lbl;
    lv_obj_t *help_pill;
    lv_obj_t *help_pill_lbl;
    lv_obj_t *back_btn;
    lv_obj_t *back_btn_lbl;
    lv_obj_t *body;
    lv_obj_t *list;
    lv_obj_t *scrollbar;
    lv_obj_t *scroll_thumb;
    lv_obj_t *footer;
    lv_obj_t *footer_hint_lbl;
    lv_obj_t *footer_status_lbl;
    lv_obj_t *help_scrim;
    lv_obj_t *help_panel;
    lv_obj_t *help_title_lbl;
    lv_obj_t *help_close_lbl;
    lv_obj_t *help_lbl;

    z8ui_row_slot_t slots[Z8UI_PAGE_MAX_ROWS];
    char cached_title[Z8UI_PAGE_LABEL_MAX];
    char cached_footer_hint[Z8UI_PAGE_LABEL_MAX];
    char cached_footer_status[Z8UI_PAGE_VALUE_MAX];
    char cached_help_close[32];
    char cached_help[Z8UI_PAGE_MAX_ROWS][Z8UI_PAGE_HELP_MAX];
    uint16_t page_id;
    uint8_t row_count;
    uint8_t focus_idx;
    uint8_t scroll_top;
    uint8_t help_visible;
    uint8_t alert_visible;
    uint8_t created;
    char alert_title[Z8UI_PAGE_LABEL_MAX];
    char alert_body[Z8UI_PAGE_HELP_MAX];
    uint32_t widget_creates;
    uint32_t text_updates;
} z8ui_page_view_t;

int z8ui_page_view_init(z8ui_page_view_t *view, z8ui_context_t *ui);
void z8ui_page_view_deinit(z8ui_page_view_t *view);

/* Attach optional caller-owned LVGL fonts (title / body / small). Any NULL
 * argument falls back to LV_FONT_DEFAULT. Safe to call before or after sync. */
void z8ui_page_view_set_fonts(z8ui_page_view_t *view,
                              const lv_font_t *font_title,
                              const lv_font_t *font_body,
                              const lv_font_t *font_small);

/* Incrementally sync LVGL widgets to match the latest model. */
void z8ui_page_view_sync(z8ui_page_view_t *view, const z8ui_page_model_t *model);

/* Set focused row index (clamped to valid range). */
void z8ui_page_view_set_focus(z8ui_page_view_t *view, uint8_t idx);

/* Process key, dial, help, or touch input and return resulting semantic action. */
z8ui_page_action_t z8ui_page_view_handle_input(z8ui_page_view_t *view,
                                               const z8ui_page_input_t *in);

/* Show or dismiss a modal alert dialog (pass NULL or empty body to dismiss). */
void z8ui_page_view_set_alert(z8ui_page_view_t *view,
                              const char *title,
                              const char *body);

/* Return 1 if either the help or alert modal overlay is currently visible. */
int z8ui_page_view_is_modal_open(const z8ui_page_view_t *view);

#endif /* Z8UI_PAGE_LVGL_H */
