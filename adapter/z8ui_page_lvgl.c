/**
 * @file z8ui_page_lvgl.c
 * Portable LVGL 9 configuration page renderer & input controller (zero .data/.bss).
 *
 * Laid out like the Nikon Z8 Custom Settings menu, 644 x 480 next to the stock sidebar:
 *   Header  52px  back arrow, centred title with an optional section letter, '?'
 *   Rows    6 x 56px (2px groove included), yellow bar on the focused row
 *   Strip   the rest: what the focused row does, in up to two lines
 * A NUMBER page shows the focused row as one large value instead of the rows.
 */
#include "z8ui_page_lvgl.h"

#define NK_HEADER_BG     0x2B2B2Bu
#define NK_ROW_BG        0x222222u
#define NK_LIST_BG       0x111111u
#define NK_STRIP_BG      0x181818u
#define NK_GROOVE        0x000000u
#define NK_YELLOW        0xFBD624u
#define NK_TEXT_WHITE    0xFFFFFFu
#define NK_TEXT_BLACK    0x111111u
#define NK_TEXT_VAL      0xD4D4D4u
#define NK_TEXT_GREY     0x8C8C8Cu
#define NK_TEXT_GREY_FOC 0x554800u
#define NK_CHEVRON       0x8E8E8Eu
#define NK_HELP_CIRCLE   0xBDBDBDu
#define NK_HELP_BG       0x1E1E1Eu
#define NK_HELP_CLOSE    0xB8B8B8u
#define NK_SCROLL_THUMB  0xCCCCCCu
#define NK_SEG_OFF       0x4A4A4Au
#define NK_SW_OFF        0x5A5A5Au
#define NK_SW_OFF_FOC    0x665600u
#define NK_SW_INK        0x1A1A1Au
#define NK_SW_KNOB       0xF0F0F0u

#define NK_HEADER_H      52
#define NK_ROW_H         56
#define NK_VISIBLE_ROWS  6u
#define NK_BODY_H        (NK_ROW_H * (int32_t)NK_VISIBLE_ROWS)
#define NK_PAD_X         18
#define NK_SCROLLBAR_W   10
#define NK_STRIP_LINE_H  31
#define NK_NUMBER_W      480
#define NK_SEG_GAP       6

static const uint32_t k_tile_bg[5] = { 0xA8392Cu, 0x2A67A6u, 0x2C7546u, 0x7549A0u, 0x626262u };
static const lv_point_precise_t k_chevron[3] = { { 1, 1 }, { 10, 10 }, { 1, 19 } };
static const lv_point_precise_t k_back[3]    = { { 11, 1 }, { 1, 11 }, { 11, 21 } };
static const lv_point_precise_t k_tick[3]    = { { 2, 10 }, { 10, 18 }, { 25, 2 } };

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
    size_t i = 0u;
    while (src && i + 1u < cap && src[i]) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}

static void format_link_value(char *dst, size_t cap, const char *v)
{
    str_copy(dst, cap, v);
    size_t n = 0u;
    while (dst[n]) ++n;
    while (n > 0u && (dst[n - 1u] == ' ' || dst[n - 1u] == '>')) dst[--n] = '\0';
}

/* Bytes of the sentence end at p ('.', '!', or an ideographic full stop), else 0. */
static size_t sentence_end(const char *p)
{
    if ((p[0] == '.' || p[0] == '!') && (p[1] == '\0' || p[1] == ' ' || p[1] == '\n')) return 1u;
    return ((uint8_t)p[0] == 0xE3u && (uint8_t)p[1] == 0x80u && (uint8_t)p[2] == 0x82u) ? 3u : 0u;
}

/* The help texts carry line breaks for Nikon's narrow help window. Undo them: a break
 * between ASCII words becomes a space, one between ideographs disappears. With
 * keep_paragraphs a break after a full stop or colon stays. */
