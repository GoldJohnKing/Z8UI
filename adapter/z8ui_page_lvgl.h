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
    uint8_t tile;     /* 1..5 draws the coloured section letter a..e; 0 draws none */
    char code[4];     /* setting number in front of the label, e.g. "a1" */
    char label[Z8UI_PAGE_LABEL_MAX];
    char value[Z8UI_PAGE_VALUE_MAX];
    char help[Z8UI_PAGE_HELP_MAX];
} z8ui_page_row_t;

typedef enum {
    Z8UI_PAGE_LIST = 0,
    Z8UI_PAGE_NUMBER = 1  /* the rows are the values, lowest first; UP raises the value */
} z8ui_page_mode_t;

typedef struct {
    uint16_t page_id;
    uint8_t count;
    uint8_t mode;        /* z8ui_page_mode_t */
    uint8_t has_back;    /* draw the back arrow */
    uint8_t title_tile;  /* section letter next to the title, like z8ui_page_row_t.tile */
    char hint[Z8UI_PAGE_HELP_MAX]; /* fixed text for the help strip; empty follows the focused row */
    char title[Z8UI_PAGE_LABEL_MAX];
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
    lv_obj_t *tile_obj;    /* section letter */
    lv_obj_t *code_obj;    /* setting number */
    lv_obj_t *label_obj;
    lv_obj_t *right_obj;   /* value */
    lv_obj_t *chevron_obj; /* arrow of rows that open something */
    lv_obj_t *switch_obj;  /* lv_switch of a TOGGLE row, tick of a PICK row */
    uint8_t kind;
    uint8_t state;
    uint8_t checked;
    uint8_t tile;
    uint16_t id;
    char cached_code[4];
    char cached_label[Z8UI_PAGE_LABEL_MAX];
    char cached_value[Z8UI_PAGE_VALUE_MAX];
} z8ui_row_slot_t;

#define Z8UI_PAGE_MAX_SEGMENTS 12u

typedef struct {
    z8ui_context_t *ui;
    const lv_font_t *font_title;
    const lv_font_t *font_body;
    const lv_font_t *font_small;
    const lv_font_t *font_big;   /* digits of the number screen; NULL uses font_title */

    lv_obj_t *root;
    lv_obj_t *header;
    lv_obj_t *title_tile;
    lv_obj_t *title_lbl;
    lv_obj_t *help_pill;
    lv_obj_t *help_pill_lbl;
    lv_obj_t *back_btn;
    lv_obj_t *body;
    lv_obj_t *list;
    lv_obj_t *scrollbar;
    lv_obj_t *scroll_thumb;
    lv_obj_t *number;
    lv_obj_t *number_lbl;
    lv_obj_t *number_lo;
    lv_obj_t *number_hi;
    lv_obj_t *segments[Z8UI_PAGE_MAX_SEGMENTS];
    lv_obj_t *strip;
    lv_obj_t *strip_lbl;
    lv_obj_t *help_scrim;
    lv_obj_t *help_panel;
    lv_obj_t *help_title_lbl;
    lv_obj_t *help_close_lbl;
    lv_obj_t *help_lbl;

    z8ui_row_slot_t slots[Z8UI_PAGE_MAX_ROWS];
    char cached_title[Z8UI_PAGE_LABEL_MAX];
    char cached_hint[Z8UI_PAGE_HELP_MAX];
    char strip_text[Z8UI_PAGE_HELP_MAX];
    char help_text[Z8UI_PAGE_HELP_MAX];
    char cached_help_close[32];
    char cached_help[Z8UI_PAGE_MAX_ROWS][Z8UI_PAGE_HELP_MAX];
    uint16_t page_id;
    uint8_t row_count;
    uint8_t focus_idx;
    uint8_t scroll_top;
    uint8_t mode;
    uint8_t has_back;
    uint8_t title_tile_idx;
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

/* Attach the optional font of the number screen. */
void z8ui_page_view_set_big_font(z8ui_page_view_t *view, const lv_font_t *font_big);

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
