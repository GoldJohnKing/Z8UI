/**
 * @file z8ui_page_lvgl.c
 * Portable LVGL 9 configuration page renderer & input controller (zero .data/.bss).
 */
#include "z8ui_page_lvgl.h"

/* Nikon-inspired high-contrast dark menu palette. */
#define COL_BG_SCREEN   0x14181Eu
#define COL_BG_HEADER   0x1E2530u
#define COL_BG_ROW      0x1B212Bu
#define COL_BG_FOCUS    0x29394Fu
#define COL_BORDER_ROW  0x2D3746u
#define COL_ACCENT      0xF5C400u
#define COL_TEXT_MAIN   0xF2F5F9u
#define COL_TEXT_VALUE  0xB8C7D9u
#define COL_TEXT_GREY   0x6E7886u
#define COL_BG_HELP     0x10141Au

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
    /* Format "F/C" using integer-only digits. */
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

static void apply_row_visual_state(z8ui_page_view_t *view, uint8_t idx)
{
    z8ui_row_slot_t *s = &view->slots[idx];
    if (!s->row_obj) return;

    int focused = (idx == view->focus_idx);
    int grey = (s->state == Z8UI_ROW_GREY) || (s->kind == Z8UI_ROW_INFO);

    lv_obj_set_style_bg_color(s->row_obj,
        lv_color_hex(focused ? COL_BG_FOCUS : COL_BG_ROW), 0);
    lv_obj_set_style_border_color(s->row_obj,
        lv_color_hex(focused ? COL_ACCENT : COL_BORDER_ROW), 0);
    lv_obj_set_style_border_width(s->row_obj, focused ? 2 : 1, 0);

    if (s->label_obj) {
        lv_obj_set_style_text_color(s->label_obj,
            lv_color_hex(grey ? COL_TEXT_GREY : COL_TEXT_MAIN), 0);
    }
    if (s->right_obj) {
        lv_obj_set_style_text_color(s->right_obj,
            lv_color_hex(grey ? COL_TEXT_GREY : (focused ? COL_ACCENT : COL_TEXT_VALUE)), 0);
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
    }
}

static void refresh_help_panel(z8ui_page_view_t *view)
{
    if (!view->help_panel || !view->help_lbl) return;
    if (!view->help_visible || view->focus_idx >= view->row_count ||
        view->cached_help[view->focus_idx][0] == '\0') {
        lv_obj_set_hidden(view->help_panel, true);
        return;
    }
    lv_label_set_text(view->help_lbl, view->cached_help[view->focus_idx]);
    lv_obj_set_hidden(view->help_panel, false);
    lv_obj_move_foreground(view->help_panel);
}

