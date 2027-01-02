/**
 * @file z8ui_draw_openvg.c
 * LVGL 9.6.1 native OpenVG 1.1 Draw Unit (zero .data/.bss, integer-only ABI).
 */
#include "z8ui_draw_openvg.h"

#include "src/draw/lv_draw_private.h"
#include "src/draw/lv_draw_label_private.h"
#include "src/font/lv_font_private.h"

struct z8ui_vg_draw_unit_s {
    lv_draw_unit_t base_unit;
    lv_draw_task_t *task_act;

    /* Active frame state (borrowed during paint() only). */
    const z8ui_vg_ops_t *vg;
    int32_t vp_x;
    int32_t vp_y;
    int32_t vp_w;
    int32_t vp_h;
    int32_t surf_h;
    uint16_t rot_deg;        /* 0, 90 (CW), or 270 (CCW) */
    uint8_t clear_transp;    /* 1 = vgClear(0,0,0,0) viewport at begin_frame */
    uint8_t frame_active;
    uint8_t vg_handles_ready;

    /* Reusable VG handles (destroyed on release_vg / delete_cb). */
    uint32_t scratch_path;
    uint32_t fill_paint;
    uint32_t stroke_paint;

    /* Saved VG state restored at end_frame(). */
    int32_t  saved_matrix_mode;
    uint32_t saved_path_mtx[9];
    uint32_t saved_image_mtx[9];
    uint32_t saved_fill_paint;
    uint32_t saved_stroke_paint;
    uint32_t saved_stroke_width_f32;
    uint32_t saved_stroke_miter_f32;
    int32_t  saved_stroke_cap;
    int32_t  saved_stroke_join;
    int32_t  saved_fill_rule;
    int32_t  saved_image_mode;
    int32_t  saved_scissoring;
    int32_t  saved_scissor_rect[4];
    uint8_t  scissor_saved;
    uint8_t  fill_paint_dirty;
    uint8_t  stroke_paint_dirty;

    /* Persistent fixed-capacity LRU VGImage cache. */
    z8ui_vg_img_slot_t img_cache[Z8UI_VG_IMG_CACHE_SLOTS];
    uint32_t cache_tick;

    /* Heap-resident row upload buffer (keeps 512 B off the Nikon GUI task stack). */
    uint32_t upload_row_buf[128];

    /* Counters. */
    z8ui_vg_stats_t stats;
    uint32_t frame_error;
};

static inline uint8_t combine_opa(lv_opa_t a, lv_opa_t b)
{
    if (a >= LV_OPA_MAX) return b;
    if (b >= LV_OPA_MAX) return a;
    return (uint8_t)(((uint32_t)a * (uint32_t)b + 127u) / 255u);
}

static inline int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline uint32_t f32_neg(uint32_t bits)
{
    return (bits & 0x7FFFFFFFu) ? (bits ^ 0x80000000u) : 0u;
}

static void record_vg_error(z8ui_vg_draw_unit_t *u);
static void prepare_normal_image_state(z8ui_vg_draw_unit_t *u);

/* Draw VGImage handle mapped from logical viewport rect (lx, ly, lw, lh)
 * with pure-integer 0 / 90 CW / 270 CCW OpenVG image matrix rotation. */
static void draw_logical_img_quad(z8ui_vg_draw_unit_t *u,
                                  uint32_t handle,
                                  uint16_t src_w, uint16_t src_h,
                                  int32_t lx, int32_t ly,
                                  int32_t lw, int32_t lh)
{
    if (!u || !u->vg || !handle || lw <= 0 || lh <= 0 || src_w == 0u || src_h == 0u) {
        return;
    }
    const z8ui_vg_ops_t *vg = u->vg;
    uint32_t sx = (lw == (int32_t)src_w) ? Z8UI_VG_F32_ONE
                                         : z8ui_ratio_to_f32((uint32_t)lw, (uint32_t)src_w);
    uint32_t sy = (lh == (int32_t)src_h) ? Z8UI_VG_F32_ONE
                                         : z8ui_ratio_to_f32((uint32_t)lh, (uint32_t)src_h);
    uint32_t mtx[9];
    if (u->rot_deg == 90u) {
        int32_t tx = u->vp_x + u->vp_h - (ly + lh);
        int32_t ty = u->surf_h - (u->vp_y + lx);
        mtx[0] = 0u;          mtx[1] = f32_neg(sx); mtx[2] = 0u;
        mtx[3] = sy;          mtx[4] = 0u;          mtx[5] = 0u;
        mtx[6] = z8ui_i32_to_f32(tx); mtx[7] = z8ui_i32_to_f32(ty); mtx[8] = Z8UI_VG_F32_ONE;
    } else if (u->rot_deg == 270u) {
        int32_t tx = u->vp_x + ly + lh;
        int32_t ty = u->surf_h - u->vp_y - u->vp_w + lx;
        mtx[0] = 0u;          mtx[1] = sx;          mtx[2] = 0u;
        mtx[3] = f32_neg(sy); mtx[4] = 0u;          mtx[5] = 0u;
        mtx[6] = z8ui_i32_to_f32(tx); mtx[7] = z8ui_i32_to_f32(ty); mtx[8] = Z8UI_VG_F32_ONE;
    } else {
        int32_t tx = u->vp_x + lx;
        int32_t ty = u->surf_h - (u->vp_y + ly + lh);
        mtx[0] = sx;          mtx[1] = 0u;          mtx[2] = 0u;
        mtx[3] = 0u;          mtx[4] = sy;          mtx[5] = 0u;
        mtx[6] = z8ui_i32_to_f32(tx); mtx[7] = z8ui_i32_to_f32(ty); mtx[8] = Z8UI_VG_F32_ONE;
    }
    vg->vgSeti(Z8UI_VG_MATRIX_MODE, Z8UI_VG_MATRIX_IMAGE);
    vg->vgLoadMatrix(mtx);
    prepare_normal_image_state(u);
    vg->vgDrawImage(handle);
    vg->vgSeti(Z8UI_VG_MATRIX_MODE, Z8UI_VG_MATRIX_PATH);
    record_vg_error(u);
}

static void record_vg_error_code(z8ui_vg_draw_unit_t *u, uint32_t err)
{
    if (err != 0u) {
        if (u->frame_error == 0u) {
            u->frame_error = err;
        }
        ++u->stats.vg_errors;
    }
}

static void record_vg_error(z8ui_vg_draw_unit_t *u)
{
    if (!u || !u->vg || !u->vg->vgGetError) {
        return;
    }
    record_vg_error_code(u, u->vg->vgGetError());
}

static int ensure_vg_handles(z8ui_vg_draw_unit_t *u)
{
    const z8ui_vg_ops_t *vg = u->vg;
    if (u->vg_handles_ready) {
        return 1;
    }
    if (!vg || (!vg->create_path && !vg->create_path_f32) || !vg->vgCreatePaint || !vg->vgSetParameteri) {
        return 0;
    }
    u->scratch_path = vg->create_path ? vg->create_path() : vg->create_path_f32(vg->vgCreatePath_raw);
    u->fill_paint = vg->vgCreatePaint();
    u->stroke_paint = vg->vgCreatePaint();
    if (!u->scratch_path || !u->fill_paint || !u->stroke_paint) {
        if (u->scratch_path && vg->vgDestroyPath) {
            vg->vgDestroyPath(u->scratch_path);
            u->scratch_path = 0u;
        }
        if (u->fill_paint && vg->vgDestroyPaint) {
            vg->vgDestroyPaint(u->fill_paint);
            u->fill_paint = 0u;
        }
        if (u->stroke_paint && vg->vgDestroyPaint) {
            vg->vgDestroyPaint(u->stroke_paint);
            u->stroke_paint = 0u;
        }
        record_vg_error(u);
        return 0;
    }
    vg->vgSetParameteri(u->fill_paint, Z8UI_VG_PAINT_TYPE, Z8UI_VG_PAINT_TYPE_COLOR);
    vg->vgSetParameteri(u->stroke_paint, Z8UI_VG_PAINT_TYPE, Z8UI_VG_PAINT_TYPE_COLOR);
    u->vg_handles_ready = 1u;
    return 1;
}

