/**
 * @file z8ui_page_lvgl.c
 * Portable LVGL 9 configuration page renderer & input controller (zero .data/.bss).
 *
 * Styled to match Nikon Z8 C3.11 stock Setup Menu proportions and palette:
 *   Header 54px (#2B2B2B + #AF4A04 Setup accent bar + '?' pill)
 *   List   392px (#222222 rows, 49px pitch with 2px #000000 grooves, 8 visible rows,
 *                 #FBD624 solid Nikon yellow focus bar with #111111 ink, #CCCCCC scrollbar)
 *   Footer 34px (#181818 key-hint bar + runtime status badge)
 */
#include "z8ui_page_lvgl.h"

/* Nikon Z8 C3.11 stock Setup Menu palette. */
#define NK_HEADER_BG     0x2B2B2Bu
#define NK_SETUP_ORANGE  0xAF4A04u
#define NK_ROW_BG        0x222222u
#define NK_GROOVE        0x000000u
#define NK_YELLOW        0xFBD624u
#define NK_TEXT_WHITE    0xFFFFFFu
#define NK_TEXT_BLACK    0x111111u
#define NK_TEXT_VAL      0xD4D4D4u
#define NK_TEXT_GREY     0x787878u
#define NK_TEXT_GREY_FOC 0x554800u
#define NK_CHEVRON_DIM   0x8E8E8Eu
#define NK_PILL_BG       0x525252u
#define NK_PILL_BORDER   0x525252u
#define NK_HELP_CIRCLE   0x6E6E6Eu
#define NK_FOOTER_BG     0x181818u
#define NK_FOOTER_TEXT   0xB8B8B8u
#define NK_FOOTER_STATUS 0x888888u
#define NK_SCROLL_THUMB  0xCCCCCCu
#define NK_HELP_BG       0x1E1E1Eu
#define NK_SW_OFF_DARK   0x454545u
#define NK_SW_OFF_YELLOW 0x665600u
#define NK_SW_DARK_INK   0x1A1A1Au

#define NK_HEADER_H      56
#define NK_FOOTER_H      39
#define NK_ROW_H         55
#define NK_VISIBLE_ROWS  7u

static inline const lv_font_t *pick_font(const lv_font_t *f)
{
    return f ? f : LV_FONT_DEFAULT;
}