static void reflow(char *dst, size_t cap, const char *src, int keep_paragraphs)
{
    size_t n = 0u;
    for (size_t i = 0u; src[i] && n + 1u < cap; ++i) {
        if (src[i] != '\n') {
            dst[n++] = src[i];
            continue;
        }
        char prev = n ? dst[n - 1u] : ' ';
        int stop = prev == '.' || prev == ':' ||
                   (n >= 3u && (uint8_t)dst[n - 3u] == 0xE3u && (uint8_t)dst[n - 2u] == 0x80u &&
                    (uint8_t)dst[n - 1u] == 0x82u) ||
                   (n >= 3u && (uint8_t)dst[n - 3u] == 0xEFu && (uint8_t)dst[n - 2u] == 0xBCu &&
                    (uint8_t)dst[n - 1u] == 0x9Au);
        if (keep_paragraphs && (stop || prev == '\n')) {
            dst[n++] = '\n';
        } else if (prev != ' ' && prev != '-' && (uint8_t)prev < 0x80u && (uint8_t)src[i + 1u] < 0x80u) {
            dst[n++] = ' ';
        }
    }
    /* Never leave half a character behind when the text was cut. */
    while (n > 0u && n + 1u >= cap && ((uint8_t)dst[n - 1u] & 0x80u)) --n;
    dst[n] = '\0';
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

/* Shown only when there is something to scroll to. */
static void refresh_scrollbar(z8ui_page_view_t *view)
{
    if (!view->scrollbar || !view->scroll_thumb) return;
    int32_t vis_cnt = count_visible_rows(view, NULL);
    int needed = vis_cnt > (int32_t)NK_VISIBLE_ROWS;
    int32_t width = (int32_t)view->ui->width;
    lv_obj_set_hidden(view->scrollbar, !needed);
    lv_obj_set_width(view->list, needed ? width - NK_SCROLLBAR_W : width);
    if (!needed) return;

    int32_t track_h = NK_BODY_H - 8;
    int32_t thumb_h = (track_h * (int32_t)NK_VISIBLE_ROWS) / vis_cnt;
    int32_t max_top = vis_cnt - (int32_t)NK_VISIBLE_ROWS;
    lv_obj_set_size(view->scroll_thumb, 6, thumb_h);
    lv_obj_set_pos(view->scroll_thumb, 3, 4 + (track_h - thumb_h) * (int32_t)view->scroll_top / max_top);
}

static lv_obj_t *plain_box(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t bg)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_radius(o, 0, 0);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_set_scrollable(o, false);
    return o;
}

static lv_obj_t *stroke(lv_obj_t *parent, const lv_point_precise_t *pts, int32_t width, uint32_t color)
{
    lv_obj_t *l = lv_line_create(parent);
    lv_line_set_points(l, pts, 3u);
    lv_obj_set_style_line_width(l, width, 0);
    lv_obj_set_style_line_color(l, lv_color_hex(color), 0);
    return l;
}

static lv_obj_t *create_tile(lv_obj_t *parent)
{
    lv_obj_t *t = plain_box(parent, 0, 0, 36, 36, k_tile_bg[0]);
    lv_obj_set_style_radius(t, 4, 0);
    lv_obj_t *l = lv_label_create(t);
    lv_obj_set_style_text_color(l, lv_color_hex(NK_TEXT_WHITE), 0);
    lv_label_set_text(l, "a");
    lv_obj_align(l, LV_ALIGN_CENTER, 0, -1);
    return t;
}

static void paint_tile(const z8ui_page_view_t *view, lv_obj_t *tile, uint8_t letter)
{
    if (!tile || letter == 0u || letter > 5u) return;
    char text[2] = { (char)('a' + letter - 1u), '\0' };
    lv_obj_t *l = lv_obj_get_child(tile, 0);
    lv_obj_set_style_bg_color(tile, lv_color_hex(k_tile_bg[letter - 1u]), 0);
    lv_obj_set_style_text_font(l, pick_font(view->font_body), 0);
    lv_label_set_text(l, text);
}

static int row_opens(uint8_t kind)
{
    return kind == Z8UI_ROW_LINK || kind == Z8UI_ROW_CHOICE || kind == Z8UI_ROW_NUMBER;
}