static void set_paint_rgba(z8ui_vg_draw_unit_t *u, uint32_t paint,
                           lv_color_t color, uint8_t opa, uint32_t paint_mode)
{
    const z8ui_vg_ops_t *vg = u->vg;
    uint32_t rgba[4] = {
        z8ui_u8_norm_to_f32(color.red),
        z8ui_u8_norm_to_f32(color.green),
        z8ui_u8_norm_to_f32(color.blue),
        z8ui_u8_norm_to_f32(opa),
    };
    vg->vgSetParameterfv(paint, Z8UI_VG_PAINT_COLOR, 4, rgba);
    vg->vgSetPaint(paint, paint_mode);
    if (paint_mode & Z8UI_VG_FILL_PATH) u->fill_paint_dirty = 1u;
    if (paint_mode & Z8UI_VG_STROKE_PATH) u->stroke_paint_dirty = 1u;
}

static uint32_t pack_sabgr8888(lv_color_t color, uint8_t opa)
{
    return ((uint32_t)opa << 24) | ((uint32_t)color.blue << 16) |
           ((uint32_t)color.green << 8) | (uint32_t)color.red;
}

static void prepare_normal_image_state(z8ui_vg_draw_unit_t *u)
{
    const z8ui_vg_ops_t *vg = u->vg;
    static const uint32_t k_normal_paint[4] = { 0u, 0u, 0u, Z8UI_VG_F32_ONE };
    vg->vgSeti(Z8UI_VG_IMAGE_MODE, Z8UI_VG_DRAW_IMAGE_NORMAL);
    vg->vgSetParameterfv(u->fill_paint, Z8UI_VG_PAINT_COLOR, 4, k_normal_paint);
    vg->vgSetPaint(u->fill_paint, Z8UI_VG_FILL_PATH);
    u->fill_paint_dirty = 1u;
}

static uint32_t get_solid_rgba_vg_image(z8ui_vg_draw_unit_t *u, lv_color_t color, uint8_t opa);
static uint32_t get_rrect_vg_image(z8ui_vg_draw_unit_t *u,
                                   uint16_t w, uint16_t h,
                                   uint16_t radius, uint16_t border_w,
                                   lv_color_t color, uint8_t opa);

/* Compute clipped LVGL area intersected with viewport. Returns 0 if empty. */
static int compute_clip(const z8ui_vg_draw_unit_t *u, const lv_area_t *clip_in,
                        lv_area_t *clip_out)
{
    int32_t x1 = clip_in->x1;
    int32_t y1 = clip_in->y1;
    int32_t x2 = clip_in->x2;
    int32_t y2 = clip_in->y2;
    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x2 >= u->vp_w) x2 = u->vp_w - 1;
    if (y2 >= u->vp_h) y2 = u->vp_h - 1;
    if (x1 > x2 || y1 > y2) {
        return 0;
    }
    clip_out->x1 = x1;
    clip_out->y1 = y1;
    clip_out->x2 = x2;
    clip_out->y2 = y2;
    return 1;
}

static void apply_hardware_scissor(const z8ui_vg_draw_unit_t *u, const lv_area_t *clip)
{
    const z8ui_vg_ops_t *vg = u->vg;
#if !defined(__STDC_HOSTED__) || (__STDC_HOSTED__ == 0)
    /* Nikon's EXPEED 7 OpenVG driver sets bit 0x200 in context flags on any
     * sub-surface scissor rect, dropping 47/c0 from 0x10004 to 0x00004. Keep
     * VG_SCISSORING disabled on EL1 and clamp axis-aligned geometry in software. */
    (void)clip;
    vg->vgSeti(Z8UI_VG_SCISSORING, 0);
    return;
#endif
    if (!vg->vgSetiv) {
        return;
    }
    int32_t sx = u->vp_x + clip->x1;
    int32_t sw = clip->x2 - clip->x1 + 1;
    int32_t sh = clip->y2 - clip->y1 + 1;
    int32_t sy = u->surf_h - (u->vp_y + clip->y2 + 1);
    int32_t rect[4] = { sx, sy, sw, sh };
    vg->vgSetiv(Z8UI_VG_SCISSOR_RECTS, 4, rect);
    vg->vgSeti(Z8UI_VG_SCISSORING, 1);
}

/* Build an integer or half-pixel rounded rectangle path into u->scratch_path.
 * Coordinates are in half-pixels (units of 0.5) in OpenVG bottom-left space. */
static void build_rrect_path_half(z8ui_vg_draw_unit_t *u,
                                  int32_t left2, int32_t bottom2,
                                  int32_t right2, int32_t top2,
                                  int32_t r2)
{
    const z8ui_vg_ops_t *vg = u->vg;
    int32_t w2 = right2 - left2;
    int32_t h2 = top2 - bottom2;
    if (w2 <= 0 || h2 <= 0) {
        return;
    }
    int32_t max_r2 = (w2 < h2 ? w2 : h2) / 2;
    if (r2 < 0) r2 = 0;
    if (r2 > max_r2) r2 = max_r2;

    vg->vgClearPath(u->scratch_path, 0xFFFu);

    if (r2 == 0) {
        static const uint8_t segs[5] = {
            Z8UI_VG_MOVE_TO_ABS,
            Z8UI_VG_HLINE_TO_ABS,
            Z8UI_VG_VLINE_TO_ABS,
            Z8UI_VG_HLINE_TO_ABS,
            Z8UI_VG_CLOSE_PATH,
        };
        uint32_t coords[5] = {
            z8ui_half_i32_to_f32(left2),
            z8ui_half_i32_to_f32(bottom2),
            z8ui_half_i32_to_f32(right2),
            z8ui_half_i32_to_f32(top2),
            z8ui_half_i32_to_f32(left2),
        };
        vg->vgAppendPathData(u->scratch_path, 5, segs, coords);
        return;
    }

    static const uint8_t segs[10] = {
        Z8UI_VG_MOVE_TO_ABS,
        Z8UI_VG_HLINE_TO_ABS,
        Z8UI_VG_SCCWARC_TO_ABS,
        Z8UI_VG_VLINE_TO_ABS,
        Z8UI_VG_SCCWARC_TO_ABS,
        Z8UI_VG_HLINE_TO_ABS,
        Z8UI_VG_SCCWARC_TO_ABS,
        Z8UI_VG_VLINE_TO_ABS,
        Z8UI_VG_SCCWARC_TO_ABS,
        Z8UI_VG_CLOSE_PATH,
    };
    uint32_t rf = z8ui_half_i32_to_f32(r2);
    uint32_t lx = z8ui_half_i32_to_f32(left2);
    uint32_t rx = z8ui_half_i32_to_f32(right2);
    uint32_t by = z8ui_half_i32_to_f32(bottom2);
    uint32_t ty = z8ui_half_i32_to_f32(top2);
    uint32_t lxr = z8ui_half_i32_to_f32(left2 + r2);
    uint32_t rxr = z8ui_half_i32_to_f32(right2 - r2);
    uint32_t byr = z8ui_half_i32_to_f32(bottom2 + r2);
    uint32_t tyr = z8ui_half_i32_to_f32(top2 - r2);

    uint32_t coords[26] = {
        /* MOVE_TO */  lxr, by,
        /* HLINE */    rxr,
        /* ARC BR */   rf, rf, Z8UI_VG_F32_ZERO, rx, byr,
        /* VLINE */    tyr,
        /* ARC TR */   rf, rf, Z8UI_VG_F32_ZERO, rxr, ty,
        /* HLINE */    lxr,
        /* ARC TL */   rf, rf, Z8UI_VG_F32_ZERO, lx, tyr,
        /* VLINE */    byr,
        /* ARC BL */   rf, rf, Z8UI_VG_F32_ZERO, lxr, by,
    };
    vg->vgAppendPathData(u->scratch_path, 10, segs, coords);
}

