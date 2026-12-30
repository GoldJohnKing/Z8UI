/**
 * @file z8ui_face_lvgl.c
 * Portable LVGL 9 Face Management, Enrollment Guidance & Confirmation Scenes
 * (zero .data/.bss, pure integer, Nikon Z8 dark aesthetic).
 */
#include "z8ui_face_lvgl.h"

#define NK_BG_BLACK      0x000000u
#define NK_BG_HEADER     0x2B2B2Bu
#define NK_BG_CARD       0x222222u
#define NK_BG_CARD_EMPTY 0x1A1A1Au
#define NK_BG_FOOTER     0x181818u
#define NK_BG_MODAL      0x1E1E1Eu
#define NK_ACCENT_ORANGE 0xAF4A04u
#define NK_YELLOW        0xFBD624u
#define NK_GREEN         0x28EC70u
#define NK_SKY_BLUE      0x00B4FFu
#define NK_ALERT_RED     0xFF5252u
#define NK_TEXT_WHITE    0xFFFFFFu
#define NK_TEXT_BLACK    0x111111u
#define NK_TEXT_DIM      0xB0B0B0u
#define NK_TEXT_GREY     0x787878u
#define NK_BORDER_DIM    0x4A4A4Au

static inline const lv_font_t *pick_f(const lv_font_t *f)
{
    return f ? f : LV_FONT_DEFAULT;
}

static void zero_bytes(void *p, size_t n)
{
    uint8_t *b = (uint8_t *)p;
    for (size_t i = 0u; i < n; ++i) b[i] = 0u;
}

static void init_rgb565_dsc(lv_image_dsc_t *dsc, const uint16_t *px,
                            uint16_t w, uint16_t h, uint16_t gen)
{
    zero_bytes(dsc, sizeof(*dsc));
    dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc->header.cf = LV_COLOR_FORMAT_RGB565;
    dsc->header.w = w;
    dsc->header.h = h;
    dsc->header.stride = (uint32_t)w * 2u;
    dsc->header.reserved_2 = gen;
    dsc->data_size = (uint32_t)w * (uint32_t)h * 2u;
    dsc->data = (const uint8_t *)px;
}

static lv_obj_t *make_box(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h,
                          uint32_t bg_hex, lv_opa_t bg_opa, int32_t radius)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(bg_hex), 0);
    lv_obj_set_style_bg_opa(o, bg_opa, 0);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_set_scrollable(o, false);
    return o;
}

static lv_obj_t *make_label(lv_obj_t *parent, const lv_font_t *font,
                            uint32_t col_hex, const char *txt)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, pick_f(font), 0);
    lv_obj_set_style_text_color(l, lv_color_hex(col_hex), 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
    lv_label_set_text(l, txt ? txt : "");
    return l;
}