static void apply_row_visual_state(z8ui_page_view_t *view, uint8_t idx)
{
    z8ui_row_slot_t *s = &view->slots[idx];
    if (!s->row_obj) return;

    int focused = (idx == view->focus_idx);
    int grey = (s->state == Z8UI_ROW_GREY);
    const lv_font_t *font = pick_font(view->font_body);
    uint32_t fg   = focused ? (grey ? NK_TEXT_GREY_FOC : NK_TEXT_BLACK) : (grey ? NK_TEXT_GREY : NK_TEXT_WHITE);
    uint32_t dim  = focused ? fg : (grey ? NK_TEXT_GREY : NK_TEXT_VAL);
    uint32_t mark = focused ? fg : NK_CHEVRON;

    lv_obj_set_style_bg_color(s->row_obj, lv_color_hex(focused ? NK_YELLOW : NK_ROW_BG), 0);
    paint_tile(view, s->tile_obj, s->tile);
    if (s->code_obj) {
        lv_obj_set_style_text_font(s->code_obj, font, 0);
        lv_obj_set_style_text_color(s->code_obj, lv_color_hex(fg), 0);
    }
    lv_obj_set_style_text_font(s->label_obj, font, 0);
    lv_obj_set_style_text_color(s->label_obj, lv_color_hex(fg), 0);
    lv_obj_set_style_max_height(s->label_obj, lv_font_get_line_height(font), 0);
    if (s->right_obj) {
        lv_obj_set_style_text_font(s->right_obj, font, 0);
        lv_obj_set_style_text_color(s->right_obj, lv_color_hex(dim), 0);
        lv_obj_set_style_max_height(s->right_obj, lv_font_get_line_height(font), 0);
    }
    if (s->chevron_obj) {
        lv_obj_set_style_line_color(s->chevron_obj, lv_color_hex(mark), 0);
    }
    if (!s->switch_obj) return;

    if (s->kind == Z8UI_ROW_PICK) {
        lv_obj_set_style_line_color(s->switch_obj, lv_color_hex(focused ? NK_TEXT_BLACK : NK_YELLOW), 0);
        lv_obj_set_hidden(s->switch_obj, !s->checked);
        return;
    }
    if (s->checked) lv_obj_add_state(s->switch_obj, LV_STATE_CHECKED);
    else lv_obj_remove_state(s->switch_obj, LV_STATE_CHECKED);
    lv_obj_set_style_opa(s->switch_obj, grey ? LV_OPA_40 : LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s->switch_obj, lv_color_hex(focused ? NK_SW_OFF_FOC : NK_SW_OFF), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s->switch_obj, lv_color_hex(focused ? NK_SW_INK : NK_YELLOW),
                              LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(s->switch_obj, lv_color_hex(NK_SW_KNOB), LV_PART_KNOB);
    lv_obj_set_style_bg_color(s->switch_obj, lv_color_hex(focused ? NK_YELLOW : NK_SW_INK),
                              LV_PART_KNOB | LV_STATE_CHECKED);
}

/* As many whole sentences as fit in two lines. A longer first sentence is cut with dots. */
static void refresh_strip(z8ui_page_view_t *view)
{
    if (!view->strip_lbl) return;
    const char *src = view->cached_hint;
    if (!src[0] && view->focus_idx < view->row_count) src = view->cached_help[view->focus_idx];

    char *text = view->strip_text;
    const lv_font_t *font = pick_font(view->font_small);
    int32_t line = lv_font_get_line_height(font);
    int32_t space = NK_STRIP_LINE_H > line ? NK_STRIP_LINE_H - line : 0;
    int32_t width = (int32_t)view->ui->width - 2 * NK_PAD_X;
    size_t fits = 0u;
    reflow(text, sizeof(view->strip_text), src, 0);
    for (size_t i = 0u; text[i]; ++i) {
        size_t end = sentence_end(&text[i]);
        if (!end) continue;
        lv_point_t size;
        char keep = text[i + end];
        text[i + end] = '\0';
        lv_text_get_size(&size, text, font, 0, space, width, LV_TEXT_FLAG_NONE);
        text[i + end] = keep;
        if (fits && size.y > 2 * line + space) break;
        fits = i + end;
    }
    if (fits) text[fits] = '\0';
    lv_obj_set_style_text_font(view->strip_lbl, font, 0);
    lv_obj_set_style_text_line_space(view->strip_lbl, space, 0);
    lv_obj_set_style_max_height(view->strip_lbl, 2 * line + space, 0);
    lv_label_set_text(view->strip_lbl, text);
}

static void refresh_number(z8ui_page_view_t *view)
{
    int on = view->mode == Z8UI_PAGE_NUMBER && view->row_count > 1u;
    lv_obj_set_hidden(view->number, !on);
    if (!on) return;
    const z8ui_row_slot_t *cur = &view->slots[view->focus_idx];
    uint32_t segs = (uint32_t)view->row_count - 1u;
    if (segs > Z8UI_PAGE_MAX_SEGMENTS) segs = Z8UI_PAGE_MAX_SEGMENTS;
    int32_t pitch = (NK_NUMBER_W + NK_SEG_GAP) / (int32_t)segs;
    lv_label_set_text(view->number_lbl, cur->cached_label);
    lv_label_set_text(view->number_lo, view->slots[0].cached_value);
    lv_label_set_text(view->number_hi, view->slots[view->row_count - 1u].cached_value);
    for (uint32_t i = 0u; i < Z8UI_PAGE_MAX_SEGMENTS; ++i) {
        lv_obj_t *seg = view->segments[i];
        lv_obj_set_hidden(seg, i >= segs);
        if (i >= segs) continue;
        lv_obj_set_pos(seg, (int32_t)i * pitch, 142);
        lv_obj_set_size(seg, pitch - NK_SEG_GAP, 20);
        lv_obj_set_style_bg_color(seg, lv_color_hex(i < view->focus_idx ? NK_YELLOW : NK_SEG_OFF), 0);
    }
}

static void refresh_help_panel(z8ui_page_view_t *view)
{
    if (!view->help_panel || !view->help_lbl) return;
    int alert = view->alert_visible && view->alert_body[0] != '\0';
    int help = !alert && view->help_visible && view->focus_idx < view->row_count &&
               view->cached_help[view->focus_idx][0] != '\0';
    lv_obj_set_hidden(view->help_scrim, !alert && !help);
    lv_obj_set_hidden(view->help_panel, !alert && !help);
    if (!alert && !help) return;

    const char *title = alert ? view->alert_title : view->slots[view->focus_idx].cached_label;
    if (view->mode == Z8UI_PAGE_NUMBER && !alert) title = "";
    lv_label_set_text(view->help_title_lbl, title[0] ? title : view->cached_title);
    lv_label_set_text(view->help_close_lbl, alert ? "[OK]" : view->cached_help_close);
    reflow(view->help_text, sizeof(view->help_text),
           alert ? view->alert_body : view->cached_help[view->focus_idx], 1);
    lv_label_set_text(view->help_lbl, view->help_text);
    lv_obj_move_foreground(view->help_scrim);
    lv_obj_move_foreground(view->help_panel);
}

static void refresh_focus(z8ui_page_view_t *view)
{
    sync_scroll_window(view);
    refresh_scrollbar(view);
    refresh_number(view);
    refresh_strip(view);
    refresh_help_panel(view);
}

static void destroy_row_slot(z8ui_row_slot_t *s)
{
    if (s->row_obj) {
        lv_obj_delete(s->row_obj);
    }
    uint8_t *raw = (uint8_t *)s;
    for (size_t i = 0; i < sizeof(*s); ++i) raw[i] = 0u;
}

static lv_obj_t *row_label(lv_obj_t *row, const char *text)
{
    lv_obj_t *l = lv_label_create(row);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_label_set_text(l, text);
    return l;
}

static void create_row_slot(z8ui_page_view_t *view, uint8_t idx, const z8ui_page_row_t *row)
{
    z8ui_row_slot_t *s = &view->slots[idx];
    destroy_row_slot(s);

    s->kind = row->kind;
    s->state = row->state;
    s->checked = row->checked;
    s->tile = row->tile;
    s->id = row->id;
    str_copy(s->cached_code, sizeof(s->cached_code), row->code);
    str_copy(s->cached_label, sizeof(s->cached_label), row->label);
    str_copy(s->cached_value, sizeof(s->cached_value), row->value);
    /* Back is the arrow in the header, and a NUMBER page draws no rows. */
    if (row->kind == Z8UI_ROW_BACK || view->mode == Z8UI_PAGE_NUMBER) return;

    lv_obj_t *r = plain_box(view->list, 0, 0, lv_pct(100), NK_ROW_H, NK_ROW_BG);
    lv_obj_set_style_border_width(r, 2, 0);
    lv_obj_set_style_border_side(r, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(r, lv_color_hex(NK_GROOVE), 0);
    lv_obj_set_style_border_opa(r, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_left(r, row->tile ? 14 : NK_PAD_X, 0);
    lv_obj_set_style_pad_right(r, 16, 0);
    lv_obj_set_style_pad_column(r, row->tile ? 18 : 14, 0);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    s->row_obj = r;

    if (row->tile) s->tile_obj = create_tile(r);
    if (row->code[0]) {
        s->code_obj = lv_label_create(r);
        lv_label_set_text(s->code_obj, row->code);
        lv_label_set_long_mode(s->code_obj, LV_LABEL_LONG_MODE_CLIP);
        lv_obj_set_width(s->code_obj, 40);
    }
    s->label_obj = row_label(r, row->label);
    lv_obj_set_flex_grow(s->label_obj, 1);

    if (row->kind != Z8UI_ROW_TOGGLE && row->kind != Z8UI_ROW_PICK) {
        char value[Z8UI_PAGE_VALUE_MAX];
        format_link_value(value, sizeof(value), row->value);
        s->right_obj = row_label(r, value);
        lv_obj_set_style_max_width(s->right_obj, lv_pct(66), 0);
    }
    if (row_opens(row->kind)) {
        s->chevron_obj = stroke(r, k_chevron, 3, NK_CHEVRON);
    } else if (row->kind == Z8UI_ROW_PICK) {
        s->switch_obj = stroke(r, k_tick, 4, NK_YELLOW);
    } else if (row->kind == Z8UI_ROW_TOGGLE) {
        lv_obj_t *sw = lv_switch_create(r);
        lv_obj_set_size(sw, 52, 28);
        lv_obj_set_style_radius(sw, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_radius(sw, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
        lv_obj_set_style_radius(sw, LV_RADIUS_CIRCLE, LV_PART_KNOB);
        lv_obj_set_style_pad_all(sw, -3, LV_PART_KNOB);
        s->switch_obj = sw;
    }

    ++view->widget_creates;
    apply_row_visual_state(view, idx);
}

static void apply_chrome_fonts(z8ui_page_view_t *view)
{
    if (!view || !view->created) return;
    const lv_font_t *title = pick_font(view->font_title);
    const lv_font_t *small = pick_font(view->font_small);
    lv_obj_set_style_text_font(view->title_lbl, title, 0);
    lv_obj_set_style_text_font(view->help_pill_lbl, title, 0);
    lv_obj_set_style_text_font(view->help_title_lbl, pick_font(view->font_body), 0);
    lv_obj_set_style_text_font(view->help_close_lbl, small, 0);
    lv_obj_set_style_text_font(view->help_lbl, small, 0);
    lv_obj_set_style_text_font(view->number_lbl, view->font_big ? view->font_big : title, 0);
    lv_obj_set_style_text_font(view->number_lo, small, 0);
    lv_obj_set_style_text_font(view->number_hi, small, 0);
    paint_tile(view, view->title_tile, view->title_tile_idx);
}

void z8ui_page_view_set_big_font(z8ui_page_view_t *view, const lv_font_t *font_big)
{
    if (view) view->font_big = font_big;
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
    refresh_focus(view);
    lv_obj_invalidate(view->root);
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
    int32_t w = (int32_t)ui->width;
    int32_t h = (int32_t)ui->height;

    lv_obj_set_style_bg_color(scr, lv_color_hex(NK_GROOVE), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_set_style_border_width(scr, 0, 0);
    lv_obj_set_scrollable(scr, false);

    view->root = plain_box(scr, 0, 0, lv_pct(100), lv_pct(100), NK_LIST_BG);

    /* 1. Header. */
    view->header = plain_box(view->root, 0, 0, w, NK_HEADER_H, NK_HEADER_BG);

    view->back_btn = plain_box(view->header, 8, 4, 56, 44, NK_HEADER_BG);
    lv_obj_align(stroke(view->back_btn, k_back, 3, NK_TEXT_VAL), LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_hidden(view->back_btn, true);

    lv_obj_t *tb = plain_box(view->header, 64, 0, w - 128, NK_HEADER_H, NK_HEADER_BG);
    lv_obj_set_style_pad_column(tb, 12, 0);
    lv_obj_set_flex_flow(tb, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tb, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    view->title_tile = create_tile(tb);
    lv_obj_set_hidden(view->title_tile, true);
    view->title_lbl = lv_label_create(tb);
    lv_obj_set_style_text_color(view->title_lbl, lv_color_hex(NK_TEXT_WHITE), 0);
    lv_label_set_text(view->title_lbl, "");

    view->help_pill = plain_box(view->header, w - 48, 8, 36, 36, NK_HELP_CIRCLE);
    lv_obj_set_style_radius(view->help_pill, LV_RADIUS_CIRCLE, 0);
    view->help_pill_lbl = lv_label_create(view->help_pill);
    lv_obj_set_style_text_color(view->help_pill_lbl, lv_color_hex(NK_SW_INK), 0);
    lv_label_set_text(view->help_pill_lbl, "?");
    lv_obj_center(view->help_pill_lbl);

    /* 2. Rows, or one large number. */
    view->body = plain_box(view->root, 0, NK_HEADER_H, w, NK_BODY_H, NK_LIST_BG);
    view->list = plain_box(view->body, 0, 0, w, NK_BODY_H, NK_LIST_BG);
    lv_obj_set_scrollable(view->list, true);
    lv_obj_set_style_pad_row(view->list, 0, 0);
    lv_obj_set_scrollbar_mode(view->list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(view->list, LV_FLEX_FLOW_COLUMN);

    view->scrollbar = plain_box(view->body, w - NK_SCROLLBAR_W, 0, NK_SCROLLBAR_W, NK_BODY_H, NK_GROOVE);
    view->scroll_thumb = plain_box(view->scrollbar, 3, 4, 6, 120, NK_SCROLL_THUMB);
    lv_obj_set_style_radius(view->scroll_thumb, 3, 0);
    lv_obj_set_hidden(view->scrollbar, true);

    view->number = plain_box(view->body, 0, 0, w, NK_BODY_H, NK_ROW_BG);
    lv_obj_set_style_pad_left(view->number, (w - NK_NUMBER_W) / 2, 0);
    lv_obj_set_style_pad_right(view->number, (w - NK_NUMBER_W) / 2, 0);
    lv_obj_set_style_pad_top(view->number, 58, 0);
    view->number_lbl = lv_label_create(view->number);
    lv_obj_set_style_text_color(view->number_lbl, lv_color_hex(NK_TEXT_WHITE), 0);
    lv_obj_align(view->number_lbl, LV_ALIGN_TOP_MID, 0, 0);
    for (uint32_t i = 0u; i < Z8UI_PAGE_MAX_SEGMENTS; ++i) {
        view->segments[i] = plain_box(view->number, 0, 142, 20, 20, NK_SEG_OFF);
    }
    view->number_lo = lv_label_create(view->number);
    lv_obj_set_style_text_color(view->number_lo, lv_color_hex(NK_TEXT_VAL), 0);
    lv_obj_align(view->number_lo, LV_ALIGN_TOP_LEFT, 0, 190);
    view->number_hi = lv_label_create(view->number);
    lv_obj_set_style_text_color(view->number_hi, lv_color_hex(NK_TEXT_VAL), 0);
    lv_obj_align(view->number_hi, LV_ALIGN_TOP_RIGHT, 0, 190);
    lv_obj_set_hidden(view->number, true);

    /* 3. Help strip. */
    view->strip = plain_box(view->root, 0, NK_HEADER_H + NK_BODY_H, w,
                            h - NK_HEADER_H - NK_BODY_H, NK_STRIP_BG);
    lv_obj_set_style_border_width(view->strip, 2, 0);
    lv_obj_set_style_border_side(view->strip, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_color(view->strip, lv_color_hex(NK_GROOVE), 0);
    view->strip_lbl = lv_label_create(view->strip);
    lv_label_set_long_mode(view->strip_lbl, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(view->strip_lbl, w - 2 * NK_PAD_X);
    lv_obj_set_style_text_color(view->strip_lbl, lv_color_hex(NK_TEXT_VAL), 0);
    lv_label_set_text(view->strip_lbl, "");
    lv_obj_align(view->strip_lbl, LV_ALIGN_LEFT_MID, NK_PAD_X, 0);

    /* 4. Full help and alerts (hidden until '?' is pressed). */
    view->help_scrim = plain_box(scr, 0, 0, w, h, NK_GROOVE);
    lv_obj_set_style_bg_opa(view->help_scrim, LV_OPA_60, 0);
    lv_obj_set_hidden(view->help_scrim, true);

    view->help_panel = plain_box(scr, 0, 0, w - 48, LV_SIZE_CONTENT, NK_HELP_BG);
    lv_obj_align(view->help_panel, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_radius(view->help_panel, 4, 0);
    lv_obj_set_flex_flow(view->help_panel, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *hh = plain_box(view->help_panel, 0, 0, lv_pct(100), NK_HEADER_H, NK_HEADER_BG);
    lv_obj_set_style_pad_left(hh, 20, 0);
    lv_obj_set_style_pad_right(hh, 20, 0);
    lv_obj_set_flex_flow(hh, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hh, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    view->help_title_lbl = lv_label_create(hh);
    lv_obj_set_style_text_color(view->help_title_lbl, lv_color_hex(NK_YELLOW), 0);
    lv_label_set_text(view->help_title_lbl, "");

    view->help_close_lbl = lv_label_create(hh);
    lv_obj_set_style_text_color(view->help_close_lbl, lv_color_hex(NK_HELP_CLOSE), 0);
    str_copy(view->cached_help_close, sizeof(view->cached_help_close), "[?] Close");
    lv_label_set_text(view->help_close_lbl, view->cached_help_close);

    view->help_lbl = lv_label_create(view->help_panel);
    lv_label_set_long_mode(view->help_lbl, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(view->help_lbl, lv_pct(100));
    lv_obj_set_style_pad_all(view->help_lbl, 20, 0);
    lv_obj_set_style_text_color(view->help_lbl, lv_color_hex(NK_TEXT_WHITE), 0);
    lv_obj_set_style_text_line_space(view->help_lbl, 9, 0);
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
    if (view->mode != model->mode) {
        /* The two kinds of page keep different widgets for a row. */
        for (uint8_t i = 0u; i < view->row_count; ++i) destroy_row_slot(&view->slots[i]);
        view->row_count = 0u;
        view->mode = model->mode;
    }

    if (!str_eq(view->cached_title, model->title)) {
        str_copy(view->cached_title, sizeof(view->cached_title), model->title);
        lv_label_set_text(view->title_lbl, view->cached_title);
        ++view->text_updates;
    }
    if (view->title_tile_idx != model->title_tile) {
        view->title_tile_idx = model->title_tile;
        lv_obj_set_hidden(view->title_tile, model->title_tile == 0u);
        paint_tile(view, view->title_tile, view->title_tile_idx);
    }
    if (view->has_back != model->has_back) {
        view->has_back = model->has_back;
        lv_obj_set_hidden(view->back_btn, !model->has_back);
    }
    str_copy(view->cached_hint, sizeof(view->cached_hint), model->hint);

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

        if (row->kind == Z8UI_ROW_BACK || view->mode == Z8UI_PAGE_NUMBER || !s->row_obj ||
            s->kind != row->kind || s->tile != row->tile || !str_eq(s->cached_code, row->code)) {
            create_row_slot(view, i, row);
            continue;
        }

        s->id = row->id;
        if (!str_eq(s->cached_label, row->label)) {
            str_copy(s->cached_label, sizeof(s->cached_label), row->label);
            lv_label_set_text(s->label_obj, s->cached_label);
            ++view->text_updates;
        }

        if (s->right_obj && !str_eq(s->cached_value, row->value)) {
            char value[Z8UI_PAGE_VALUE_MAX];
            format_link_value(value, sizeof(value), row->value);
            str_copy(s->cached_value, sizeof(s->cached_value), row->value);
            lv_label_set_text(s->right_obj, value);
            ++view->text_updates;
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
    refresh_focus(view);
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
    refresh_focus(view);
}

/* Rows wrap around. The value of a NUMBER page stops at its ends, and UP raises it. */
static void move_focus(z8ui_page_view_t *view, int32_t steps)
{
    int32_t count = view->row_count;
    if (view->help_visible || count == 0) return;
    int32_t to = (int32_t)view->focus_idx + (view->mode == Z8UI_PAGE_NUMBER ? -steps : steps);
    if (view->mode == Z8UI_PAGE_NUMBER) {
        to = to < 0 ? 0 : to >= count ? count - 1 : to;
    } else {
        to %= count;
        if (to < 0) to += count;
    }
    z8ui_page_view_set_focus(view, (uint8_t)to);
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
            move_focus(view, -1);
            return none;

        case Z8UI_INPUT_DOWN:
            move_focus(view, 1);
            return none;

        case Z8UI_INPUT_REAR_DIAL:
        case Z8UI_INPUT_FRONT_DIAL:
            move_focus(view, in->steps);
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
            if (view->has_back) {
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