static void draw_fill_area(z8ui_vg_draw_unit_t *u,
                           const lv_area_t *area,
                           const lv_area_t *clip,
                           const lv_draw_fill_dsc_t *dsc,
                           lv_opa_t task_opa)
{
    uint8_t opa = combine_opa(dsc->opa, task_opa);
    if (opa <= LV_OPA_MIN) {
        return;
    }

    int32_t x1 = area->x1;
    int32_t y1 = area->y1;
    int32_t x2 = area->x2;
    int32_t y2 = area->y2;
    int32_t radius = dsc->radius;

    /* Clamp axis-aligned fills to clip so clipping is exact even with VG_SCISSORING=0. */
    if (x1 < clip->x1) x1 = clip->x1;
    if (y1 < clip->y1) y1 = clip->y1;
    if (x2 > clip->x2) x2 = clip->x2;
    if (y2 > clip->y2) y2 = clip->y2;
    if (x1 > x2 || y1 > y2) {
        return;
    }
    apply_hardware_scissor(u, clip);

    int32_t left = u->vp_x + x1;
    int32_t right = u->vp_x + x2 + 1;
    int32_t top = u->surf_h - (u->vp_y + y1);
    int32_t bottom = u->surf_h - (u->vp_y + y2 + 1);
    int32_t w = right - left;
    int32_t h = top - bottom;
    if (w <= 0 || h <= 0) {
        return;
    }

    int32_t r = (radius == LV_RADIUS_CIRCLE) ? ((w < h ? w : h) / 2) : radius;
    if (r < 0) r = 0;

    /* Use cached RGBA8888 VGImage + VG_DRAW_IMAGE_NORMAL (Nikon's native
     * YYUV+A menu compositing path: 47/c0=0x10004, 47/c1=255, full SRC_OVER). */
    int32_t full_w = area->x2 - area->x1 + 1;
    int32_t full_h = area->y2 - area->y1 + 1;
    int32_t unclipped = (x1 == area->x1 && y1 == area->y1 && x2 == area->x2 && y2 == area->y2);
    int32_t max_r = (full_w < full_h ? full_w : full_h) / 2;
    if (r > max_r) r = max_r;

    if (u->vg->vgDrawImage && u->vg->vgLoadMatrix &&
        unclipped && r >= 1 && w <= 96 && h <= 96) {
        uint32_t rr_h = get_rrect_vg_image(u, (uint16_t)w, (uint16_t)h,
                                           (uint16_t)r, 0u, dsc->color, opa);
        if (rr_h) {
            draw_logical_img_quad(u, rr_h, (uint16_t)w, (uint16_t)h, x1, y1, w, h);
            ++u->stats.fill_tasks;
            return;
        }
    }

    uint32_t solid_h = (u->vg->vgDrawImage && u->vg->vgLoadMatrix)
        ? get_solid_rgba_vg_image(u, dsc->color, opa) : 0u;
    if (solid_h) {
        if (r >= 2 && w > r * 2 && h > r * 2) {
            int32_t ins = (r > 3) ? (r / 2) : 1;
            draw_logical_img_quad(u, solid_h, 1u, 1u, x1 + ins, y1,           w - ins * 2, ins);
            draw_logical_img_quad(u, solid_h, 1u, 1u, x1,       y1 + ins,     w,           h - ins * 2);
            draw_logical_img_quad(u, solid_h, 1u, 1u, x1 + ins, y1 + h - ins, w - ins * 2, ins);
        } else {
            draw_logical_img_quad(u, solid_h, 1u, 1u, x1, y1, w, h);
        }
    } else {
        build_rrect_path_half(u, left * 2, bottom * 2, right * 2, top * 2, r * 2);
        set_paint_rgba(u, u->fill_paint, dsc->color, opa, Z8UI_VG_FILL_PATH);
        u->vg->vgDrawPath(u->scratch_path, Z8UI_VG_FILL_PATH);
    }
    ++u->stats.fill_tasks;
    record_vg_error(u);
}

static void draw_border_area(z8ui_vg_draw_unit_t *u,
                             const lv_area_t *area,
                             const lv_area_t *clip,
                             const lv_draw_border_dsc_t *dsc,
                             lv_opa_t task_opa)
{
    uint8_t opa = combine_opa(dsc->opa, task_opa);
    if (opa <= LV_OPA_MIN || dsc->width <= 0 || dsc->side == LV_BORDER_SIDE_NONE) {
        return;
    }
    if (area->x1 > clip->x2 || area->x2 < clip->x1 ||
        area->y1 > clip->y2 || area->y2 < clip->y1) {
        return;
    }

    apply_hardware_scissor(u, clip);

    int32_t left = u->vp_x + area->x1;
    int32_t right = u->vp_x + area->x2 + 1;
    int32_t top = u->surf_h - (u->vp_y + area->y1);
    int32_t bottom = u->surf_h - (u->vp_y + area->y2 + 1);
    int32_t w = right - left;
    int32_t h = top - bottom;
    if (w <= 0 || h <= 0) {
        return;
    }

    int32_t bw = dsc->width;
    if (bw * 2 > w) bw = w / 2;
    if (bw * 2 > h) bw = h / 2;
    if (bw <= 0) bw = 1;

    int32_t br = (dsc->radius == LV_RADIUS_CIRCLE) ? ((w < h ? w : h) / 2) : dsc->radius;
    if (br < 0) br = 0;
    int32_t max_br = (w < h ? w : h) / 2;
    if (br > max_br) br = max_br;
    int32_t b_unclipped = (area->x1 >= clip->x1 && area->y1 >= clip->y1 &&
                           area->x2 <= clip->x2 && area->y2 <= clip->y2);
    if (u->vg->vgDrawImage && u->vg->vgLoadMatrix &&
        b_unclipped && dsc->side == LV_BORDER_SIDE_FULL &&
        br >= 1 && w <= 96 && h <= 96) {
        uint32_t rrb_h = get_rrect_vg_image(u, (uint16_t)w, (uint16_t)h,
                                            (uint16_t)br, (uint16_t)bw, dsc->color, opa);
        if (rrb_h) {
            draw_logical_img_quad(u, rrb_h, (uint16_t)w, (uint16_t)h, area->x1, area->y1, w, h);
            ++u->stats.border_tasks;
            return;
        }
    }

    uint32_t solid_h = (u->vg->vgDrawImage && u->vg->vgLoadMatrix)
        ? get_solid_rgba_vg_image(u, dsc->color, opa) : 0u;
    if (solid_h) {
        if (dsc->side & LV_BORDER_SIDE_TOP) {
            draw_logical_img_quad(u, solid_h, 1u, 1u, area->x1, area->y1, w, bw);
        }
        if (dsc->side & LV_BORDER_SIDE_BOTTOM) {
            draw_logical_img_quad(u, solid_h, 1u, 1u, area->x1, area->y1 + h - bw, w, bw);
        }
        if (dsc->side & LV_BORDER_SIDE_LEFT) {
            draw_logical_img_quad(u, solid_h, 1u, 1u, area->x1, area->y1, bw, h);
        }
        if (dsc->side & LV_BORDER_SIDE_RIGHT) {
            draw_logical_img_quad(u, solid_h, 1u, 1u, area->x1 + w - bw, area->y1, bw, h);
        }
    } else {
        uint32_t bw_f32 = z8ui_i32_to_f32(bw);
        u->vg->vgSetfv(Z8UI_VG_STROKE_LINE_WIDTH, 1, &bw_f32);
        u->vg->vgSeti(Z8UI_VG_STROKE_CAP_STYLE, Z8UI_VG_CAP_BUTT);
        u->vg->vgSeti(Z8UI_VG_STROKE_JOIN_STYLE, Z8UI_VG_JOIN_MITER);
        set_paint_rgba(u, u->stroke_paint, dsc->color, opa, Z8UI_VG_STROKE_PATH);

        int32_t l2 = left * 2 + bw;
        int32_t r2 = right * 2 - bw;
        int32_t b2 = bottom * 2 + bw;
        int32_t t2 = top * 2 - bw;
        int32_t rad = (dsc->radius == LV_RADIUS_CIRCLE) ? ((w < h ? w : h) / 2) : dsc->radius;
        int32_t rad2 = rad * 2 - bw;
        if (rad2 < 0) rad2 = 0;
        build_rrect_path_half(u, l2, b2, r2, t2, rad2);
        u->vg->vgDrawPath(u->scratch_path, Z8UI_VG_STROKE_PATH);
    }
    ++u->stats.border_tasks;
    record_vg_error(u);
}