static int str_eq(const char *a, const char *b)
{
    while (*a && *b && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

static void str_copy(char *dst, size_t cap, const char *src)
{
    if (!dst || cap == 0u) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t i = 0u;
    while (i + 1u < cap && src[i]) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}

static void fmt_counter(char *dst, uint8_t focus, uint8_t count)
{
    uint32_t f = (count > 0u) ? (uint32_t)(focus + 1u) : 0u;
    uint32_t c = (uint32_t)count;
    char *p = dst;
    if (f >= 10u) *p++ = (char)('0' + (f / 10u));
    *p++ = (char)('0' + (f % 10u));
    *p++ = '/';
    if (c >= 10u) *p++ = (char)('0' + (c / 10u));
    *p++ = (char)('0' + (c % 10u));
    *p = '\0';
}

static void format_link_value(char *dst, size_t cap, const char *v)
{
    str_copy(dst, cap, v);
    size_t n = 0u;
    while (dst[n]) ++n;
    while (n > 0u && dst[n - 1u] == ' ') dst[--n] = '\0';
    if (n > 0u && dst[n - 1u] == '>') {
        dst[--n] = '\0';
        while (n > 0u && dst[n - 1u] == ' ') dst[--n] = '\0';
    }
}

static uint8_t count_visible_rows(const z8ui_page_view_t *view, uint8_t *out_focus_vis)
{
    uint8_t vis = 0u;
    uint8_t foc = 0u;
    for (uint8_t i = 0u; i < view->row_count; ++i) {
        if (view->slots[i].kind == Z8UI_ROW_BACK) continue;
        if (i == view->focus_idx) foc = (uint8_t)(vis + 1u);
        ++vis;
    }
    if (out_focus_vis) *out_focus_vis = foc;
    return vis;
}

static void refresh_back_btn(z8ui_page_view_t *view)
{
    if (!view->back_btn || !view->back_btn_lbl) return;
    /* Top-right Return button is static Nikon chrome (UP/DOWN never navigate to it). */
    lv_obj_set_style_bg_color(view->back_btn, lv_color_hex(NK_PILL_BG), 0);
    lv_obj_set_style_text_color(view->back_btn_lbl, lv_color_hex(NK_TEXT_WHITE), 0);
}

static void sync_scroll_window(z8ui_page_view_t *view)
{
    if (!view || !view->list) return;
    uint8_t foc_1 = 0u;
    uint8_t vis_cnt = count_visible_rows(view, &foc_1);
    if (vis_cnt <= NK_VISIBLE_ROWS || foc_1 == 0u) {
        view->scroll_top = 0u;
        lv_obj_scroll_to_y(view->list, 0, LV_ANIM_OFF);
        return;
    }
    uint8_t foc_0 = (uint8_t)(foc_1 - 1u);
    uint8_t max_top = (uint8_t)(vis_cnt - NK_VISIBLE_ROWS);
    if (view->scroll_top > max_top) {
        view->scroll_top = max_top;
    }
    /* 1-row lookahead Nikon window scroll: when selecting the first or last
     * visible row on screen, immediately scroll by 1 row to reveal the next
     * complete item above or below (clamped to [0, max_top]). */
    if (foc_0 <= view->scroll_top) {
        view->scroll_top = (foc_0 > 0u) ? (uint8_t)(foc_0 - 1u) : 0u;
    } else if (foc_0 >= (uint8_t)(view->scroll_top + NK_VISIBLE_ROWS - 1u)) {
        uint8_t want = (uint8_t)(foc_0 + 2u - NK_VISIBLE_ROWS);
        view->scroll_top = (want > max_top) ? max_top : want;
    }
    lv_obj_update_layout(view->list);
    lv_obj_scroll_to_y(view->list, (int32_t)view->scroll_top * NK_ROW_H, LV_ANIM_OFF);
}

static void refresh_scrollbar(z8ui_page_view_t *view)
{
    if (!view->scrollbar || !view->scroll_thumb) return;
    int32_t track_h = (int32_t)(view->ui ? view->ui->height : 480u) - NK_HEADER_H - NK_FOOTER_H - 12;
    if (track_h < 40) track_h = 40;

    uint8_t vis_cnt = count_visible_rows(view, NULL);
    if (vis_cnt <= NK_VISIBLE_ROWS) {
        lv_obj_set_size(view->scroll_thumb, 6, track_h);
        lv_obj_set_pos(view->scroll_thumb, 3, 6);
        return;
    }

    int32_t thumb_h = (track_h * (int32_t)NK_VISIBLE_ROWS) / (int32_t)vis_cnt;
    if (thumb_h < 28) thumb_h = 28;
    if (thumb_h > track_h) thumb_h = track_h;

    int32_t travel = track_h - thumb_h;
    int32_t max_top = (int32_t)(vis_cnt - NK_VISIBLE_ROWS);
    int32_t top = (int32_t)view->scroll_top;
    if (top > max_top) top = max_top;
    int32_t y_ofs = (max_top > 0) ? ((travel * top) / max_top) : 0;
    lv_obj_set_size(view->scroll_thumb, 6, thumb_h);
    lv_obj_set_pos(view->scroll_thumb, 3, 6 + y_ofs);
}

static void apply_row_visual_state(z8ui_page_view_t *view, uint8_t idx)
{
    z8ui_row_slot_t *s = &view->slots[idx];
    if (!s->row_obj) return;

    int focused = (idx == view->focus_idx);
    int grey = (s->state == Z8UI_ROW_GREY) || (s->kind == Z8UI_ROW_INFO);

    lv_obj_set_style_bg_color(s->row_obj,
        lv_color_hex(focused ? NK_YELLOW : NK_ROW_BG), 0);

    uint32_t fg_main = focused ? (grey ? NK_TEXT_GREY_FOC : NK_TEXT_BLACK)
                               : (grey ? NK_TEXT_GREY : NK_TEXT_WHITE);
    uint32_t fg_val  = focused ? (grey ? NK_TEXT_GREY_FOC : NK_TEXT_BLACK)
                               : (grey ? NK_TEXT_GREY : NK_TEXT_VAL);

    if (s->label_obj) {
        lv_obj_set_style_text_font(s->label_obj, pick_font(view->font_body), 0);
        lv_obj_set_style_text_color(s->label_obj, lv_color_hex(fg_main), 0);
    }

    if (s->kind == Z8UI_ROW_TOGGLE) {
        if (s->right_obj) {
            lv_label_set_text(s->right_obj, s->checked ? "ON" : "OFF");
            lv_obj_set_style_text_font(s->right_obj, pick_font(view->font_small), 0);
            uint32_t st_col = focused
                ? (grey ? NK_TEXT_GREY_FOC : NK_TEXT_BLACK)
                : (grey ? NK_TEXT_GREY : (s->checked ? NK_YELLOW : NK_TEXT_GREY));
            lv_obj_set_style_text_color(s->right_obj, lv_color_hex(st_col), 0);
        }
        if (s->switch_obj) {
            if (s->checked) {
                lv_obj_add_state(s->switch_obj, LV_STATE_CHECKED);
            } else {
                lv_obj_remove_state(s->switch_obj, LV_STATE_CHECKED);
            }
            if (s->state == Z8UI_ROW_GREY) {
                lv_obj_add_state(s->switch_obj, LV_STATE_DISABLED);
            } else {
                lv_obj_remove_state(s->switch_obj, LV_STATE_DISABLED);
            }
            /* Adapt switch contrast on solid Nikon yellow highlight bar. */
            lv_obj_set_style_bg_color(s->switch_obj,
                lv_color_hex(focused ? NK_SW_OFF_YELLOW : NK_SW_OFF_DARK), LV_PART_MAIN);
            lv_obj_set_style_bg_color(s->switch_obj,
                lv_color_hex(focused ? NK_SW_DARK_INK : NK_YELLOW),
                LV_PART_INDICATOR | LV_STATE_CHECKED);
            lv_obj_set_style_bg_color(s->switch_obj,
                lv_color_hex(focused ? NK_YELLOW : NK_SW_DARK_INK),
                LV_PART_KNOB | LV_STATE_CHECKED);
            lv_obj_set_style_bg_color(s->switch_obj,
                lv_color_hex(focused ? 0xF0F0F0u : 0xCCCCCCu), LV_PART_KNOB);
        }
    } else if (s->kind == Z8UI_ROW_PICK) {
        if (s->switch_obj) {
            uint32_t dot_bg = s->checked
                ? (focused ? NK_TEXT_BLACK : NK_YELLOW)
                : (focused ? NK_YELLOW : NK_ROW_BG);
            uint32_t dot_bd = s->checked
                ? (focused ? NK_TEXT_BLACK : NK_YELLOW)
                : (focused ? NK_TEXT_BLACK : NK_CHEVRON_DIM);
            lv_obj_set_style_bg_color(s->switch_obj, lv_color_hex(dot_bg), 0);
            lv_obj_set_style_border_color(s->switch_obj, lv_color_hex(dot_bd), 0);
        }
    } else {
        if (s->right_obj) {
            lv_obj_set_style_text_font(s->right_obj, pick_font(view->font_body), 0);
            lv_obj_set_style_text_color(s->right_obj, lv_color_hex(fg_val), 0);
        }
        if (s->chevron_obj) {
            lv_obj_set_style_text_font(s->chevron_obj, pick_font(view->font_body), 0);
            lv_obj_set_style_text_color(s->chevron_obj,
                lv_color_hex(focused ? (grey ? NK_TEXT_GREY_FOC : NK_TEXT_BLACK)
                                     : (grey ? NK_TEXT_GREY : NK_CHEVRON_DIM)), 0);
        }
    }
}

static void refresh_help_panel(z8ui_page_view_t *view)
{
    if (!view->help_panel || !view->help_lbl) return;
    if (view->alert_visible && view->alert_body[0] != '\0') {
        if (view->help_title_lbl) {
            lv_label_set_text(view->help_title_lbl,
                              view->alert_title[0] ? view->alert_title : view->cached_title);
        }
        if (view->help_close_lbl) {
            lv_label_set_text(view->help_close_lbl, "[OK]");
        }
        lv_label_set_text(view->help_lbl, view->alert_body);
        if (view->help_scrim) {
            lv_obj_set_hidden(view->help_scrim, false);
            lv_obj_move_foreground(view->help_scrim);
        }
        lv_obj_set_hidden(view->help_panel, false);
        lv_obj_move_foreground(view->help_panel);
        return;
    }
    if (!view->help_visible || view->focus_idx >= view->row_count ||
        view->cached_help[view->focus_idx][0] == '\0') {
        if (view->help_scrim) lv_obj_set_hidden(view->help_scrim, true);
        lv_obj_set_hidden(view->help_panel, true);
        return;
    }
    if (view->help_title_lbl) {
        const char *t = view->slots[view->focus_idx].cached_label;
        lv_label_set_text(view->help_title_lbl, t[0] ? t : view->cached_title);
    }
    if (view->help_close_lbl) {
        lv_label_set_text(view->help_close_lbl, view->cached_help_close);
    }
    lv_label_set_text(view->help_lbl, view->cached_help[view->focus_idx]);
    if (view->help_scrim) {
        lv_obj_set_hidden(view->help_scrim, false);
        lv_obj_move_foreground(view->help_scrim);
    }
    lv_obj_set_hidden(view->help_panel, false);
    lv_obj_move_foreground(view->help_panel);
}

static void refresh_counter(z8ui_page_view_t *view)
{
    if (!view->counter_lbl) return;
    uint8_t foc_1 = 0u;
    uint8_t vis_cnt = count_visible_rows(view, &foc_1);
    char buf[16];
    if (foc_1 == 0u) {
        /* Focus is on top-right Return button. */
        char *p = buf;
        *p++ = '-';
        *p++ = '/';
        if (vis_cnt >= 10u) *p++ = (char)('0' + (vis_cnt / 10u));
        *p++ = (char)('0' + (vis_cnt % 10u));
        *p = '\0';
    } else {
        fmt_counter(buf, (uint8_t)(foc_1 - 1u), vis_cnt);
    }
    lv_label_set_text(view->counter_lbl, buf);
}

static void destroy_row_slot(z8ui_row_slot_t *s)
{
    if (s->row_obj) {
        lv_obj_delete(s->row_obj);
    }
    uint8_t *raw = (uint8_t *)s;
    for (size_t i = 0; i < sizeof(*s); ++i) raw[i] = 0u;
}

static lv_obj_t *create_right_group(lv_obj_t *parent, int32_t col_gap)
{
    lv_obj_t *rg = lv_obj_create(parent);
    lv_obj_set_size(rg, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(rg, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(rg, 0, 0);
    lv_obj_set_style_pad_all(rg, 0, 0);
    lv_obj_set_style_pad_column(rg, col_gap, 0);
    lv_obj_set_scrollable(rg, false);
    lv_obj_set_flex_flow(rg, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(rg, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return rg;
}

static void create_row_slot(z8ui_page_view_t *view, uint8_t idx, const z8ui_page_row_t *row)
{
    z8ui_row_slot_t *s = &view->slots[idx];
    destroy_row_slot(s);

    /* Omit Z8UI_ROW_BACK from the list; represented by top-right Nikon Return button. */
    if (row->kind == Z8UI_ROW_BACK) {
        s->kind = row->kind;
        s->state = row->state;
        s->checked = row->checked;
        s->id = row->id;
        str_copy(s->cached_label, sizeof(s->cached_label), row->label);
        str_copy(s->cached_value, sizeof(s->cached_value), row->value);
        return;
    }

    lv_obj_t *r = lv_obj_create(view->list);
    lv_obj_set_width(r, lv_pct(100));
    lv_obj_set_height(r, NK_ROW_H);
    lv_obj_set_style_radius(r, 0, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(r, 2, 0);
    lv_obj_set_style_border_side(r, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(r, lv_color_hex(NK_GROOVE), 0);
    lv_obj_set_style_border_opa(r, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_left(r, 18, 0);
    lv_obj_set_style_pad_right(r, 14, 0);
    lv_obj_set_style_pad_top(r, 0, 0);
    lv_obj_set_style_pad_bottom(r, 0, 0);
    lv_obj_set_scrollable(r, false);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *lbl = lv_label_create(r);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_CLIP);
    lv_label_set_text(lbl, row->label);
    lv_obj_set_flex_grow(lbl, 1);

    s->row_obj = r;
    s->label_obj = lbl;
    s->right_group = NULL;
    s->right_obj = NULL;
    s->chevron_obj = NULL;
    s->switch_obj = NULL;
    s->kind = row->kind;
    s->state = row->state;
    s->checked = row->checked;
    s->id = row->id;
    str_copy(s->cached_label, sizeof(s->cached_label), row->label);
    str_copy(s->cached_value, sizeof(s->cached_value), row->value);

    if (row->kind == Z8UI_ROW_TOGGLE) {
        lv_obj_t *rg = create_right_group(r, 10);
        lv_obj_t *st = lv_label_create(rg);
        lv_label_set_text(st, row->checked ? "ON" : "OFF");
        lv_obj_t *sw = lv_switch_create(rg);
        lv_obj_set_size(sw, 56, 30);
        lv_obj_set_style_radius(sw, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_radius(sw, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
        lv_obj_set_style_radius(sw, LV_RADIUS_CIRCLE, LV_PART_KNOB);
        s->right_group = rg;
        s->right_obj = st;
        s->switch_obj = sw;
    } else if (row->kind == Z8UI_ROW_LINK) {
        char clean_val[Z8UI_PAGE_VALUE_MAX];
        format_link_value(clean_val, sizeof(clean_val), row->value);
        lv_obj_t *rg = create_right_group(r, 12);
        lv_obj_t *v = lv_label_create(rg);
        lv_label_set_text(v, clean_val);
        lv_obj_t *arr = lv_label_create(rg);
        lv_label_set_text(arr, ">");
        s->right_group = rg;
        s->right_obj = v;
        s->chevron_obj = arr;
    } else if (row->kind == Z8UI_ROW_PICK) {
        lv_obj_t *dot = lv_obj_create(r);
        lv_obj_set_size(dot, 20, 20);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(dot, 2, 0);
        lv_obj_set_style_border_opa(dot, LV_OPA_COVER, 0);
        lv_obj_set_style_pad_all(dot, 0, 0);
        lv_obj_set_scrollable(dot, false);
        s->switch_obj = dot;
    } else if (row->kind == Z8UI_ROW_CHOICE || row->kind == Z8UI_ROW_NUMBER ||
               row->kind == Z8UI_ROW_INFO || row->kind == Z8UI_ROW_ACTION) {
        if (row->value[0] || row->kind == Z8UI_ROW_CHOICE ||
            row->kind == Z8UI_ROW_NUMBER || row->kind == Z8UI_ROW_INFO) {
            lv_obj_t *v = lv_label_create(r);
            lv_label_set_text(v, row->value);
            s->right_obj = v;
        }
    }

    ++view->widget_creates;
    apply_row_visual_state(view, idx);
}

static void apply_chrome_fonts(z8ui_page_view_t *view)
{
    if (!view || !view->created) return;
    if (view->title_lbl) lv_obj_set_style_text_font(view->title_lbl, pick_font(view->font_title), 0);
    if (view->counter_lbl) lv_obj_set_style_text_font(view->counter_lbl, pick_font(view->font_small), 0);
    if (view->help_pill_lbl) lv_obj_set_style_text_font(view->help_pill_lbl, pick_font(view->font_body), 0);
    if (view->back_btn_lbl) lv_obj_set_style_text_font(view->back_btn_lbl, pick_font(view->font_title), 0);
    if (view->footer_hint_lbl) lv_obj_set_style_text_font(view->footer_hint_lbl, pick_font(view->font_small), 0);
    if (view->footer_status_lbl) lv_obj_set_style_text_font(view->footer_status_lbl, pick_font(view->font_small), 0);
    if (view->help_title_lbl) lv_obj_set_style_text_font(view->help_title_lbl, pick_font(view->font_body), 0);
    if (view->help_close_lbl) lv_obj_set_style_text_font(view->help_close_lbl, pick_font(view->font_small), 0);
    if (view->help_lbl) lv_obj_set_style_text_font(view->help_lbl, pick_font(view->font_body), 0);
}

void z8ui_page_view_set_fonts(z8ui_page_view_t *view,
                              const lv_font_t *font_title,
                              const lv_font_t *font_body,
                              const lv_font_t *font_small)
{
    if (!view) return;
    view->font_title = font_title;
    view->font_body  = font_body;
    view->font_small = font_small;
    if (!view->created || !view->ui) return;

    z8ui_port_bind_context(view->ui);
    apply_chrome_fonts(view);
    for (uint8_t i = 0u; i < view->row_count; ++i) {
        apply_row_visual_state(view, i);
    }
    if (view->root) {
        lv_obj_invalidate(view->root);
    }
}

int z8ui_page_view_init(z8ui_page_view_t *view, z8ui_context_t *ui)
{
    if (!view || !ui || !ui->initialized || !ui->disp) {
        return -1;
    }
    uint8_t *raw = (uint8_t *)view;
    for (size_t i = 0; i < sizeof(*view); ++i) raw[i] = 0u;
    view->ui = ui;

    z8ui_port_bind_context(ui);
    lv_obj_t *scr = lv_display_get_screen_active(ui->disp);
    if (!scr) {
        return -2;
    }

    lv_obj_set_style_bg_color(scr, lv_color_hex(NK_GROOVE), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_set_style_border_width(scr, 0, 0);
    lv_obj_set_scrollable(scr, false);

    view->root = lv_obj_create(scr);
    lv_obj_set_size(view->root, lv_pct(100), lv_pct(100));
    lv_obj_set_pos(view->root, 0, 0);
    lv_obj_set_style_bg_color(view->root, lv_color_hex(NK_GROOVE), 0);
    lv_obj_set_style_bg_opa(view->root, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(view->root, 0, 0);
    lv_obj_set_style_radius(view->root, 0, 0);
    lv_obj_set_style_pad_all(view->root, 0, 0);
    lv_obj_set_style_pad_row(view->root, 0, 0);
    lv_obj_set_scrollable(view->root, false);
    lv_obj_set_flex_flow(view->root, LV_FLEX_FLOW_COLUMN);

    /* 1. Header bar (54px, #2B2B2B + 8px Nikon Setup orange accent + '?' pill). */
    view->header = lv_obj_create(view->root);
    lv_obj_set_width(view->header, lv_pct(100));
    lv_obj_set_height(view->header, NK_HEADER_H);
    lv_obj_set_style_bg_color(view->header, lv_color_hex(NK_HEADER_BG), 0);
    lv_obj_set_style_bg_opa(view->header, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(view->header, 2, 0);
    lv_obj_set_style_border_side(view->header, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(view->header, lv_color_hex(NK_GROOVE), 0);
    lv_obj_set_style_radius(view->header, 0, 0);
    lv_obj_set_style_pad_all(view->header, 0, 0);
    lv_obj_set_style_pad_right(view->header, 14, 0);
    lv_obj_set_scrollable(view->header, false);
    lv_obj_set_flex_flow(view->header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(view->header, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *accent = lv_obj_create(view->header);
    lv_obj_set_size(accent, 8, NK_HEADER_H - 2);
    lv_obj_set_style_bg_color(accent, lv_color_hex(NK_SETUP_ORANGE), 0);
    lv_obj_set_style_bg_opa(accent, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(accent, 0, 0);
    lv_obj_set_style_radius(accent, 0, 0);
    lv_obj_set_style_pad_all(accent, 0, 0);

    view->title_lbl = lv_label_create(view->header);
    lv_obj_set_style_text_color(view->title_lbl, lv_color_hex(NK_TEXT_WHITE), 0);
    lv_obj_set_style_pad_left(view->title_lbl, 12, 0);
    lv_obj_set_flex_grow(view->title_lbl, 1);
    lv_label_set_long_mode(view->title_lbl, LV_LABEL_LONG_CLIP);
    lv_label_set_text(view->title_lbl, "");

    view->counter_lbl = lv_label_create(view->header);
    lv_obj_set_style_text_color(view->counter_lbl, lv_color_hex(NK_FOOTER_TEXT), 0);
    lv_obj_set_style_pad_right(view->counter_lbl, 10, 0);
    lv_label_set_text(view->counter_lbl, "0/0");

    /* Solid grey circular '?' help button placed immediately left of Return button. */
    view->help_pill = lv_obj_create(view->header);
    lv_obj_set_size(view->help_pill, 36, 36);
    lv_obj_set_style_bg_color(view->help_pill, lv_color_hex(NK_HELP_CIRCLE), 0);
    lv_obj_set_style_bg_opa(view->help_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(view->help_pill, 0, 0);
    lv_obj_set_style_radius(view->help_pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_all(view->help_pill, 0, 0);
    lv_obj_set_style_margin_right(view->help_pill, 10, 0);
    lv_obj_set_scrollable(view->help_pill, false);

    view->help_pill_lbl = lv_label_create(view->help_pill);
    lv_obj_set_style_text_color(view->help_pill_lbl, lv_color_hex(NK_TEXT_WHITE), 0);
    lv_label_set_text(view->help_pill_lbl, "?");
    lv_obj_center(view->help_pill_lbl);

    /* Nikon Z8 top-right Return button (flat dark-grey rounded pill with smooth U-turn arrow). */
    view->back_btn = lv_obj_create(view->header);
    lv_obj_set_size(view->back_btn, 56, 36);
    lv_obj_set_style_bg_color(view->back_btn, lv_color_hex(NK_PILL_BG), 0);
    lv_obj_set_style_bg_opa(view->back_btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(view->back_btn, 0, 0);
    lv_obj_set_style_radius(view->back_btn, 7, 0);
    lv_obj_set_style_pad_all(view->back_btn, 0, 0);
    lv_obj_set_scrollable(view->back_btn, false);

    view->back_btn_lbl = lv_label_create(view->back_btn);
    lv_obj_set_style_text_color(view->back_btn_lbl, lv_color_hex(NK_TEXT_WHITE), 0);
    lv_label_set_text(view->back_btn_lbl, "\xE2\x86\xA9"); /* U+21A9 return arrow */
    lv_obj_center(view->back_btn_lbl);

    /* 2. Body container (scrollable list + 12px Nikon scrollbar strip). */
    view->body = lv_obj_create(view->root);
    lv_obj_set_width(view->body, lv_pct(100));
    lv_obj_set_flex_grow(view->body, 1);
    lv_obj_set_style_bg_color(view->body, lv_color_hex(NK_GROOVE), 0);
    lv_obj_set_style_bg_opa(view->body, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(view->body, 0, 0);
    lv_obj_set_style_radius(view->body, 0, 0);
    lv_obj_set_style_pad_all(view->body, 0, 0);
    lv_obj_set_style_pad_column(view->body, 0, 0);
    lv_obj_set_scrollable(view->body, false);
    lv_obj_set_flex_flow(view->body, LV_FLEX_FLOW_ROW);

    view->list = lv_obj_create(view->body);
    lv_obj_set_height(view->list, lv_pct(100));
    lv_obj_set_flex_grow(view->list, 1);
    lv_obj_set_style_bg_color(view->list, lv_color_hex(NK_ROW_BG), 0);
    lv_obj_set_style_bg_opa(view->list, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(view->list, 0, 0);
    lv_obj_set_style_radius(view->list, 0, 0);
    lv_obj_set_style_pad_all(view->list, 0, 0);
    lv_obj_set_style_pad_row(view->list, 0, 0);
    lv_obj_set_scrollbar_mode(view->list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(view->list, LV_FLEX_FLOW_COLUMN);

    view->scrollbar = lv_obj_create(view->body);
    lv_obj_set_size(view->scrollbar, 12, lv_pct(100));
    lv_obj_set_style_bg_color(view->scrollbar, lv_color_hex(NK_GROOVE), 0);
    lv_obj_set_style_bg_opa(view->scrollbar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(view->scrollbar, 0, 0);
    lv_obj_set_style_radius(view->scrollbar, 0, 0);
    lv_obj_set_style_pad_all(view->scrollbar, 0, 0);
    lv_obj_set_scrollable(view->scrollbar, false);

    view->scroll_thumb = lv_obj_create(view->scrollbar);
    lv_obj_set_size(view->scroll_thumb, 6, 120);
    lv_obj_set_pos(view->scroll_thumb, 3, 6);
    lv_obj_set_style_bg_color(view->scroll_thumb, lv_color_hex(NK_SCROLL_THUMB), 0);
    lv_obj_set_style_bg_opa(view->scroll_thumb, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(view->scroll_thumb, 0, 0);
    lv_obj_set_style_radius(view->scroll_thumb, 2, 0);

    /* 3. Bottom compact key-hint bar (34px). */
    view->footer = lv_obj_create(view->root);
    lv_obj_set_width(view->footer, lv_pct(100));
    lv_obj_set_height(view->footer, NK_FOOTER_H);
    lv_obj_set_style_bg_color(view->footer, lv_color_hex(NK_FOOTER_BG), 0);
    lv_obj_set_style_bg_opa(view->footer, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(view->footer, 2, 0);
    lv_obj_set_style_border_side(view->footer, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_color(view->footer, lv_color_hex(NK_GROOVE), 0);
    lv_obj_set_style_radius(view->footer, 0, 0);
    lv_obj_set_style_pad_left(view->footer, 20, 0);
    lv_obj_set_style_pad_right(view->footer, 20, 0);
    lv_obj_set_style_pad_top(view->footer, 0, 0);
    lv_obj_set_style_pad_bottom(view->footer, 0, 0);
    lv_obj_set_scrollable(view->footer, false);
    lv_obj_set_flex_flow(view->footer, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(view->footer, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    view->footer_hint_lbl = lv_label_create(view->footer);
    lv_obj_set_style_text_color(view->footer_hint_lbl, lv_color_hex(NK_FOOTER_TEXT), 0);
    str_copy(view->cached_footer_hint, sizeof(view->cached_footer_hint),
             "[OK] Select    [?] Help    [MENU] Back");
    lv_label_set_text(view->footer_hint_lbl, view->cached_footer_hint);

    view->footer_status_lbl = lv_label_create(view->footer);
    lv_obj_set_style_text_color(view->footer_status_lbl, lv_color_hex(NK_FOOTER_STATUS), 0);
    lv_label_set_text(view->footer_status_lbl, "");

    /* 4. Help overlay scrim & dialog (hidden until '?' pressed). */
    view->help_scrim = lv_obj_create(scr);
    lv_obj_set_size(view->help_scrim, lv_pct(100), lv_pct(100));
    lv_obj_set_pos(view->help_scrim, 0, 0);
    lv_obj_set_style_bg_color(view->help_scrim, lv_color_hex(NK_GROOVE), 0);
    lv_obj_set_style_bg_opa(view->help_scrim, LV_OPA_60, 0);
    lv_obj_set_style_border_width(view->help_scrim, 0, 0);
    lv_obj_set_style_radius(view->help_scrim, 0, 0);
    lv_obj_set_hidden(view->help_scrim, true);

    view->help_panel = lv_obj_create(scr);
    lv_obj_set_size(view->help_panel, lv_pct(85), lv_pct(62));
    lv_obj_align(view->help_panel, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(view->help_panel, lv_color_hex(NK_HELP_BG), 0);
    lv_obj_set_style_bg_opa(view->help_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(view->help_panel, lv_color_hex(NK_YELLOW), 0);
    lv_obj_set_style_border_width(view->help_panel, 2, 0);
    lv_obj_set_style_radius(view->help_panel, 4, 0);
    lv_obj_set_style_pad_all(view->help_panel, 0, 0);
    lv_obj_set_scrollable(view->help_panel, false);
    lv_obj_set_flex_flow(view->help_panel, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *hh = lv_obj_create(view->help_panel);
    lv_obj_set_size(hh, lv_pct(100), 44);
    lv_obj_set_style_bg_color(hh, lv_color_hex(NK_HEADER_BG), 0);
    lv_obj_set_style_bg_opa(hh, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(hh, 2, 0);
    lv_obj_set_style_border_side(hh, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(hh, lv_color_hex(NK_GROOVE), 0);
    lv_obj_set_style_radius(hh, 0, 0);
    lv_obj_set_style_pad_left(hh, 16, 0);
    lv_obj_set_style_pad_right(hh, 16, 0);
    lv_obj_set_scrollable(hh, false);
    lv_obj_set_flex_flow(hh, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hh, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    view->help_title_lbl = lv_label_create(hh);
    lv_obj_set_style_text_color(view->help_title_lbl, lv_color_hex(NK_YELLOW), 0);
    lv_label_set_text(view->help_title_lbl, "");

    view->help_close_lbl = lv_label_create(hh);
    lv_obj_set_style_text_color(view->help_close_lbl, lv_color_hex(NK_FOOTER_TEXT), 0);
    str_copy(view->cached_help_close, sizeof(view->cached_help_close), "[?] Close");
    lv_label_set_text(view->help_close_lbl, view->cached_help_close);

    view->help_lbl = lv_label_create(view->help_panel);
    lv_label_set_long_mode(view->help_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(view->help_lbl, lv_pct(100));
    lv_obj_set_style_pad_all(view->help_lbl, 18, 0);
    lv_obj_set_style_text_color(view->help_lbl, lv_color_hex(NK_TEXT_WHITE), 0);
    lv_obj_set_style_text_line_space(view->help_lbl, 8, 0);
    lv_label_set_text(view->help_lbl, "");
    lv_obj_set_hidden(view->help_panel, true);

    view->created = 1u;
    apply_chrome_fonts(view);
    return 0;
}

void z8ui_page_view_deinit(z8ui_page_view_t *view)
{
    if (!view || !view->created) {
        return;
    }
    z8ui_port_bind_context(view->ui);
    for (uint8_t i = 0u; i < Z8UI_PAGE_MAX_ROWS; ++i) {
        view->slots[i].row_obj = NULL;
    }
    if (view->help_panel) {
        lv_obj_delete(view->help_panel);
    }
    if (view->help_scrim) {
        lv_obj_delete(view->help_scrim);
    }
    if (view->root) {
        lv_obj_delete(view->root);
    }
    uint8_t *raw = (uint8_t *)view;
    for (size_t i = 0; i < sizeof(*view); ++i) raw[i] = 0u;
}

void z8ui_page_view_sync(z8ui_page_view_t *view, const z8ui_page_model_t *model)
{
    if (!view || !view->created || !model) {
        return;
    }
    z8ui_port_bind_context(view->ui);

    int page_changed = (view->page_id != model->page_id);
    if (page_changed) {
        view->page_id = model->page_id;
        view->scroll_top = 0u;
        view->help_visible = 0u;
        view->alert_visible = 0u;
    }

    if (!str_eq(view->cached_title, model->title)) {
        str_copy(view->cached_title, sizeof(view->cached_title), model->title);
        lv_label_set_text(view->title_lbl, view->cached_title);
        ++view->text_updates;
    }

    if (model->footer_hint[0] != '\0' && !str_eq(view->cached_footer_hint, model->footer_hint)) {
        str_copy(view->cached_footer_hint, sizeof(view->cached_footer_hint), model->footer_hint);
        lv_label_set_text(view->footer_hint_lbl, view->cached_footer_hint);
        ++view->text_updates;
    }

    if (!str_eq(view->cached_footer_status, model->footer_status)) {
        str_copy(view->cached_footer_status, sizeof(view->cached_footer_status), model->footer_status);
        lv_label_set_text(view->footer_status_lbl, view->cached_footer_status);
        ++view->text_updates;
    }

    if (model->help_close_hint[0] != '\0' && !str_eq(view->cached_help_close, model->help_close_hint)) {
        str_copy(view->cached_help_close, sizeof(view->cached_help_close), model->help_close_hint);
        lv_label_set_text(view->help_close_lbl, view->cached_help_close);
        ++view->text_updates;
    }

    uint8_t new_cnt = model->count;
    if (new_cnt > Z8UI_PAGE_MAX_ROWS) new_cnt = Z8UI_PAGE_MAX_ROWS;

    /* Destroy excess slots if page shrank. */
    for (uint8_t i = new_cnt; i < view->row_count; ++i) {
        destroy_row_slot(&view->slots[i]);
        view->cached_help[i][0] = '\0';
    }

    /* Update existing slots incrementally or recreate only if row kind changed. */
    for (uint8_t i = 0u; i < new_cnt; ++i) {
        const z8ui_page_row_t *row = &model->rows[i];
        z8ui_row_slot_t *s = &view->slots[i];
        str_copy(view->cached_help[i], sizeof(view->cached_help[i]), row->help);

        if (row->kind == Z8UI_ROW_BACK) {
            if (s->row_obj || s->kind != Z8UI_ROW_BACK) {
                create_row_slot(view, i, row);
            } else {
                s->id = row->id;
                s->state = row->state;
                str_copy(s->cached_label, sizeof(s->cached_label), row->label);
            }
            continue;
        }
        if (!s->row_obj || s->kind != row->kind) {
            create_row_slot(view, i, row);
            continue;
        }

        s->id = row->id;
        if (!str_eq(s->cached_label, row->label)) {
            str_copy(s->cached_label, sizeof(s->cached_label), row->label);
            lv_label_set_text(s->label_obj, s->cached_label);
            ++view->text_updates;
        }

        if (row->kind == Z8UI_ROW_LINK) {
            if (!str_eq(s->cached_value, row->value)) {
                char clean_val[Z8UI_PAGE_VALUE_MAX];
                format_link_value(clean_val, sizeof(clean_val), row->value);
                str_copy(s->cached_value, sizeof(s->cached_value), row->value);
                if (s->right_obj) {
                    lv_label_set_text(s->right_obj, clean_val);
                    ++view->text_updates;
                }
            }
        } else if (row->kind != Z8UI_ROW_TOGGLE && row->kind != Z8UI_ROW_PICK &&
                   !str_eq(s->cached_value, row->value)) {
            str_copy(s->cached_value, sizeof(s->cached_value), row->value);
            if (s->right_obj) {
                lv_label_set_text(s->right_obj, s->cached_value);
                ++view->text_updates;
            } else if (row->value[0]) {
                lv_obj_t *v = lv_label_create(s->row_obj);
                lv_label_set_text(v, s->cached_value);
                s->right_obj = v;
                ++view->widget_creates;
            }
        }

        if (s->state != row->state || s->checked != row->checked) {
            s->state = row->state;
            s->checked = row->checked;
            apply_row_visual_state(view, i);
        }
    }

    /* Guarantee visual child order in view->list matches logical slot order
     * even when some slots were reused and others recreated via lv_obj_create(). */
    uint8_t vis_idx = 0u;
    for (uint8_t i = 0u; i < new_cnt; ++i) {
        if (view->slots[i].row_obj) {
            lv_obj_move_to_index(view->slots[i].row_obj, (int32_t)vis_idx++);
        }
    }

    view->row_count = new_cnt;
    if (view->row_count == 0u) {
        view->focus_idx = 0u;
    } else if (page_changed || view->focus_idx >= view->row_count) {
        view->focus_idx = 0u;
    }

    for (uint8_t i = 0u; i < view->row_count; ++i) {
        apply_row_visual_state(view, i);
    }
    sync_scroll_window(view);
    refresh_back_btn(view);
    refresh_counter(view);
    refresh_scrollbar(view);
    refresh_help_panel(view);
}

void z8ui_page_view_set_focus(z8ui_page_view_t *view, uint8_t idx)
{
    if (!view || !view->created || view->row_count == 0u) {
        return;
    }
    z8ui_port_bind_context(view->ui);
    if (idx >= view->row_count) {
        idx = (uint8_t)(view->row_count - 1u);
    }
    uint8_t prev = view->focus_idx;
    view->focus_idx = idx;
    if (prev < view->row_count) apply_row_visual_state(view, prev);
    apply_row_visual_state(view, idx);
    sync_scroll_window(view);
    refresh_back_btn(view);
    refresh_counter(view);
    refresh_scrollbar(view);
    refresh_help_panel(view);
}

static z8ui_page_action_t activate_row(z8ui_page_view_t *view, uint8_t idx)
{
    z8ui_page_action_t act = { Z8UI_ACTION_NONE, idx, 0u };
    if (idx >= view->row_count) return act;
    const z8ui_row_slot_t *s = &view->slots[idx];
    act.row_id = s->id;
    if (s->state == Z8UI_ROW_GREY || s->kind == Z8UI_ROW_INFO) {
        return act;
    }
    if (s->kind == Z8UI_ROW_BACK) {
        act.kind = Z8UI_ACTION_BACK;
        return act;
    }
    act.kind = Z8UI_ACTION_ACTIVATE;
    return act;
}

z8ui_page_action_t z8ui_page_view_handle_input(z8ui_page_view_t *view,
                                               const z8ui_page_input_t *in)
{
    z8ui_page_action_t none = { Z8UI_ACTION_NONE, 0u, 0u };
    if (!view || !view->created || !in) {
        return none;
    }
    z8ui_port_bind_context(view->ui);

    if (view->alert_visible) {
        if (in->kind == Z8UI_INPUT_OK || in->kind == Z8UI_INPUT_RIGHT ||
            in->kind == Z8UI_INPUT_LEFT || in->kind == Z8UI_INPUT_BACK ||
            in->kind == Z8UI_INPUT_HELP || in->kind == Z8UI_INPUT_TOUCH_TAP) {
            view->alert_visible = 0u;
            refresh_help_panel(view);
        }
        return none;
    }

    switch (in->kind) {
        case Z8UI_INPUT_UP:
            if (view->help_visible) return none;
            if (view->row_count > 0u) {
                uint8_t next = (view->focus_idx == 0u)
                    ? (uint8_t)(view->row_count - 1u)
                    : (uint8_t)(view->focus_idx - 1u);
                z8ui_page_view_set_focus(view, next);
            }
            return none;

        case Z8UI_INPUT_DOWN:
            if (view->help_visible) return none;
            if (view->row_count > 0u) {
                uint8_t next = (uint8_t)((view->focus_idx + 1u) % view->row_count);
                z8ui_page_view_set_focus(view, next);
            }
            return none;

        case Z8UI_INPUT_REAR_DIAL:
        case Z8UI_INPUT_FRONT_DIAL:
            if (view->help_visible) return none;
            if (view->row_count > 0u && in->steps != 0) {
                int32_t cur = (int32_t)view->focus_idx + (int32_t)in->steps;
                int32_t cnt = (int32_t)view->row_count;
                cur %= cnt;
                if (cur < 0) cur += cnt;
                z8ui_page_view_set_focus(view, (uint8_t)cur);
            }
            return none;

        case Z8UI_INPUT_HELP:
            if (view->help_visible) {
                view->help_visible = 0u;
            } else if (view->focus_idx < view->row_count &&
                       view->cached_help[view->focus_idx][0] != '\0') {
                view->help_visible = 1u;
            }
            refresh_help_panel(view);
            return none;

        case Z8UI_INPUT_BACK:
            if (view->help_visible) {
                view->help_visible = 0u;
                refresh_help_panel(view);
                return none;
            }
            return (z8ui_page_action_t){ Z8UI_ACTION_BACK, view->focus_idx, 0u };

        case Z8UI_INPUT_LEFT:
            if (view->help_visible) {
                view->help_visible = 0u;
                refresh_help_panel(view);
                return none;
            }
            return (z8ui_page_action_t){ Z8UI_ACTION_BACK, view->focus_idx, 0u };

        case Z8UI_INPUT_RIGHT:
        case Z8UI_INPUT_OK:
            if (view->help_visible) {
                view->help_visible = 0u;
                refresh_help_panel(view);
                return none;
            }
            return activate_row(view, view->focus_idx);

        case Z8UI_INPUT_TOUCH_TAP: {
            if (view->help_visible) {
                view->help_visible = 0u;
                refresh_help_panel(view);
                return none;
            }
            lv_obj_update_layout(view->root);
            if (view->back_btn) {
                lv_area_t bc;
                lv_obj_get_coords(view->back_btn, &bc);
                if (in->x >= bc.x1 && in->x <= bc.x2 && in->y >= bc.y1 && in->y <= bc.y2) {
                    return (z8ui_page_action_t){ Z8UI_ACTION_BACK, view->focus_idx, 0u };
                }
            }
            if (view->help_pill) {
                lv_area_t hc;
                lv_obj_get_coords(view->help_pill, &hc);
                if (in->x >= hc.x1 && in->x <= hc.x2 && in->y >= hc.y1 && in->y <= hc.y2) {
                    view->help_visible = 1u;
                    refresh_help_panel(view);
                    return none;
                }
            }
            for (uint8_t i = 0u; i < view->row_count; ++i) {
                lv_obj_t *r = view->slots[i].row_obj;
                if (!r) continue;
                lv_area_t coords;
                lv_obj_get_coords(r, &coords);
                if (in->x >= coords.x1 && in->x <= coords.x2 &&
                    in->y >= coords.y1 && in->y <= coords.y2) {
                    z8ui_page_view_set_focus(view, i);
                    return activate_row(view, i);
                }
            }
            return none;
        }

        default:
            return none;
    }
}

void z8ui_page_view_set_alert(z8ui_page_view_t *view,
                              const char *title,
                              const char *body)
{
    if (!view || !view->created) {
        return;
    }
    z8ui_port_bind_context(view->ui);
    if (!body || body[0] == '\0') {
        view->alert_visible = 0u;
        view->alert_title[0] = '\0';
        view->alert_body[0] = '\0';
    } else {
        str_copy(view->alert_title, sizeof(view->alert_title), title ? title : "");
        str_copy(view->alert_body, sizeof(view->alert_body), body);
        view->alert_visible = 1u;
        view->help_visible = 0u;
    }
    refresh_help_panel(view);
}

int z8ui_page_view_is_modal_open(const z8ui_page_view_t *view)
{
    if (!view || !view->created) return 0;
    return (view->alert_visible || view->help_visible) ? 1 : 0;
}