static void refresh_counter(z8ui_page_view_t *view)
{
    if (!view->counter_lbl) return;
    char buf[16];
    fmt_counter(buf, view->focus_idx, view->row_count);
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

static void create_row_slot(z8ui_page_view_t *view, uint8_t idx, const z8ui_page_row_t *row)
{
    z8ui_row_slot_t *s = &view->slots[idx];
    destroy_row_slot(s);

    lv_obj_t *r = lv_obj_create(view->list);
    lv_obj_set_width(r, lv_pct(100));
    lv_obj_set_height(r, 46);
    lv_obj_set_style_radius(r, 6, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
    lv_obj_set_style_border_opa(r, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_left(r, 14, 0);
    lv_obj_set_style_pad_right(r, 14, 0);
    lv_obj_set_style_pad_top(r, 0, 0);
    lv_obj_set_style_pad_bottom(r, 0, 0);
    lv_obj_set_scrollable(r, false);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *lbl = lv_label_create(r);
    lv_label_set_text(lbl, row->label);
    lv_obj_set_flex_grow(lbl, 1);

    s->row_obj = r;
    s->label_obj = lbl;
    s->right_obj = NULL;
    s->switch_obj = NULL;
    s->kind = row->kind;
    s->state = row->state;
    s->checked = row->checked;
    s->id = row->id;
    str_copy(s->cached_label, sizeof(s->cached_label), row->label);
    str_copy(s->cached_value, sizeof(s->cached_value), row->value);

    if (row->kind == Z8UI_ROW_TOGGLE) {
        lv_obj_t *sw = lv_switch_create(r);
        lv_obj_set_size(sw, 48, 26);
        lv_obj_set_style_bg_color(sw, lv_color_hex(COL_ACCENT), LV_PART_INDICATOR | LV_STATE_CHECKED);
        s->switch_obj = sw;
    } else if (row->kind == Z8UI_ROW_LINK) {
        lv_obj_t *v = lv_label_create(r);
        lv_label_set_text(v, row->value[0] ? row->value : ">");
        s->right_obj = v;
    } else if (row->kind == Z8UI_ROW_CHOICE || row->kind == Z8UI_ROW_NUMBER ||
               row->kind == Z8UI_ROW_INFO || row->kind == Z8UI_ROW_PICK ||
               row->kind == Z8UI_ROW_ACTION) {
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
    if (!scr) return -1;

    lv_obj_set_style_bg_color(scr, lv_color_hex(COL_BG_SCREEN), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_set_scrollable(scr, false);

    view->root = lv_obj_create(scr);
    lv_obj_set_size(view->root, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(view->root, lv_color_hex(COL_BG_SCREEN), 0);
    lv_obj_set_style_bg_opa(view->root, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(view->root, 0, 0);
    lv_obj_set_style_radius(view->root, 0, 0);
    lv_obj_set_style_pad_all(view->root, 0, 0);
    lv_obj_set_style_pad_row(view->root, 0, 0);
    lv_obj_set_scrollable(view->root, false);
    lv_obj_set_flex_flow(view->root, LV_FLEX_FLOW_COLUMN);

    /* Header bar. */
    view->header = lv_obj_create(view->root);
    lv_obj_set_width(view->header, lv_pct(100));
    lv_obj_set_height(view->header, 44);
    lv_obj_set_style_bg_color(view->header, lv_color_hex(COL_BG_HEADER), 0);
    lv_obj_set_style_bg_opa(view->header, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(view->header, 1, 0);
    lv_obj_set_style_border_side(view->header, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(view->header, lv_color_hex(COL_ACCENT), 0);
    lv_obj_set_style_radius(view->header, 0, 0);
    lv_obj_set_style_pad_left(view->header, 16, 0);
    lv_obj_set_style_pad_right(view->header, 16, 0);
    lv_obj_set_scrollable(view->header, false);
    lv_obj_set_flex_flow(view->header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(view->header, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    view->title_lbl = lv_label_create(view->header);
    lv_obj_set_style_text_color(view->title_lbl, lv_color_hex(COL_ACCENT), 0);
    lv_label_set_text(view->title_lbl, "");

    view->counter_lbl = lv_label_create(view->header);
    lv_obj_set_style_text_color(view->counter_lbl, lv_color_hex(COL_TEXT_VALUE), 0);
    lv_label_set_text(view->counter_lbl, "0/0");

    /* Scrollable list body. */
    view->list = lv_obj_create(view->root);
    lv_obj_set_width(view->list, lv_pct(100));
    lv_obj_set_flex_grow(view->list, 1);
    lv_obj_set_style_bg_opa(view->list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(view->list, 0, 0);
    lv_obj_set_style_radius(view->list, 0, 0);
    lv_obj_set_style_pad_all(view->list, 10, 0);
    lv_obj_set_style_pad_row(view->list, 6, 0);
    lv_obj_set_flex_flow(view->list, LV_FLEX_FLOW_COLUMN);

    /* Help overlay panel (hidden until '?' pressed). */
    view->help_panel = lv_obj_create(scr);
    lv_obj_set_size(view->help_panel, lv_pct(86), lv_pct(55));
    lv_obj_align(view->help_panel, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(view->help_panel, lv_color_hex(COL_BG_HELP), 0);
    lv_obj_set_style_bg_opa(view->help_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(view->help_panel, lv_color_hex(COL_ACCENT), 0);
    lv_obj_set_style_border_width(view->help_panel, 2, 0);
    lv_obj_set_style_radius(view->help_panel, 8, 0);
    lv_obj_set_style_pad_all(view->help_panel, 14, 0);
    lv_obj_set_hidden(view->help_panel, true);

    view->help_lbl = lv_label_create(view->help_panel);
    lv_obj_set_width(view->help_lbl, lv_pct(100));
    lv_obj_set_style_text_color(view->help_lbl, lv_color_hex(COL_TEXT_MAIN), 0);
    lv_label_set_text(view->help_lbl, "");

    view->created = 1u;
    return 0;
}

void z8ui_page_view_deinit(z8ui_page_view_t *view)
{
    if (!view || !view->created || !view->ui) {
        return;
    }
    if (view->ui->initialized) {
        z8ui_port_bind_context(view->ui);
        if (view->help_panel) lv_obj_delete(view->help_panel);
        if (view->root) lv_obj_delete(view->root);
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

    uint8_t new_cnt = model->count;
    if (new_cnt > Z8UI_PAGE_MAX_ROWS) new_cnt = Z8UI_PAGE_MAX_ROWS;

    if (!str_eq(view->cached_title, model->title)) {
        str_copy(view->cached_title, sizeof(view->cached_title), model->title);
        lv_label_set_text(view->title_lbl, view->cached_title);
        ++view->text_updates;
    }

    int page_changed = (view->page_id != model->page_id);
    view->page_id = model->page_id;
    if (page_changed) {
        view->help_visible = 0u;
    }

    /* Remove excess slots if row count shrank. */
    for (uint8_t i = new_cnt; i < view->row_count; ++i) {
        destroy_row_slot(&view->slots[i]);
        view->cached_help[i][0] = '\0';
    }

    /* Create or incrementally update each row slot. */
    for (uint8_t i = 0u; i < new_cnt; ++i) {
        const z8ui_page_row_t *row = &model->rows[i];
        z8ui_row_slot_t *s = &view->slots[i];
        str_copy(view->cached_help[i], sizeof(view->cached_help[i]), row->help);

        if (!s->row_obj || s->kind != row->kind) {
            create_row_slot(view, i, row);
            continue;
        }

        s->id = row->id;
        if (!str_eq(s->cached_label, row->label)) {
            str_copy(s->cached_label, sizeof(s->cached_label), row->label);
            if (s->label_obj) {
                lv_label_set_text(s->label_obj, s->cached_label);
                ++view->text_updates;
            }
        }
        if (!str_eq(s->cached_value, row->value)) {
            str_copy(s->cached_value, sizeof(s->cached_value), row->value);
            if (s->right_obj) {
                const char *txt = (row->kind == Z8UI_ROW_LINK && !s->cached_value[0])
                    ? ">" : s->cached_value;
                lv_label_set_text(s->right_obj, txt);
                ++view->text_updates;
            }
        }
        if (s->state != row->state || s->checked != row->checked) {
            s->state = row->state;
            s->checked = row->checked;
            apply_row_visual_state(view, i);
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
    if (view->row_count > 0u && view->slots[view->focus_idx].row_obj) {
        lv_obj_scroll_to_view(view->slots[view->focus_idx].row_obj, LV_ANIM_OFF);
    }
    refresh_counter(view);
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
    if (view->slots[idx].row_obj) {
        lv_obj_scroll_to_view(view->slots[idx].row_obj, LV_ANIM_OFF);
    }
    refresh_counter(view);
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

    switch (in->kind) {
        case Z8UI_INPUT_UP:
            if (view->row_count > 0u) {
                uint8_t next = (view->focus_idx == 0u)
                    ? (uint8_t)(view->row_count - 1u)
                    : (uint8_t)(view->focus_idx - 1u);
                z8ui_page_view_set_focus(view, next);
            }
            return none;

        case Z8UI_INPUT_DOWN:
            if (view->row_count > 0u) {
                uint8_t next = (uint8_t)((view->focus_idx + 1u) % view->row_count);
                z8ui_page_view_set_focus(view, next);
            }
            return none;

        case Z8UI_INPUT_REAR_DIAL:
        case Z8UI_INPUT_FRONT_DIAL:
            if (view->row_count > 0u && in->steps != 0) {
                int32_t cur = (int32_t)view->focus_idx + (int32_t)in->steps;
                int32_t cnt = (int32_t)view->row_count;
                cur %= cnt;
                if (cur < 0) cur += cnt;
                z8ui_page_view_set_focus(view, (uint8_t)cur);
            }
            return none;

        case Z8UI_INPUT_HELP:
            view->help_visible = view->help_visible ? 0u : 1u;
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