static void draw_line_task(z8ui_vg_draw_unit_t *u,
                           const lv_area_t *clip,
                           const lv_draw_line_dsc_t *dsc,
                           lv_opa_t task_opa)
{
    uint8_t opa = combine_opa(dsc->opa, task_opa);
    if (opa <= LV_OPA_MIN || dsc->width <= 0) {
        return;
    }

    lv_point_precise_t pair[2];
    const lv_point_precise_t *pts = dsc->points;
    int32_t cnt = dsc->point_cnt;
    if (!pts || cnt < 2) {
        pair[0] = dsc->p1;
        pair[1] = dsc->p2;
        pts = pair;
        cnt = 2;
    }

    apply_hardware_scissor(u, clip);

    uint32_t w_f32 = z8ui_i32_to_f32(dsc->width);
    u->vg->vgSetfv(Z8UI_VG_STROKE_LINE_WIDTH, 1, &w_f32);
    u->vg->vgSeti(Z8UI_VG_STROKE_CAP_STYLE,
                  (dsc->round_start || dsc->round_end) ? Z8UI_VG_CAP_ROUND : Z8UI_VG_CAP_BUTT);
    u->vg->vgSeti(Z8UI_VG_STROKE_JOIN_STYLE, Z8UI_VG_JOIN_ROUND);
    set_paint_rgba(u, u->stroke_paint, dsc->color, opa, Z8UI_VG_STROKE_PATH);

    u->vg->vgClearPath(u->scratch_path, 0xFFFu);
    int32_t started = 0;
    for (int32_t i = 0; i < cnt; ++i) {
        if (pts[i].x == LV_DRAW_LINE_POINT_NONE || pts[i].y == LV_DRAW_LINE_POINT_NONE) {
            started = 0;
            continue;
        }
        uint8_t seg = started ? Z8UI_VG_LINE_TO_ABS : Z8UI_VG_MOVE_TO_ABS;
        int32_t vx2 = (u->vp_x + (int32_t)pts[i].x) * 2 + 1;
        int32_t vy2 = (u->surf_h - (u->vp_y + (int32_t)pts[i].y)) * 2 - 1;
        uint32_t xy[2] = { z8ui_half_i32_to_f32(vx2), z8ui_half_i32_to_f32(vy2) };
        u->vg->vgAppendPathData(u->scratch_path, 1, &seg, xy);
        started = 1;
    }
    u->vg->vgDrawPath(u->scratch_path, Z8UI_VG_STROKE_PATH);
    ++u->stats.line_tasks;
    record_vg_error(u);
}

/* Lookup or allocate a persistent LRU VGImage slot. */
static z8ui_vg_img_slot_t *cache_lookup(z8ui_vg_draw_unit_t *u,
                                        uint8_t kind,
                                        const void *key_ptr,
                                        uint32_t key_id,
                                        uint32_t tint_rgba,
                                        uint16_t w,
                                        uint16_t h,
                                        uint8_t format)
{
    for (uint32_t i = 0u; i < Z8UI_VG_IMG_CACHE_SLOTS; ++i) {
        z8ui_vg_img_slot_t *s = &u->img_cache[i];
        if (s->used && s->kind == kind && s->key_ptr == key_ptr &&
            s->key_id == key_id && s->tint_rgba == tint_rgba &&
            s->width == w && s->height == h && s->format == format) {
            s->last_use = ++u->cache_tick;
            ++u->stats.cache_hits;
            return s;
        }
    }
    return NULL;
}

static z8ui_vg_img_slot_t *cache_alloc_slot(z8ui_vg_draw_unit_t *u)
{
    z8ui_vg_img_slot_t *victim = &u->img_cache[0];
    for (uint32_t i = 0u; i < Z8UI_VG_IMG_CACHE_SLOTS; ++i) {
        if (!u->img_cache[i].used) {
            return &u->img_cache[i];
        }
        if (u->img_cache[i].last_use < victim->last_use) {
            victim = &u->img_cache[i];
        }
    }
    if (victim->handle && u->vg && u->vg->vgDestroyImage) {
        u->vg->vgDestroyImage(victim->handle);
        victim->handle = 0u;
    }
    victim->used = 0u;
    ++u->stats.cache_evictions;
    return victim;
}

static uint32_t get_solid_rgba_vg_image(z8ui_vg_draw_unit_t *u, lv_color_t color, uint8_t opa)
{
    const z8ui_vg_ops_t *vg = u->vg;
    if (!vg || !vg->vgCreateImage || !vg->vgImageSubData) {
        return 0u;
    }
    uint32_t rgba = pack_sabgr8888(color, opa);
    z8ui_vg_img_slot_t *slot = cache_lookup(u, 3u, NULL, rgba, rgba, 1u, 1u, LV_COLOR_FORMAT_ARGB8888);
    if (slot) {
        return slot->handle;
    }
    ++u->stats.cache_misses;
    uint32_t handle = vg->vgCreateImage(Z8UI_VG_FMT_SABGR_8888, 1, 1, Z8UI_VG_IMG_QUALITY_NONAA);
    if (!handle) {
        record_vg_error(u);
        return 0u;
    }
    vg->vgImageSubData(handle, &rgba, 4, Z8UI_VG_FMT_SABGR_8888, 0, 0, 1, 1);
    record_vg_error(u);
    slot = cache_alloc_slot(u);
    slot->handle = handle;
    slot->key_ptr = NULL;
    slot->key_id = rgba;
    slot->tint_rgba = rgba;
    slot->width = 1u;
    slot->height = 1u;
    slot->kind = 3u;
    slot->format = LV_COLOR_FORMAT_ARGB8888;
    slot->used = 1u;
    slot->last_use = ++u->cache_tick;
    return handle;
}

/* Pure-integer point-in-rounded-rect test in 8x subpixel coordinates. */
static inline int pt_in_rrect_8x(int32_t px, int32_t py, int32_t W, int32_t H, int32_t R)
{
    if (px < 0 || py < 0 || px > W || py > H) return 0;
    if (R <= 0) return 1;
    int32_t mx = (px < W - px) ? px : (W - px);
    int32_t my = (py < H - py) ? py : (H - py);
    if (mx >= R || my >= R) return 1;
    int32_t dx = R - mx;
    int32_t dy = R - my;
    return (dx * dx + dy * dy) <= (R * R);
}

/* Rasterize an antialiased 4x4 supersampled rounded-rect / pill / circle
 * (fill when border_w == 0, stroked ring when border_w > 0) into an LRU-cached
 * VG_sABGR_8888 VGImage using pure integer math and heap upload_row_buf. */
