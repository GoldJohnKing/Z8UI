/**
 * @file z8ui_z8ext_bridge.c
 * z8-extended Z8UiPage <-> LVGL bridge (zero .data/.bss, pure integer).
 */
#include "z8ui_z8ext_bridge.h"

size_t z8ui_utf16_to_utf8(char *dst, size_t dst_cap, const uint16_t *src)
{
    if (!dst || dst_cap == 0u) return 0u;
    size_t n = 0u;
    if (src) {
        while (*src) {
            uint32_t cp = *src++;
            if (cp < 0x80u) {
                if (n + 1u >= dst_cap) break;
                dst[n++] = (char)cp;
            } else if (cp < 0x800u) {
                if (n + 2u >= dst_cap) break;
                dst[n++] = (char)(0xC0u | (cp >> 6));
                dst[n++] = (char)(0x80u | (cp & 0x3Fu));
            } else {
                if (n + 3u >= dst_cap) break;
                dst[n++] = (char)(0xE0u | (cp >> 12));
                dst[n++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
                dst[n++] = (char)(0x80u | (cp & 0x3Fu));
            }
        }
    }
    dst[n] = '\0';
    return n;
}

static const char *default_page_title(uint32_t view_id)
{
    switch (view_id) {
        case VIEW_ROOT:        return "Z8 Extensions";
        case VIEW_LIVE:        return "Live Photo";
        case VIEW_FILMSIM:     return "Film Sim / HDF";
        case VIEW_LUT:         return "3D LUT Grading";
        case VIEW_C64:         return "C64 Slots";
        case VIEW_DIAG:        return "Diagnostics & Reset";
        case VIEW_SQ:          return "Slow & Quick (S&Q)";
        case VIEW_FACEPRIO:    return "Face Priority";
        case VIEW_FACE_LIST:   return "VIP Face List";
        case VIEW_FACE_DETAIL: return "VIP Face Detail";
        case VIEW_AF_OPT:      return "AF Strategy";
        case VIEW_AF_MORE:     return "AF More Options";
        case VIEW_PHOTO_SOURCE:return "Photo Source";
        case VIEW_C64_DEL:     return "Delete C64 Slot";
        case VIEW_LIVE_FORMAT: return "Live Photo Format";
        default:               return "Z8 Settings";
    }
}

/* Split formatted "Label: Value" or separate label & value fields cleanly. */
static void format_row_label_and_value(const Z8UiRow *row, const ExtSnapshot *snap,
                                       uint32_t lang, z8ui_page_row_t *out)
{
    Z8UiLine full;
    z8ui_begin(&full, lang);
    z8ui_format(row, snap, &full);

    if (row->kind == Z8UI_KIND_TOGGLE) {
        /* For LVGL toggle rows, lv_switch displays On/Off visually, so keep
         * clean label text without trailing ": On" / ": Off". */
        z8ui_utf16_to_utf8(out->label, sizeof(out->label), z8ui_pick(row->label, lang));
        out->value[0] = '\0';
        return;
    }

    if (row->kind == Z8UI_KIND_PICK || row->kind == Z8UI_KIND_BACK ||
        row->kind == Z8UI_KIND_ACTION || (!row->value && !row->size)) {
        z8ui_utf16_to_utf8(out->label, sizeof(out->label), full.buf);
        out->value[0] = '\0';
        return;
    }

    /* Split on the first ": " separator (produced by z8ui_format). */
    z8ui_utf16_to_utf8(out->label, sizeof(out->label), z8ui_pick(row->label, lang));
    uint32_t sep = 0u;
    while (sep + 1u < full.len && !(full.buf[sep] == ':' && full.buf[sep + 1u] == ' ')) {
        ++sep;
    }
    if (sep + 2u <= full.len && full.buf[sep] == ':' && full.buf[sep + 1u] == ' ') {
        z8ui_utf16_to_utf8(out->value, sizeof(out->value), full.buf + sep + 2u);
    } else {
        out->value[0] = '\0';
    }
}

int z8ui_build_page_model(z8ui_page_model_t *out,
                          uint16_t page_id,
                          const char *title_utf8,
                          const Z8UiPage *page,
                          const ExtSnapshot *snap,
                          uint32_t lang,
                          uint8_t shown_out[EXT_CHILD_ROWS])
{
    if (!out || !page || !snap) return -1;

    uint8_t *raw = (uint8_t *)out;
    for (size_t i = 0; i < sizeof(*out); ++i) raw[i] = 0u;

    out->page_id = page_id;
    const char *t = title_utf8 ? title_utf8 : default_page_title(page_id);
    size_t ti = 0u;
    while (ti + 1u < sizeof(out->title) && t[ti]) {
        out->title[ti] = t[ti];
        ++ti;
    }
    out->title[ti] = '\0';

    uint8_t local_shown[EXT_CHILD_ROWS];
    uint32_t n = z8ui_layout(page, snap, local_shown);
    if (n > Z8UI_PAGE_MAX_ROWS) n = Z8UI_PAGE_MAX_ROWS;
    out->count = (uint8_t)n;

    for (uint32_t i = 0u; i < n; ++i) {
        uint8_t row_idx = local_shown[i];
        if (shown_out) shown_out[i] = row_idx;
        const Z8UiRow *r = &page->rows[row_idx];
        z8ui_page_row_t *dst = &out->rows[i];

        dst->id = (uint16_t)(row_idx + 1u);
        dst->kind = r->kind;
        dst->state = (z8ui_state(r, snap) == Z8UI_GREY) ? Z8UI_ROW_GREY : Z8UI_ROW_SHOW;
        dst->checked = (uint8_t)(z8ui_checked(r, snap) ? 1u : 0u);
        format_row_label_and_value(r, snap, lang, dst);
        if (r->help) {
            z8ui_utf16_to_utf8(dst->help, sizeof(dst->help), z8ui_pick(r->help, lang));
        }
    }
    return 0;
}

int z8ui_menu_controller_init(z8ui_menu_controller_t *ctrl,
                              z8ui_context_t *ui,
                              uint32_t initial_page,
                              uint32_t lang,
                              void (*read_snapshot)(void *user_data, ExtSnapshot *out),
                              void *user_data)
{
    if (!ctrl || !ui || !read_snapshot) return -1;
    uint8_t *raw = (uint8_t *)ctrl;
    for (size_t i = 0; i < sizeof(*ctrl); ++i) raw[i] = 0u;

    if (z8ui_page_view_init(&ctrl->view, ui) != 0) {
        return -1;
    }
    ctrl->read_snapshot = read_snapshot;
    ctrl->user_data = user_data;
    ctrl->current_page = initial_page;
    ctrl->lang = lang;
    return z8ui_menu_controller_sync(ctrl);
}

void z8ui_menu_controller_deinit(z8ui_menu_controller_t *ctrl)
{
    if (!ctrl) return;
    z8ui_page_view_deinit(&ctrl->view);
}

int z8ui_menu_controller_sync(z8ui_menu_controller_t *ctrl)
{
    if (!ctrl || !ctrl->read_snapshot) return -1;

    ExtSnapshot snap;
    uint8_t *sraw = (uint8_t *)&snap;
    for (size_t i = 0; i < sizeof(snap); ++i) sraw[i] = 0u;
    ctrl->read_snapshot(ctrl->user_data, &snap);

    if (snap.safe_bypass) {
        ctrl->bypass_active = 1u;
        return 1;
    }
    ctrl->bypass_active = 0u;

    const Z8UiPage *page = z8ui_page(ctrl->current_page);
    if (!page) {
        return -1;
    }

    z8ui_page_model_t model;
    if (z8ui_build_page_model(&model, (uint16_t)ctrl->current_page, NULL,
                              page, &snap, ctrl->lang, ctrl->shown) != 0) {
        return -1;
    }
    z8ui_page_view_sync(&ctrl->view, &model);
    if (ctrl->current_page < Z8UI_VIEW_COUNT &&
        ctrl->focus_memory[ctrl->current_page] < ctrl->view.row_count) {
        z8ui_page_view_set_focus(&ctrl->view, ctrl->focus_memory[ctrl->current_page]);
    }
    return 0;
}

int z8ui_menu_controller_input(z8ui_menu_controller_t *ctrl,
                               const z8ui_page_input_t *in)
{
    if (!ctrl || !in || ctrl->exited || ctrl->bypass_active) {
        return 1;
    }

    const Z8UiPage *page = z8ui_page(ctrl->current_page);
    if (!page) return -1;

    z8ui_page_action_t act = z8ui_page_view_handle_input(&ctrl->view, in);
    if (ctrl->current_page < Z8UI_VIEW_COUNT) {
        ctrl->focus_memory[ctrl->current_page] = ctrl->view.focus_idx;
    }

    if (act.kind == Z8UI_ACTION_NONE) {
        return 0;
    }

    if (act.kind == Z8UI_ACTION_BACK) {
        if (ctrl->current_page == VIEW_ROOT || page->parent == ctrl->current_page) {
            ctrl->exited = 1u;
            return 1;
        }
        ctrl->current_page = page->parent;
        return z8ui_menu_controller_sync(ctrl);
    }

    if (act.kind == Z8UI_ACTION_ACTIVATE && act.row_index < ctrl->view.row_count) {
        uint8_t table_idx = ctrl->shown[act.row_index];
        if (table_idx >= page->count) return 0;

        ExtSnapshot snap;
        uint8_t *sraw = (uint8_t *)&snap;
        for (size_t i = 0; i < sizeof(snap); ++i) sraw[i] = 0u;
        ctrl->read_snapshot(ctrl->user_data, &snap);
        if (snap.safe_bypass) {
            ctrl->bypass_active = 1u;
            return 1;
        }

        uint32_t res = z8ui_press(&page->rows[table_idx], &snap);
        if (res == Z8UI_LEAVE) {
            if (ctrl->current_page == VIEW_ROOT || page->parent == ctrl->current_page) {
                ctrl->exited = 1u;
                return 1;
            }
            ctrl->current_page = page->parent;
        } else if (res < Z8UI_STAY && z8ui_page(res) != NULL) {
            ctrl->current_page = res;
        }
        return z8ui_menu_controller_sync(ctrl);
    }

    return 0;
}

#if defined(Z8_UI_DIRECT_PAINT) && Z8_UI_DIRECT_PAINT
z8ui_page_input_t z8ui_input_from_zp_event(ZpEvent ev)
{
    z8ui_page_input_t out = { Z8UI_INPUT_NONE, ev.x, ev.y, ev.steps };
    switch (ev.kind) {
        case ZP_UP:         out.kind = Z8UI_INPUT_UP; break;
        case ZP_DOWN:       out.kind = Z8UI_INPUT_DOWN; break;
        case ZP_LEFT:       out.kind = Z8UI_INPUT_LEFT; break;
        case ZP_RIGHT:      out.kind = Z8UI_INPUT_RIGHT; break;
        case ZP_OK:         out.kind = Z8UI_INPUT_OK; break;
        case ZP_CANCEL:     out.kind = Z8UI_INPUT_BACK; break;
        case ZP_REAR_DIAL:  out.kind = Z8UI_INPUT_REAR_DIAL; break;
        case ZP_FRONT_DIAL: out.kind = Z8UI_INPUT_FRONT_DIAL; break;
        case ZP_TAP:        out.kind = Z8UI_INPUT_TOUCH_TAP; break;
        default: break;
    }
    return out;
}
#endif