static void add_header_footer(z8ui_face_view_t *v, lv_obj_t *root,
                              int32_t W, int32_t H, int32_t hdr_h, int32_t ftr_h,
                              const char *title, const char *right_badge,
                              const char *footer)
{
    lv_obj_t *hdr = make_box(root, 0, 0, W, hdr_h, NK_BG_HEADER, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(hdr, 2, 0);
    lv_obj_set_style_border_side(hdr, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(hdr, lv_color_hex(NK_BG_BLACK), 0);
    (void)make_box(hdr, 0, 0, 7, hdr_h - 2, NK_ACCENT_ORANGE, LV_OPA_COVER, 0);

    lv_obj_t *tl = make_label(hdr, v->font_title, NK_TEXT_WHITE, title);
    lv_obj_set_pos(tl, 16, (hdr_h - 28) / 2);
    lv_obj_set_width(tl, W - 110);

    if (right_badge && right_badge[0]) {
        lv_obj_t *rb = make_label(hdr, v->font_small, NK_YELLOW, right_badge);
        lv_obj_align(rb, LV_ALIGN_RIGHT_MID, -14, 0);
    }

    if (ftr_h > 0) {
        lv_obj_t *ftr = make_box(root, 0, H - ftr_h, W, ftr_h, NK_BG_FOOTER, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(ftr, 2, 0);
        lv_obj_set_style_border_side(ftr, LV_BORDER_SIDE_TOP, 0);
        lv_obj_set_style_border_color(ftr, lv_color_hex(NK_BG_BLACK), 0);
        lv_obj_t *fl = make_label(ftr, v->font_small, NK_TEXT_DIM, footer);
        lv_obj_set_width(fl, W - 24);
        lv_obj_align(fl, LV_ALIGN_LEFT_MID, 12, 0);
    }
}

static void fmt_u32(char *dst, size_t cap, uint32_t val)
{
    char tmp[12];
    uint32_t n = 0u;
    do { tmp[n++] = (char)('0' + (val % 10u)); val /= 10u; } while (val);
    size_t i = 0u;
    while (n > 0u && i + 1u < cap) dst[i++] = tmp[--n];
    if (cap > 0u) dst[i] = '\0';
}

/* ---- Scene 1: 2x4 Avatar Grid / Actions / Source Pick / Delete Confirm ---- */
static void build_grid_scene(z8ui_face_view_t *v, const z8ui_face_grid_model_t *m,
                             int32_t W, int32_t H)
{
    const int32_t hdr_h = 44;
    const int32_t ftr_h = 34;
    uint32_t occ = 0u;
    for (uint32_t i = 0u; i < Z8UI_FACE_SLOTS; ++i) {
        if (m->slots[i].valid) ++occ;
    }
    char cnt_buf[12];
    cnt_buf[0] = (char)('0' + (occ & 15u));
    cnt_buf[1] = '/'; cnt_buf[2] = '8'; cnt_buf[3] = '\0';

    add_header_footer(v, v->root, W, H, hdr_h, ftr_h, m->title, cnt_buf, m->footer_hint);

    int sub_page = (m->mode == Z8UI_GRID_MODE_ACTIONS ||
                    m->mode == Z8UI_GRID_MODE_SOURCE_PICK ||
                    (m->mode == Z8UI_GRID_MODE_DEL_CONFIRM && m->del_from_act));

    if (!sub_page) {
        /* 2x4 Avatar Grid */
        const int32_t pad_x = 12, pad_y = 8, gap_x = 8, gap_y = 8;
        int32_t body_h = H - hdr_h - ftr_h;
        int32_t cw = (W - pad_x * 2 - gap_x * 3) / 4;
        int32_t ch = (body_h - pad_y * 2 - gap_y) / 2;

        for (uint32_t i = 0u; i < Z8UI_FACE_SLOTS; ++i) {
            const z8ui_face_grid_slot_t *sl = &m->slots[i];
            int32_t col = (int32_t)(i & 3u);
            int32_t row = (int32_t)(i >> 2u);
            int32_t cx = pad_x + col * (cw + gap_x);
            int32_t cy = hdr_h + pad_y + row * (ch + gap_y);
            int foc = ((uint32_t)m->cursor == i);

            lv_obj_t *card = make_box(v->root, cx, cy, cw, ch,
                                      sl->valid ? NK_BG_CARD : NK_BG_CARD_EMPTY,
                                      LV_OPA_COVER, 6);
            lv_obj_set_style_border_width(card, foc ? 3 : 1, 0);
            lv_obj_set_style_border_color(card,
                lv_color_hex(foc ? NK_YELLOW : (sl->is_active_vip ? NK_SKY_BLUE : NK_BORDER_DIM)), 0);

            char idx_s[4] = { '#', (char)('1' + i), '\0', '\0' };
            lv_obj_t *badge = make_box(card, 4, 4, 28, 20,
                                       foc ? NK_YELLOW : NK_BG_HEADER, LV_OPA_COVER, 4);
            lv_obj_t *bl = make_label(badge, v->font_small,
                                      foc ? NK_TEXT_BLACK : NK_TEXT_WHITE, idx_s);
            lv_obj_center(bl);

            if (sl->valid && sl->thumb_rgb565) {
                init_rgb565_dsc(&v->img_dscs[i], sl->thumb_rgb565, 64u, 64u, sl->thumb_gen);
                int32_t ts = (ch >= 124) ? 76 : 64;
                lv_obj_t *im = lv_image_create(card);
                lv_image_set_src(im, &v->img_dscs[i]);
                lv_obj_set_size(im, ts, ts);
                lv_obj_set_pos(im, (cw - ts) / 2, 16);
                if (!sl->enabled) {
                    lv_obj_set_style_image_recolor_opa(im, LV_OPA_50, 0);
                }
            } else {
                lv_obj_t *plus = make_label(card, v->font_title,
                                            foc ? NK_YELLOW : NK_TEXT_GREY, sl->valid ? "VIP" : "+");
                lv_obj_align(plus, LV_ALIGN_CENTER, 0, -10);
            }

            lv_obj_t *nm = make_label(card, v->font_small,
                                      foc ? NK_YELLOW : (sl->valid && sl->enabled ? NK_TEXT_WHITE : NK_TEXT_GREY),
                                      sl->label);
            lv_obj_set_width(nm, cw - 10);
            lv_obj_set_style_text_align(nm, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_align(nm, LV_ALIGN_BOTTOM_MID, 0, -6);
        }
    } else {
        /* Left person card + Right action / source list */
        uint32_t idx = (m->cursor < Z8UI_FACE_SLOTS) ? m->cursor : 0u;
        const z8ui_face_grid_slot_t *sl = &m->slots[idx];
        int32_t body_y = hdr_h + 12;
        int32_t body_h = H - hdr_h - ftr_h - 24;
        int32_t left_w = 186;

        lv_obj_t *lp = make_box(v->root, 14, body_y, left_w, body_h, NK_BG_CARD, LV_OPA_COVER, 6);
        lv_obj_set_style_border_width(lp, 1, 0);
        lv_obj_set_style_border_color(lp, lv_color_hex(NK_BORDER_DIM), 0);

        if (sl->valid && sl->thumb_rgb565) {
            init_rgb565_dsc(&v->img_dscs[0], sl->thumb_rgb565, 64u, 64u, sl->thumb_gen);
            lv_obj_t *im = lv_image_create(lp);
            lv_image_set_src(im, &v->img_dscs[0]);
            lv_obj_set_size(im, 128, 128);
            lv_obj_set_pos(im, (left_w - 128) / 2, 18);
            if (!sl->enabled) lv_obj_set_style_image_recolor_opa(im, LV_OPA_50, 0);
        } else {
            lv_obj_t *pl = make_label(lp, v->font_title, NK_YELLOW, "+");
            lv_obj_align(pl, LV_ALIGN_TOP_MID, 0, 62);
        }
        lv_obj_t *nl = make_label(lp, v->font_body, NK_TEXT_WHITE, sl->label);
        lv_obj_set_width(nl, left_w - 16);
        lv_obj_set_style_text_align(nl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(nl, LV_ALIGN_BOTTOM_MID, 0, -28);

        int is_src = (m->mode == Z8UI_GRID_MODE_SOURCE_PICK);
        uint32_t n_opts = is_src ? 2u : 4u;
        uint32_t sel = is_src ? m->source_cursor : m->action_cursor;
        int32_t rx = 14 + left_w + 14;
        int32_t rw = W - rx - 14;
        int32_t rh = 52;
        for (uint32_t i = 0u; i < n_opts; ++i) {
            int foc = (i == sel);
            lv_obj_t *row = make_box(v->root, rx, body_y + (int32_t)i * (rh + 8), rw, rh,
                                     foc ? NK_YELLOW : NK_BG_CARD, LV_OPA_COVER, 4);
            const char *txt = is_src ? m->source_labels[i] : m->action_labels[i];
            lv_obj_t *rl = make_label(row, v->font_body,
                                      foc ? NK_TEXT_BLACK : NK_TEXT_WHITE, txt);
            lv_obj_set_width(rl, rw - 24);
            lv_obj_align(rl, LV_ALIGN_LEFT_MID, 14, 0);
        }
    }

    if (m->toast[0]) {
        lv_obj_t *pill = make_box(v->root, (W - 280) / 2, H - ftr_h - 40, 280, 32,
                                  NK_YELLOW, LV_OPA_COVER, 6);
        lv_obj_t *tl = make_label(pill, v->font_small, NK_TEXT_BLACK, m->toast);
        lv_obj_center(tl);
    }

    if (m->mode == Z8UI_GRID_MODE_DEL_CONFIRM) {
        (void)make_box(v->root, 0, 0, W, H, NK_BG_BLACK, LV_OPA_60, 0);
        int32_t mw = W - 120, mh = 160;
        lv_obj_t *dlg = make_box(v->root, (W - mw) / 2, (H - mh) / 2, mw, mh,
                                 NK_BG_MODAL, LV_OPA_COVER, 6);
        lv_obj_set_style_border_width(dlg, 2, 0);
        lv_obj_set_style_border_color(dlg, lv_color_hex(NK_YELLOW), 0);
        lv_obj_t *dt = make_label(dlg, v->font_body, NK_YELLOW, m->del_title);
        lv_obj_align(dt, LV_ALIGN_TOP_MID, 0, 20);
        lv_obj_t *db = make_label(dlg, v->font_body, NK_TEXT_WHITE, m->del_body);
        lv_obj_set_width(db, mw - 32);
        lv_obj_set_style_text_align(db, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(db, LV_ALIGN_CENTER, 0, 14);
    }
}

/* ---- Scene 2: Sample Inspector Wall (600x380) ---- */
static void build_insp_scene(z8ui_face_view_t *v, const z8ui_face_insp_model_t *m,
                             int32_t W, int32_t H)
{
    const int32_t hdr_h = 44;
    const int32_t ftr_h = 34;
    add_header_footer(v, v->root, W, H, hdr_h, ftr_h, m->title, "", m->footer_hint);

    /* Left: 2x4 sample thumbnails */
    int32_t gx = 12, gy = hdr_h + 10;
    int32_t tw = 82, th = 128, gap = 8;
    for (uint32_t i = 0u; i < Z8UI_FACE_SLOTS; ++i) {
        const z8ui_face_sample_t *sp = &m->samples[i];
        int32_t col = (int32_t)(i & 3u);
        int32_t row = (int32_t)(i >> 2u);
        int foc = (i == (uint32_t)m->sel_sample);

        lv_obj_t *tile = make_box(v->root, gx + col * (tw + gap), gy + row * (th + gap),
                                  tw, th, sp->valid ? NK_BG_CARD : NK_BG_CARD_EMPTY,
                                  LV_OPA_COVER, 4);
        lv_obj_set_style_border_width(tile, foc ? 3 : 1, 0);
        lv_obj_set_style_border_color(tile,
            lv_color_hex(foc ? NK_YELLOW : (sp->is_adaptive ? NK_SKY_BLUE : NK_BORDER_DIM)), 0);

        if (sp->valid && sp->thumb_rgb565) {
            init_rgb565_dsc(&v->img_dscs[i], sp->thumb_rgb565, 64u, 64u, sp->thumb_gen);
            lv_obj_t *im = lv_image_create(tile);
            lv_image_set_src(im, &v->img_dscs[i]);
            lv_obj_set_size(im, 64, 64);
            lv_obj_set_pos(im, (tw - 64) / 2, 10);
        } else {
            lv_obj_t *el = make_label(tile, v->font_small, NK_TEXT_GREY, "-");
            lv_obj_align(el, LV_ALIGN_CENTER, 0, -10);
        }

        lv_obj_t *tg = make_label(tile, v->font_small,
                                  foc ? NK_YELLOW : NK_TEXT_DIM, sp->tag);
        lv_obj_set_width(tg, tw - 6);
        lv_obj_set_style_text_align(tg, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(tg, LV_ALIGN_BOTTOM_MID, 0, -6);
    }

    /* Right: 128x128 2x GPU-scaled preview + quality metadata */
    int32_t rx = gx + 4 * (tw + gap) + 6;
    int32_t rw = W - rx - 12;
    int32_t rh = H - hdr_h - ftr_h - 20;
    lv_obj_t *rp = make_box(v->root, rx, gy, rw, rh, NK_BG_CARD, LV_OPA_COVER, 6);
    lv_obj_set_style_border_width(rp, 1, 0);
    lv_obj_set_style_border_color(rp, lv_color_hex(NK_BORDER_DIM), 0);

    uint32_t sel = (m->sel_sample < Z8UI_FACE_SLOTS) ? m->sel_sample : 0u;
    const z8ui_face_sample_t *cur = &m->samples[sel];
    if (cur->valid && cur->thumb_rgb565) {
        lv_obj_t *big = lv_image_create(rp);
        lv_image_set_src(big, &v->img_dscs[sel]);
        lv_obj_set_size(big, 128, 128);
        lv_obj_set_pos(big, (rw - 128) / 2, 12);
    }
    lv_obj_t *m1 = make_label(rp, v->font_small, NK_TEXT_WHITE, m->meta_line1);
    lv_obj_set_pos(m1, 10, 150);
    lv_obj_set_width(m1, rw - 20);
    lv_obj_t *m2 = make_label(rp, v->font_small, NK_TEXT_DIM, m->meta_line2);
    lv_obj_set_pos(m2, 10, 178);
    lv_obj_set_width(m2, rw - 20);

    if (m->warn_text[0]) {
        lv_obj_t *wb = make_box(rp, 8, rh - 52, rw - 16, 42,
                                m->del_err ? NK_ALERT_RED : NK_YELLOW, LV_OPA_COVER, 4);
        lv_obj_t *wl = make_label(wb, v->font_small,
                                  m->del_err ? NK_TEXT_WHITE : NK_TEXT_BLACK, m->warn_text);
        lv_obj_center(wl);
    }
}

/* ---- Scene 3: Direct / Album Confirm Dialog ---- */
static void build_confirm_scene(z8ui_face_view_t *v, const z8ui_face_confirm_model_t *m,
                                int32_t W, int32_t H)
{
    const int32_t hdr_h = 54;
    const int32_t ftr_h = 42;
    add_header_footer(v, v->root, W, H, hdr_h, ftr_h, m->title, "", m->footer_hint);

    uint32_t bd_col = (m->phase == 3u) ? NK_GREEN :
                      (m->phase == 4u) ? NK_ALERT_RED : NK_YELLOW;
    int32_t ps = (H >= 420) ? 168 : 136;
    lv_obj_t *pf = make_box(v->root, (W - ps - 8) / 2, hdr_h + 22, ps + 8, ps + 8,
                            NK_BG_CARD, LV_OPA_COVER, 8);
    lv_obj_set_style_border_width(pf, 3, 0);
    lv_obj_set_style_border_color(pf, lv_color_hex(bd_col), 0);

    if (m->portrait_rgb565 && m->portrait_w > 0u && m->portrait_h > 0u) {
        init_rgb565_dsc(&v->img_dscs[0], m->portrait_rgb565,
                        m->portrait_w, m->portrait_h, m->portrait_gen);
        lv_obj_t *im = lv_image_create(pf);
        lv_image_set_src(im, &v->img_dscs[0]);
        lv_obj_set_size(im, ps, ps);
        lv_obj_center(im);
    }

    int32_t text_y = hdr_h + 22 + ps + 22;
    lv_obj_t *hl = make_label(v->root, v->font_title,
                              (m->phase == 4u) ? NK_ALERT_RED :
                              (m->phase == 3u) ? NK_GREEN : NK_TEXT_WHITE,
                              m->headline);
    lv_obj_set_width(hl, W - 48);
    lv_obj_set_style_text_align(hl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(hl, 24, text_y);

    if (m->subline[0]) {
        lv_obj_t *sl = make_label(v->root, v->font_small, NK_TEXT_DIM, m->subline);
        lv_obj_set_width(sl, W - 48);
        lv_obj_set_style_text_align(sl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(sl, 24, text_y + 34);
    }

    if (m->show_btns == 2u) {
        int32_t bw = 200, bh = 44;
        int32_t by = H - ftr_h - bh - 18;
        lv_obj_t *b_ok = make_box(v->root, (W - bw) / 2, by, bw, bh,
                                  NK_YELLOW, LV_OPA_COVER, 6);
        lv_obj_t *ol = make_label(b_ok, v->font_body, NK_TEXT_BLACK, m->btn_ok);
        lv_obj_center(ol);
    } else if (m->show_btns) {
        int32_t bw = 180, bh = 44, gap = 28;
        int32_t bx0 = (W - bw * 2 - gap) / 2;
        int32_t by = H - ftr_h - bh - 18;
        int ok_foc = (m->focus_btn != 0u);

        lv_obj_t *b_cancel = make_box(v->root, bx0, by, bw, bh,
                                      !ok_foc ? NK_YELLOW : NK_BG_CARD, LV_OPA_COVER, 6);
        lv_obj_t *cl = make_label(b_cancel, v->font_body,
                                  !ok_foc ? NK_TEXT_BLACK : NK_TEXT_WHITE, m->btn_cancel);
        lv_obj_center(cl);

        lv_obj_t *b_ok = make_box(v->root, bx0 + bw + gap, by, bw, bh,
                                  ok_foc ? NK_YELLOW : NK_BG_CARD, LV_OPA_COVER, 6);
        lv_obj_t *ol = make_label(b_ok, v->font_body,
                                  ok_foc ? NK_TEXT_BLACK : NK_TEXT_WHITE, m->btn_ok);
        lv_obj_center(ol);
    }
}

/* ---- Scene 4: Transparent LiveView Photo-Capture Framing Guide ---- */
static void build_guide_scene(z8ui_face_view_t *v, const z8ui_face_guide_model_t *m,
                              int32_t W, int32_t H)
{
    const int32_t hdr_h = 54;
    const int32_t ftr_h = 46;
    int32_t side = ((W < H ? W : H) / 2) & ~1;
    int32_t bx = (W - side) / 2;
    int32_t by = (H - side) / 2;
    uint32_t col = m->ready ? NK_GREEN : NK_TEXT_WHITE;

    /* 4 translucent scrim strips leaving center square 100% transparent for LiveView. */
    if (by > hdr_h) {
        (void)make_box(v->root, 0, hdr_h, W, by - hdr_h, NK_BG_BLACK, 96u, 0);
    }
    if (by + side < H - ftr_h) {
        (void)make_box(v->root, 0, by + side, W, (H - ftr_h) - (by + side), NK_BG_BLACK, 96u, 0);
    }
    if (bx > 0) {
        (void)make_box(v->root, 0, by, bx, side, NK_BG_BLACK, 96u, 0);
        (void)make_box(v->root, bx + side, by, W - (bx + side), side, NK_BG_BLACK, 96u, 0);
    }

    /* 4 L-bracket corners drawn with 1x1 solid cached texture (0 texture upload per frame). */
    int32_t arm = side / 4;
    int32_t t = 4;
    (void)make_box(v->root, bx, by, arm, t, col, LV_OPA_COVER, 0);
    (void)make_box(v->root, bx, by, t, arm, col, LV_OPA_COVER, 0);
    (void)make_box(v->root, bx + side - arm, by, arm, t, col, LV_OPA_COVER, 0);
    (void)make_box(v->root, bx + side - t, by, t, arm, col, LV_OPA_COVER, 0);
    (void)make_box(v->root, bx, by + side - t, arm, t, col, LV_OPA_COVER, 0);
    (void)make_box(v->root, bx, by + side - arm, t, arm, col, LV_OPA_COVER, 0);
    (void)make_box(v->root, bx + side - arm, by + side - t, arm, t, col, LV_OPA_COVER, 0);
    (void)make_box(v->root, bx + side - t, by + side - arm, t, arm, col, LV_OPA_COVER, 0);

    add_header_footer(v, v->root, W, H, hdr_h, ftr_h, m->title, "", m->footer_hint);

    if (m->hint[0]) {
        int32_t pw = (W > 460) ? 420 : (W - 32);
        int32_t ph = 38;
        int32_t py = by + side + ((H - ftr_h - (by + side)) - ph) / 2;
        lv_obj_t *pill = make_box(v->root, (W - pw) / 2, py, pw, ph, NK_BG_BLACK, 218u, 8);
        lv_obj_t *hl = make_label(pill, v->font_body, m->ready ? NK_GREEN : NK_TEXT_WHITE, m->hint);
        lv_obj_set_width(hl, pw - 20);
        lv_obj_set_style_text_align(hl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(hl);
    }
}

/* ---- Scene 5: 384x96 Multi-Angle LiveView Enrollment Guidance Card ---- */
static void build_hud_scene(z8ui_face_view_t *v, const z8ui_face_hud_model_t *m,
                            int32_t W, int32_t H)
{
    uint32_t bd_col = (m->accent_mode == 1u) ? NK_GREEN :
                      (m->accent_mode == 2u) ? NK_ALERT_RED :
                      (m->accent_mode == 3u) ? NK_BORDER_DIM : NK_YELLOW;
    lv_obj_t *card = make_box(v->root, 0, 0, W, H, NK_BG_MODAL, 228u, 8);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(bd_col), 0);

    int32_t tx = 14;
    if (m->thumb_rgb565) {
        init_rgb565_dsc(&v->img_dscs[0], m->thumb_rgb565, 64u, 64u, m->thumb_gen);
        lv_obj_t *im = lv_image_create(card);
        lv_image_set_src(im, &v->img_dscs[0]);
        lv_obj_set_size(im, 64, 64);
        lv_obj_set_pos(im, 12, (H - 64) / 2);
        tx = 88;
    }

    int32_t tw = W - tx - 14;
    /* Step indicator dots at top-right */
    uint32_t nsteps = (m->total_steps >= 1u && m->total_steps <= 4u) ? m->total_steps : 3u;
    for (uint32_t s = 0u; s < nsteps; ++s) {
        uint32_t dc = (s < m->steps_done) ? NK_GREEN :
                      (s == m->step_idx) ? NK_YELLOW : NK_BORDER_DIM;
        int32_t dx = W - 14 - (int32_t)(nsteps - s) * 18;
        (void)make_box(card, dx, 12, 12, 12, dc, LV_OPA_COVER, LV_RADIUS_CIRCLE);
    }

    lv_obj_t *hl = make_label(card, v->font_body,
                              (m->accent_mode == 1u) ? NK_GREEN :
                              (m->accent_mode == 2u) ? NK_YELLOW : NK_TEXT_WHITE,
                              m->headline);
    lv_obj_set_pos(hl, tx, 10);
    lv_obj_set_width(hl, tw - (int32_t)nsteps * 18 - 6);

    lv_obj_t *sl = make_label(card, v->font_small, NK_TEXT_DIM, m->subline);
    lv_obj_set_pos(sl, tx, 42);
    lv_obj_set_width(sl, tw);

    /* Stability progress bar (1x1 solid texture, 0 texture uploads per frame). */
    int32_t bar_w = tw;
    int32_t bar_y = H - 16;
    (void)make_box(card, tx, bar_y, bar_w, 6, NK_BG_HEADER, LV_OPA_COVER, 2);
    uint32_t pct = (m->stability_pct > 100u) ? 100u : m->stability_pct;
    int32_t fill_w = (bar_w * (int32_t)pct) / 100;
    if (fill_w > 0) {
        (void)make_box(card, tx, bar_y, fill_w, 6, bd_col, LV_OPA_COVER, 2);
    }
    (void)fmt_u32;
}

int z8ui_face_view_init(z8ui_face_view_t *view, z8ui_context_t *ui)
{
    if (!view || !ui || !ui->initialized || !ui->disp) return -1;
    zero_bytes(view, sizeof(*view));
    view->ui = ui;
    view->created = 1u;
    return 0;
}

void z8ui_face_view_deinit(z8ui_face_view_t *view)
{
    if (!view || !view->created) return;
    z8ui_port_bind_context(view->ui);
    if (view->root) {
        lv_obj_delete(view->root);
        view->root = NULL;
    }
    zero_bytes(view, sizeof(*view));
}

void z8ui_face_view_set_fonts(z8ui_face_view_t *view,
                              const lv_font_t *font_title,
                              const lv_font_t *font_body,
                              const lv_font_t *font_small)
{
    if (!view) return;
    view->font_title = font_title;
    view->font_body  = font_body;
    view->font_small = font_small;
}

int z8ui_face_view_sync(z8ui_face_view_t *view, const z8ui_face_model_t *model)
{
    if (!view || !view->created || !view->ui || !view->ui->disp || !model) {
        return -1;
    }
    z8ui_port_bind_context(view->ui);
    lv_obj_t *scr = lv_display_get_screen_active(view->ui->disp);
    if (!scr) return -2;

    if (view->root) {
        lv_obj_delete(view->root);
        view->root = NULL;
    }
    if (model->kind == Z8UI_FACE_SCENE_NONE) {
        view->active_kind = Z8UI_FACE_SCENE_NONE;
        return 0;
    }

    int transp = (model->kind == Z8UI_FACE_SCENE_GUIDE ||
                  model->kind == Z8UI_FACE_SCENE_ENROLL_HUD);
    lv_obj_t *bot = lv_display_get_layer_bottom(view->ui->disp);
    if (bot) {
        lv_obj_set_style_bg_opa(bot, LV_OPA_TRANSP, 0);
    }
    lv_obj_set_style_bg_color(scr, lv_color_hex(NK_BG_BLACK), 0);
    lv_obj_set_style_bg_opa(scr, transp ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_set_style_border_width(scr, 0, 0);
    lv_obj_set_scrollable(scr, false);

    int32_t W = (int32_t)view->ui->width;
    int32_t H = (int32_t)view->ui->height;
    view->root = make_box(scr, 0, 0, W, H, NK_BG_BLACK,
                          transp ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
    view->active_kind = model->kind;
    view->last_w = (uint16_t)W;
    view->last_h = (uint16_t)H;

    switch (model->kind) {
        case Z8UI_FACE_SCENE_GRID:
            build_grid_scene(view, &model->u.grid, W, H);
            break;
        case Z8UI_FACE_SCENE_INSPECTOR:
            build_insp_scene(view, &model->u.insp, W, H);
            break;
        case Z8UI_FACE_SCENE_CONFIRM:
            build_confirm_scene(view, &model->u.confirm, W, H);
            break;
        case Z8UI_FACE_SCENE_GUIDE:
            build_guide_scene(view, &model->u.guide, W, H);
            break;
        case Z8UI_FACE_SCENE_ENROLL_HUD:
            build_hud_scene(view, &model->u.hud, W, H);
            break;
        default:
            return -1;
    }
    return 0;
}