static uint32_t get_rrect_vg_image(z8ui_vg_draw_unit_t *u,
                                   uint16_t w, uint16_t h,
                                   uint16_t radius, uint16_t border_w,
                                   lv_color_t color, uint8_t opa)
{
    const z8ui_vg_ops_t *vg = u->vg;
    if (!vg || !vg->vgCreateImage || !vg->vgImageSubData ||
        w == 0u || h == 0u || w > 96u || h > 96u) {
        return 0u;
    }
    uint8_t kind = (border_w == 0u) ? 4u : 5u;
    uint32_t key_id = ((uint32_t)border_w << 16) | (uint32_t)radius;
    uint32_t tint = pack_sabgr8888(color, opa);
    z8ui_vg_img_slot_t *slot = cache_lookup(u, kind, NULL, key_id, tint, w, h, LV_COLOR_FORMAT_ARGB8888);
    if (slot) {
        return slot->handle;
    }
    ++u->stats.cache_misses;
    uint32_t handle = vg->vgCreateImage(Z8UI_VG_FMT_SABGR_8888, (int32_t)w, (int32_t)h,
                                        Z8UI_VG_IMG_QUALITY_NONAA);
    if (!handle) {
        record_vg_error(u);
        return 0u;
    }

    uint32_t rgb = ((uint32_t)color.blue << 16) | ((uint32_t)color.green << 8) | (uint32_t)color.red;
    int32_t W = (int32_t)w * 8;
    int32_t H = (int32_t)h * 8;
    int32_t R = (int32_t)radius * 8;
    int32_t BW = (int32_t)border_w * 8;
    int32_t iW = W - 2 * BW;
    int32_t iH = H - 2 * BW;
    int32_t iR = (R > BW) ? (R - BW) : 0;
    uint32_t *row_buf = u->upload_row_buf;

    for (uint16_t y = 0u; y < h; ++y) {
        for (uint16_t x = 0u; x < w; ++x) {
            int32_t cov = 0;
            for (int32_t sy = 0; sy < 4; ++sy) {
                int32_t py = (int32_t)y * 8 + sy * 2 + 1;
                for (int32_t sx = 0; sx < 4; ++sx) {
                    int32_t px = (int32_t)x * 8 + sx * 2 + 1;
                    int in_out = pt_in_rrect_8x(px, py, W, H, R);
                    if (in_out) {
                        if (border_w == 0u || iW <= 0 || iH <= 0 ||
                            !pt_in_rrect_8x(px - BW, py - BW, iW, iH, iR)) {
                            ++cov;
                        }
                    }
                }
            }
            uint32_t a = ((uint32_t)opa * (uint32_t)cov + 8u) / 16u;
            row_buf[x] = (a << 24) | rgb;
        }
        int32_t dst_y = (int32_t)(h - 1u - y);
        vg->vgImageSubData(handle, row_buf, (int32_t)((uint32_t)w * 4u),
                           Z8UI_VG_FMT_SABGR_8888, 0, dst_y, (int32_t)w, 1);
    }
    record_vg_error(u);

    slot = cache_alloc_slot(u);
    slot->handle = handle;
    slot->key_ptr = NULL;
    slot->key_id = key_id;
    slot->tint_rgba = tint;
    slot->width = w;
    slot->height = h;
    slot->kind = kind;
    slot->format = LV_COLOR_FORMAT_ARGB8888;
    slot->used = 1u;
    slot->last_use = ++u->cache_tick;
    return handle;
}

static uint32_t upload_a8_as_tinted_vg_image(z8ui_vg_draw_unit_t *u,
                                             const uint8_t *alpha_src,
                                             uint32_t stride,
                                             uint16_t w,
                                             uint16_t h,
                                             lv_color_t color,
                                             uint8_t opa)
{
    const z8ui_vg_ops_t *vg = u->vg;
    uint32_t handle = vg->vgCreateImage(Z8UI_VG_FMT_SABGR_8888, (int32_t)w, (int32_t)h,
                                        Z8UI_VG_IMG_QUALITY_NONAA);
    if (!handle) {
        record_vg_error(u);
        return 0u;
    }
    uint32_t rgb = ((uint32_t)color.blue << 16) | ((uint32_t)color.green << 8) | (uint32_t)color.red;
    uint32_t *row_buf = u->upload_row_buf;
    for (uint16_t y = 0u; y < h; ++y) {
        const uint8_t *src_row = alpha_src + (uint32_t)y * stride;
        int32_t dst_y = (int32_t)(h - 1u - y);
        uint16_t x = 0u;
        while (x < w) {
            uint16_t chunk = w - x;
            if (chunk > 128u) chunk = 128u;
            for (uint16_t k = 0u; k < chunk; ++k) {
                uint32_t a = ((uint32_t)src_row[x + k] * (uint32_t)opa + 127u) / 255u;
                row_buf[k] = (a << 24) | rgb;
            }
            vg->vgImageSubData(handle, row_buf, (int32_t)(chunk * 4u),
                               Z8UI_VG_FMT_SABGR_8888, (int32_t)x, dst_y,
                               (int32_t)chunk, 1);
            x += chunk;
        }
    }
    record_vg_error(u);
    return handle;
}

static uint32_t upload_rgba_vg_image(z8ui_vg_draw_unit_t *u,
                                     const uint8_t *src,
                                     uint32_t stride,
                                     uint16_t w,
                                     uint16_t h,
                                     uint8_t cf,
                                     uint8_t dim_mode,
                                     uint8_t opa)
{
    const z8ui_vg_ops_t *vg = u->vg;
    uint32_t handle = vg->vgCreateImage(Z8UI_VG_FMT_SABGR_8888, (int32_t)w, (int32_t)h,
                                        Z8UI_VG_IMG_QUALITY_NONAA);
    if (!handle) {
        record_vg_error(u);
        return 0u;
    }
    uint32_t *row_buf = u->upload_row_buf;
    for (uint16_t y = 0u; y < h; ++y) {
        const uint8_t *src_row = src + (uint32_t)y * stride;
        int32_t dst_y = (int32_t)(h - 1u - y);
        uint16_t x = 0u;
        while (x < w) {
            uint16_t chunk = w - x;
            if (chunk > 128u) chunk = 128u;
            for (uint16_t k = 0u; k < chunk; ++k) {
                uint32_t r, g, b, a;
                if (cf == LV_COLOR_FORMAT_RGB565) {
                    const uint8_t *pxp = src_row + (uint32_t)(x + k) * 2u;
                    uint32_t px = (uint32_t)pxp[0] | ((uint32_t)pxp[1] << 8);
                    uint32_t r5 = (px >> 11) & 31u;
                    uint32_t g6 = (px >> 5) & 63u;
                    uint32_t b5 = px & 31u;
                    r = (r5 << 3) | (r5 >> 2);
                    g = (g6 << 2) | (g6 >> 4);
                    b = (b5 << 3) | (b5 >> 2);
                    a = opa;
                } else {
                    const uint8_t *pxp = src_row + (uint32_t)(x + k) * 4u;
                    b = pxp[0];
                    g = pxp[1];
                    r = pxp[2];
                    a = (cf == LV_COLOR_FORMAT_XRGB8888) ? opa : combine_opa(pxp[3], opa);
                }
                if (dim_mode) {
                    uint32_t luma = (r * 77u + g * 150u + b * 29u) >> 8u;
                    r = (((r + luma + 1u) >> 1u) * 3u) / 5u;
                    g = (((g + luma + 1u) >> 1u) * 3u) / 5u;
                    b = (((b + luma + 1u) >> 1u) * 3u) / 5u;
                }
                row_buf[k] = (a << 24) | (b << 16) | (g << 8) | r;
            }
            vg->vgImageSubData(handle, row_buf, (int32_t)(chunk * 4u),
                               Z8UI_VG_FMT_SABGR_8888, (int32_t)x, dst_y,
                               (int32_t)chunk, 1);
            x += chunk;
        }
    }
    record_vg_error(u);
    return handle;
}

static void draw_glyph_cb(lv_draw_task_t *t,
                          lv_draw_glyph_dsc_t *glyph_draw_dsc,
                          lv_draw_fill_dsc_t *fill_draw_dsc,
                          const lv_area_t *fill_area)
{
    z8ui_vg_draw_unit_t *u = (z8ui_vg_draw_unit_t *)t->draw_unit;
    lv_area_t clip;
    if (!compute_clip(u, &t->clip_area, &clip)) {
        return;
    }

    if (fill_draw_dsc && fill_area) {
        draw_fill_area(u, fill_area, &clip, fill_draw_dsc, t->opa);
    }
    if (!glyph_draw_dsc) {
        return;
    }

    if (glyph_draw_dsc->format == LV_FONT_GLYPH_FORMAT_NONE) {
        if (glyph_draw_dsc->bg_coords) {
            lv_draw_border_dsc_t bd;
            lv_draw_border_dsc_init(&bd);
            bd.color = glyph_draw_dsc->color;
            bd.opa = glyph_draw_dsc->opa;
            bd.width = 1;
            bd.side = LV_BORDER_SIDE_FULL;
            draw_border_area(u, glyph_draw_dsc->bg_coords, &clip, &bd, t->opa);
        }
        return;
    }

    lv_font_glyph_dsc_t *g = glyph_draw_dsc->g;
    if (!g || g->box_w == 0u || g->box_h == 0u || !glyph_draw_dsc->letter_coords) {
        return;
    }

    const lv_area_t *lc = glyph_draw_dsc->letter_coords;
    if (lc->x1 > clip.x2 || lc->x2 < clip.x1 || lc->y1 > clip.y2 || lc->y2 < clip.y1) {
        return;
    }

    uint8_t opa = combine_opa(glyph_draw_dsc->opa, t->opa);
    if (opa <= LV_OPA_MIN) {
        return;
    }

    uint32_t tint_rgba = pack_sabgr8888(glyph_draw_dsc->color, opa);
    z8ui_vg_img_slot_t *slot = cache_lookup(u, 1u, g->resolved_font, g->gid.index, tint_rgba,
                                            g->box_w, g->box_h, LV_COLOR_FORMAT_A8);
    if (!slot) {
        ++u->stats.cache_misses;
        glyph_draw_dsc->glyph_data =
            lv_font_get_glyph_bitmap_internal(g, glyph_draw_dsc->_draw_buf);
        const lv_draw_buf_t *bmp = (const lv_draw_buf_t *)glyph_draw_dsc->glyph_data;
        if (!bmp || !bmp->data) {
            return;
        }
        uint32_t handle = upload_a8_as_tinted_vg_image(u, bmp->data, bmp->header.stride,
                                                       g->box_w, g->box_h,
                                                       glyph_draw_dsc->color, opa);
        if (!handle) {
            return;
        }
        slot = cache_alloc_slot(u);
        slot->handle = handle;
        slot->key_ptr = g->resolved_font;
        slot->key_id = g->gid.index;
        slot->tint_rgba = tint_rgba;
        slot->width = g->box_w;
        slot->height = g->box_h;
        slot->kind = 1u;
        slot->format = LV_COLOR_FORMAT_A8;
        slot->used = 1u;
        slot->last_use = ++u->cache_tick;
    }

    apply_hardware_scissor(u, &clip);
    int32_t dst_w = lc->x2 - lc->x1 + 1;
    int32_t dst_h = lc->y2 - lc->y1 + 1;
    draw_logical_img_quad(u, slot->handle, slot->width, slot->height,
                          lc->x1, lc->y1, dst_w, dst_h);
}

static void draw_label_task(z8ui_vg_draw_unit_t *u, lv_draw_task_t *t,
                            const lv_draw_label_dsc_t *dsc)
{
    if (dsc->opa <= LV_OPA_MIN) {
        return;
    }
    lv_draw_label_iterate_characters(t, dsc, &t->area, draw_glyph_cb);
    ++u->stats.label_tasks;
}

static void draw_letter_task(z8ui_vg_draw_unit_t *u, lv_draw_task_t *t,
                             const lv_draw_letter_dsc_t *dsc)
{
    if (dsc->opa <= LV_OPA_MIN) {
        return;
    }
    lv_draw_glyph_dsc_t glyph_dsc;
    lv_draw_glyph_dsc_init(&glyph_dsc);
    glyph_dsc.opa = dsc->opa;
    glyph_dsc.color = dsc->color;
    glyph_dsc.rotation = dsc->rotation;
    glyph_dsc.pivot = dsc->pivot;

    lv_point_t pos = { .x = t->area.x1, .y = t->area.y1 };
    lv_draw_unit_draw_letter_internal(t, &glyph_dsc, &pos, dsc->font, dsc->unicode,
                                      draw_glyph_cb);
    if (glyph_dsc._draw_buf) {
        lv_draw_buf_destroy(glyph_dsc._draw_buf);
        glyph_dsc._draw_buf = NULL;
    }
    ++u->stats.label_tasks;
}

static void draw_image_task(z8ui_vg_draw_unit_t *u,
                            const lv_area_t *area,
                            const lv_area_t *clip,
                            const lv_draw_image_dsc_t *dsc,
                            lv_opa_t task_opa)
{
    uint8_t opa = combine_opa(dsc->opa, task_opa);
    if (opa <= LV_OPA_MIN || !dsc->src) {
        return;
    }
    if (lv_image_src_get_type(dsc->src) != LV_IMAGE_SRC_VARIABLE) {
        return;
    }
    const lv_image_dsc_t *img = (const lv_image_dsc_t *)dsc->src;
    if (!img->data || img->header.w == 0u || img->header.h == 0u) {
        return;
    }
    if (area->x1 > clip->x2 || area->x2 < clip->x1 ||
        area->y1 > clip->y2 || area->y2 < clip->y1) {
        return;
    }

    uint8_t cf = (uint8_t)img->header.cf;
    if (cf != LV_COLOR_FORMAT_ARGB8888 &&
        cf != LV_COLOR_FORMAT_XRGB8888 &&
        cf != LV_COLOR_FORMAT_RGB565 &&
        cf != LV_COLOR_FORMAT_A8) {
        return;
    }

    uint16_t w = (uint16_t)img->header.w;
    uint16_t h = (uint16_t)img->header.h;
    uint32_t stride = img->header.stride;
    if (stride == 0u) {
        stride = (cf == LV_COLOR_FORMAT_A8) ? (uint32_t)w :
                 (cf == LV_COLOR_FORMAT_RGB565) ? (uint32_t)w * 2u : (uint32_t)w * 4u;
    }

    uint8_t dim_mode = (cf != LV_COLOR_FORMAT_A8 && dsc->recolor_opa > 0u) ? 1u : 0u;
    lv_color_t a8_tint = (cf == LV_COLOR_FORMAT_A8) ? dsc->recolor : lv_color_make(255, 255, 255);
    uint32_t tint_key = (cf == LV_COLOR_FORMAT_A8)
        ? pack_sabgr8888(a8_tint, opa)
        : (((uint32_t)opa << 24) | ((uint32_t)dim_mode << 16) | (uint32_t)img->header.reserved_2);
    uint32_t key_id = ((uint32_t)w << 16) | (uint32_t)h;
    z8ui_vg_img_slot_t *slot = cache_lookup(u, 2u, img->data, key_id, tint_key, w, h, cf);
    if (!slot) {
        ++u->stats.cache_misses;
        uint32_t handle = (cf == LV_COLOR_FORMAT_A8)
            ? upload_a8_as_tinted_vg_image(u, img->data, stride, w, h, a8_tint, opa)
            : upload_rgba_vg_image(u, img->data, stride, w, h, cf, dim_mode, opa);
        if (!handle) {
            return;
        }
        slot = cache_alloc_slot(u);
        slot->handle = handle;
        slot->key_ptr = img->data;
        slot->key_id = key_id;
        slot->tint_rgba = tint_key;
        slot->width = w;
        slot->height = h;
        slot->kind = 2u;
        slot->format = cf;
        slot->used = 1u;
        slot->last_use = ++u->cache_tick;
    }

    apply_hardware_scissor(u, clip);
    int32_t dst_w = area->x2 - area->x1 + 1;
    int32_t dst_h = area->y2 - area->y1 + 1;
    draw_logical_img_quad(u, slot->handle, slot->width, slot->height,
                          area->x1, area->y1, dst_w, dst_h);
    ++u->stats.image_tasks;
}

static void execute_task(z8ui_vg_draw_unit_t *u, lv_draw_task_t *t)
{
    if (!u->frame_active || !u->vg) {
        return;
    }
    if (!ensure_vg_handles(u)) {
        return;
    }

    lv_area_t clip;
    if (!compute_clip(u, &t->clip_area, &clip)) {
        return;
    }

    ++u->stats.draw_tasks;
    switch (t->type) {
        case LV_DRAW_TASK_TYPE_FILL:
            draw_fill_area(u, &t->area, &clip, (const lv_draw_fill_dsc_t *)t->draw_dsc, t->opa);
            break;
        case LV_DRAW_TASK_TYPE_BORDER:
            draw_border_area(u, &t->area, &clip, (const lv_draw_border_dsc_t *)t->draw_dsc, t->opa);
            break;
        case LV_DRAW_TASK_TYPE_LINE:
            draw_line_task(u, &clip, (const lv_draw_line_dsc_t *)t->draw_dsc, t->opa);
            break;
        case LV_DRAW_TASK_TYPE_LABEL:
            draw_label_task(u, t, (const lv_draw_label_dsc_t *)t->draw_dsc);
            break;
        case LV_DRAW_TASK_TYPE_LETTER:
            draw_letter_task(u, t, (const lv_draw_letter_dsc_t *)t->draw_dsc);
            break;
        case LV_DRAW_TASK_TYPE_IMAGE:
            draw_image_task(u, &t->area, &clip, (const lv_draw_image_dsc_t *)t->draw_dsc, t->opa);
            break;
        default:
            /* Gracefully accept non-Phase-1 tasks so LVGL never stalls. */
            break;
    }
}

static int32_t openvg_evaluate(lv_draw_unit_t *draw_unit, lv_draw_task_t *task)
{
    (void)draw_unit;
    task->preference_score = 0u;
    task->preferred_draw_unit_id = Z8UI_DRAW_UNIT_ID_OPENVG;
    return 0;
}

static int32_t openvg_dispatch(lv_draw_unit_t *draw_unit, lv_layer_t *layer)
{
    z8ui_vg_draw_unit_t *u = (z8ui_vg_draw_unit_t *)draw_unit;
    lv_draw_task_t *t = lv_draw_get_next_available_task(layer, NULL, Z8UI_DRAW_UNIT_ID_OPENVG);
    if (!t) {
        return LV_DRAW_UNIT_IDLE;
    }

    t->state = LV_DRAW_TASK_STATE_IN_PROGRESS;
    t->draw_unit = draw_unit;
    u->task_act = t;

    execute_task(u, t);

    t->state = LV_DRAW_TASK_STATE_FINISHED;
    u->task_act = NULL;
    lv_draw_dispatch_request();
    return 1;
}

static int32_t openvg_delete(lv_draw_unit_t *draw_unit)
{
    z8ui_vg_draw_unit_t *u = (z8ui_vg_draw_unit_t *)draw_unit;
    if (u->vg) {
        z8ui_draw_openvg_release_vg(u, u->vg);
    }
    return 0;
}

z8ui_vg_draw_unit_t *z8ui_draw_openvg_init(void)
{
    z8ui_vg_draw_unit_t *u = (z8ui_vg_draw_unit_t *)lv_draw_create_unit(sizeof(z8ui_vg_draw_unit_t));
    if (!u) {
        return NULL;
    }
    u->base_unit.name = "OPENVG";
    u->base_unit.evaluate_cb = openvg_evaluate;
    u->base_unit.dispatch_cb = openvg_dispatch;
    u->base_unit.delete_cb = openvg_delete;
    return u;
}

int z8ui_draw_openvg_begin_frame(z8ui_vg_draw_unit_t *u,
                                 const z8ui_vg_ops_t *vg,
                                 int32_t vp_x, int32_t vp_y,
                                 int32_t vp_w, int32_t vp_h,
                                 int32_t surf_h)
{
    if (!u || !vg || vp_w <= 0 || vp_h <= 0) {
        return -1;
    }
    u->vg = vg;
    u->vp_x = vp_x;
    u->vp_y = vp_y;
    u->vp_w = vp_w;
    u->vp_h = vp_h;
    u->surf_h = (surf_h > 0) ? surf_h : (vp_y + vp_h);
    u->frame_error = 0u;
    u->scissor_saved = 0u;
    u->fill_paint_dirty = 0u;
    u->stroke_paint_dirty = 0u;

    /* Drain any prior error and snapshot all VG state we may touch. */
    if (vg->vgGetError) {
        (void)vg->vgGetError();
    }
    u->saved_matrix_mode = vg->vgGeti(Z8UI_VG_MATRIX_MODE);
    u->saved_fill_paint = vg->vgGetPaint(Z8UI_VG_FILL_PATH);
    u->saved_stroke_paint = vg->vgGetPaint(Z8UI_VG_STROKE_PATH);
    vg->vgGetfv(Z8UI_VG_STROKE_LINE_WIDTH, 1, &u->saved_stroke_width_f32);
    vg->vgGetfv(Z8UI_VG_STROKE_MITER_LIMIT, 1, &u->saved_stroke_miter_f32);
    u->saved_stroke_cap = vg->vgGeti(Z8UI_VG_STROKE_CAP_STYLE);
    u->saved_stroke_join = vg->vgGeti(Z8UI_VG_STROKE_JOIN_STYLE);
    u->saved_fill_rule = vg->vgGeti(Z8UI_VG_FILL_RULE);
    u->saved_image_mode = vg->vgGeti(Z8UI_VG_IMAGE_MODE);
    u->saved_scissoring = vg->vgGeti(Z8UI_VG_SCISSORING);
    if (vg->vgGetiv && vg->vgSetiv) {
        vg->vgGetiv(Z8UI_VG_SCISSOR_RECTS, 4, u->saved_scissor_rect);
        u->scissor_saved = 1u;
    }

    static const uint32_t ident[9] = {
        Z8UI_VG_F32_ONE, 0u, 0u,
        0u, Z8UI_VG_F32_ONE, 0u,
        0u, 0u, Z8UI_VG_F32_ONE,
    };
    vg->vgSeti(Z8UI_VG_MATRIX_MODE, Z8UI_VG_MATRIX_IMAGE);
    vg->vgGetMatrix(u->saved_image_mtx);
    vg->vgLoadMatrix(ident);
    vg->vgSeti(Z8UI_VG_MATRIX_MODE, Z8UI_VG_MATRIX_PATH);
    vg->vgGetMatrix(u->saved_path_mtx);
    vg->vgLoadMatrix(ident);
    vg->vgSeti(Z8UI_VG_FILL_RULE, Z8UI_VG_NON_ZERO);
    vg->vgSeti(Z8UI_VG_SCISSORING, 0);

    if (u->clear_transp && vg->vgClear && vg->vgSetfv && vg->vgGetfv) {
        uint32_t saved_cc[4] = { 0u, 0u, 0u, 0u };
        static const uint32_t k_transp[4] = { 0u, 0u, 0u, 0u };
        int32_t phys_w = (u->rot_deg == 90u || u->rot_deg == 270u) ? u->vp_h : u->vp_w;
        int32_t phys_h = (u->rot_deg == 90u || u->rot_deg == 270u) ? u->vp_w : u->vp_h;
        int32_t phys_y = u->surf_h - (u->vp_y + phys_h);
        vg->vgGetfv(Z8UI_VG_CLEAR_COLOR, 4, saved_cc);
        vg->vgSetfv(Z8UI_VG_CLEAR_COLOR, 4, k_transp);
        vg->vgClear(u->vp_x, phys_y, phys_w, phys_h);
        vg->vgSetfv(Z8UI_VG_CLEAR_COLOR, 4, saved_cc);
    }

    u->frame_active = 1u;
    record_vg_error(u);
    return (u->frame_error == 0u) ? 0 : -1;
}

/* The firmware destroys paints that are still set, and vgGetPaint() returns their dead
 * handles. Only fall back to the default paint (0u) on VG_BAD_HANDLE_ERROR (0x1000);
 * preserve any other OpenVG error in u->frame_error. When drain_fallback_err is zero,
 * any error from fallback vgSetPaint(0u) stays in the sticky VG error register and is
 * captured by the trailing record_vg_error(u) in end_frame(). */
static void restore_nonzero_paint(z8ui_vg_draw_unit_t *u, uint32_t paint,
                                  uint32_t paint_mode, int drain_fallback_err)
{
    const z8ui_vg_ops_t *vg = u->vg;
    vg->vgSetPaint(paint, paint_mode);
    if (!vg->vgGetError) {
        return;
    }
    uint32_t err = vg->vgGetError();
    if (err == Z8UI_VG_BAD_HANDLE_ERROR) {
        vg->vgSetPaint(0u, paint_mode);
        if (!drain_fallback_err) {
            return;
        }
        err = vg->vgGetError();
    }
    record_vg_error_code(u, err);
}

int z8ui_draw_openvg_end_frame(z8ui_vg_draw_unit_t *u)
{
    if (!u || !u->frame_active || !u->vg) {
        return -1;
    }
    const z8ui_vg_ops_t *vg = u->vg;

    int fill_nonzero = u->fill_paint_dirty && u->saved_fill_paint != 0u;
    int stroke_nonzero = u->stroke_paint_dirty && u->saved_stroke_paint != 0u;
    if (fill_nonzero || stroke_nonzero) {
        record_vg_error(u);
    }
    if (fill_nonzero) {
        restore_nonzero_paint(u, u->saved_fill_paint, Z8UI_VG_FILL_PATH, stroke_nonzero);
    }
    if (stroke_nonzero) {
        restore_nonzero_paint(u, u->saved_stroke_paint, Z8UI_VG_STROKE_PATH, 0);
    }
    /* Restore caller's default paint (0u) after all non-zero checks so an error here
     * cannot mask a subsequent dead-handle check under OpenVG sticky-error semantics. */
    if (u->fill_paint_dirty && u->saved_fill_paint == 0u) {
        vg->vgSetPaint(0u, Z8UI_VG_FILL_PATH);
    }
    if (u->stroke_paint_dirty && u->saved_stroke_paint == 0u) {
        vg->vgSetPaint(0u, Z8UI_VG_STROKE_PATH);
    }
    vg->vgSetfv(Z8UI_VG_STROKE_LINE_WIDTH, 1, &u->saved_stroke_width_f32);
    vg->vgSetfv(Z8UI_VG_STROKE_MITER_LIMIT, 1, &u->saved_stroke_miter_f32);
    vg->vgSeti(Z8UI_VG_STROKE_CAP_STYLE, u->saved_stroke_cap);
    vg->vgSeti(Z8UI_VG_STROKE_JOIN_STYLE, u->saved_stroke_join);
    vg->vgSeti(Z8UI_VG_FILL_RULE, u->saved_fill_rule);
    vg->vgSeti(Z8UI_VG_IMAGE_MODE, u->saved_image_mode);
    if (u->scissor_saved && vg->vgSetiv) {
        vg->vgSetiv(Z8UI_VG_SCISSOR_RECTS, 4, u->saved_scissor_rect);
    }
    vg->vgSeti(Z8UI_VG_SCISSORING, u->saved_scissoring);

    vg->vgSeti(Z8UI_VG_MATRIX_MODE, Z8UI_VG_MATRIX_IMAGE);
    vg->vgLoadMatrix(u->saved_image_mtx);
    vg->vgSeti(Z8UI_VG_MATRIX_MODE, Z8UI_VG_MATRIX_PATH);
    vg->vgLoadMatrix(u->saved_path_mtx);
    vg->vgSeti(Z8UI_VG_MATRIX_MODE, u->saved_matrix_mode);

    record_vg_error(u);
    u->frame_active = 0u;
    u->vg = NULL;
    return (u->frame_error == 0u) ? 0 : -1;
}

void z8ui_draw_openvg_release_vg(z8ui_vg_draw_unit_t *u, const z8ui_vg_ops_t *vg)
{
    if (!u || !vg) {
        return;
    }
    for (uint32_t i = 0u; i < Z8UI_VG_IMG_CACHE_SLOTS; ++i) {
        if (u->img_cache[i].used && u->img_cache[i].handle && vg->vgDestroyImage) {
            vg->vgDestroyImage(u->img_cache[i].handle);
        }
        u->img_cache[i].handle = 0u;
        u->img_cache[i].used = 0u;
    }
    if (u->scratch_path && vg->vgDestroyPath) {
        vg->vgDestroyPath(u->scratch_path);
        u->scratch_path = 0u;
    }
    if (u->fill_paint && vg->vgDestroyPaint) {
        vg->vgDestroyPaint(u->fill_paint);
        u->fill_paint = 0u;
    }
    if (u->stroke_paint && vg->vgDestroyPaint) {
        vg->vgDestroyPaint(u->stroke_paint);
        u->stroke_paint = 0u;
    }
    u->vg_handles_ready = 0u;
}

void z8ui_draw_openvg_detach_vg(z8ui_vg_draw_unit_t *u, z8ui_vg_detached_handles_t *out)
{
    if (!u || !out) {
        return;
    }
    for (uint32_t i = 0u; i < Z8UI_VG_IMG_CACHE_SLOTS; ++i) {
        if (u->img_cache[i].used && u->img_cache[i].handle) {
            if (out->image_count < Z8UI_VG_IMG_CACHE_SLOTS) {
                out->images[out->image_count++] = u->img_cache[i].handle;
            }
        }
        u->img_cache[i].handle = 0u;
        u->img_cache[i].used = 0u;
    }
    if (u->scratch_path) {
        if (out->path_count < 2u) {
            out->paths[out->path_count++] = u->scratch_path;
        }
        u->scratch_path = 0u;
    }
    if (u->fill_paint) {
        if (out->paint_count < 4u) {
            out->paints[out->paint_count++] = u->fill_paint;
        }
        u->fill_paint = 0u;
    }
    if (u->stroke_paint) {
        if (out->paint_count < 4u) {
            out->paints[out->paint_count++] = u->stroke_paint;
        }
        u->stroke_paint = 0u;
    }
    u->vg_handles_ready = 0u;
}

void z8ui_draw_openvg_destroy_detached(z8ui_vg_detached_handles_t *h, const z8ui_vg_ops_t *vg)
{
    if (!h || !vg) {
        return;
    }
    if (vg->vgDestroyImage) {
        uint32_t n = (h->image_count <= Z8UI_VG_IMG_CACHE_SLOTS) ? h->image_count : Z8UI_VG_IMG_CACHE_SLOTS;
        for (uint32_t i = 0u; i < n; ++i) {
            if (h->images[i]) {
                vg->vgDestroyImage(h->images[i]);
                h->images[i] = 0u;
            }
        }
    }
    h->image_count = 0u;
    if (vg->vgDestroyPath) {
        uint32_t n = (h->path_count <= 2u) ? h->path_count : 2u;
        for (uint32_t i = 0u; i < n; ++i) {
            if (h->paths[i]) {
                vg->vgDestroyPath(h->paths[i]);
                h->paths[i] = 0u;
            }
        }
    }
    h->path_count = 0u;
    if (vg->vgDestroyPaint) {
        uint32_t n = (h->paint_count <= 4u) ? h->paint_count : 4u;
        for (uint32_t i = 0u; i < n; ++i) {
            if (h->paints[i]) {
                vg->vgDestroyPaint(h->paints[i]);
                h->paints[i] = 0u;
            }
        }
    }
    h->paint_count = 0u;
}

void z8ui_draw_openvg_set_rotation(z8ui_vg_draw_unit_t *u, uint16_t rot_deg)
{
    if (!u) return;
    u->rot_deg = (rot_deg == 90u || rot_deg == 270u) ? rot_deg : 0u;
}

void z8ui_draw_openvg_set_clear_transparent(z8ui_vg_draw_unit_t *u, uint8_t enable)
{
    if (!u) return;
    u->clear_transp = enable ? 1u : 0u;
}

void z8ui_draw_openvg_invalidate_img(z8ui_vg_draw_unit_t *u, const z8ui_vg_ops_t *vg,
                                     const void *data_ptr)
{
    if (!u || !data_ptr) return;
    for (uint32_t i = 0u; i < Z8UI_VG_IMG_CACHE_SLOTS; ++i) {
        z8ui_vg_img_slot_t *s = &u->img_cache[i];
        if (s->used && s->kind == 2u && s->key_ptr == data_ptr) {
            if (vg && vg->vgDestroyImage && s->handle) {
                vg->vgDestroyImage(s->handle);
            }
            s->used = 0u;
            s->handle = 0u;
        }
    }
}

void z8ui_draw_openvg_get_stats(const z8ui_vg_draw_unit_t *u, z8ui_vg_stats_t *out)
{
    if (!u || !out) {
        return;
    }
    *out = u->stats;
}

void z8ui_draw_openvg_reset_stats(z8ui_vg_draw_unit_t *u)
{
    if (!u) {
        return;
    }
    lv_memzero(&u->stats, sizeof(u->stats));
}
