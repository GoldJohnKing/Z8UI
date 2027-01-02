/**
 * @file mock_vg.c
 * Stateful OpenVG 1.1 mock implementation.
 */
#include "mock_vg.h"
#include <string.h>

static mock_vg_state_t *g_vg = NULL;

static void mock_vg_set_error(uint32_t err)
{
    if (g_vg->error == 0u) {
        g_vg->error = err;
    }
}

static int coords_per_segment(uint8_t seg)
{
    switch (seg & 0xFEu) {
        case 0x00u: return 0; /* CLOSE_PATH */
        case 0x02u: return 2; /* MOVE_TO */
        case 0x04u: return 2; /* LINE_TO */
        case 0x06u: return 1; /* HLINE_TO */
        case 0x08u: return 1; /* VLINE_TO */
        case 0x0Au: return 4; /* QUAD_TO */
        case 0x0Cu: return 6; /* CUBIC_TO */
        case 0x14u: return 5; /* SCCWARC_TO */
        case 0x16u: return 5; /* SCWARC_TO */
        default:    return 0;
    }
}

void mock_vg_init(mock_vg_state_t *st)
{
    memset(st, 0, sizeof(*st));
    st->matrix_mode = Z8UI_VG_MATRIX_PATH;
    st->path_mtx[0] = Z8UI_VG_F32_ONE;
    st->path_mtx[4] = Z8UI_VG_F32_ONE;
    st->path_mtx[8] = Z8UI_VG_F32_ONE;
    st->image_mtx[0] = Z8UI_VG_F32_ONE;
    st->image_mtx[4] = Z8UI_VG_F32_ONE;
    st->image_mtx[8] = Z8UI_VG_F32_ONE;
    st->stroke_width_f32 = z8ui_i32_to_f32(3);
    st->stroke_miter_f32 = z8ui_i32_to_f32(4);
    st->stroke_cap = Z8UI_VG_CAP_SQUARE;
    st->stroke_join = Z8UI_VG_JOIN_BEVEL;
    st->fill_rule = Z8UI_VG_EVEN_ODD;
    st->image_mode = Z8UI_VG_DRAW_IMAGE_NORMAL;
    st->image_quality = 1;
    st->blend_mode = Z8UI_VG_BLEND_SRC_OVER;
    st->scissor_rect[0] = 11;
    st->scissor_rect[1] = 22;
    st->scissor_rect[2] = 333;
    st->scissor_rect[3] = 444;
    /* Reserve sentinel paint handle 1 as caller's pre-existing default paint. */
    st->paint_alive[1] = 1u;
    st->fill_paint = 1u;
    st->stroke_paint = 1u;
}

void mock_vg_bind(mock_vg_state_t *st)
{
    g_vg = st;
}

void mock_vg_reset_draws(mock_vg_state_t *st)
{
    st->draw_count = 0u;
    st->total_draw_path = 0u;
    st->total_draw_image = 0u;
    st->total_vg_calls = 0u;
}

uint32_t mock_vg_create_path_f32(uintptr_t raw_fn)
{
    (void)raw_fn;
    ++g_vg->total_vg_calls;
    for (uint32_t h = 1u; h < MOCK_VG_MAX_HANDLES; ++h) {
        if (!g_vg->path_alive[h]) {
            g_vg->path_alive[h] = 1u;
            g_vg->path_num_segs[h] = 0;
            g_vg->path_num_coords[h] = 0;
            ++g_vg->live_paths;
            ++g_vg->total_create_path;
            return h;
        }
    }
    mock_vg_set_error(0x1002u);
    return 0u;
}

void mock_vg_clear_path(uint32_t path, uint32_t caps)
{
    (void)caps;
    ++g_vg->total_vg_calls;
    if (path == 0u || path >= MOCK_VG_MAX_HANDLES || !g_vg->path_alive[path]) {
        ++g_vg->invalid_handle_errs;
        mock_vg_set_error(0x1000u);
        return;
    }
    g_vg->path_num_segs[path] = 0;
    g_vg->path_num_coords[path] = 0;
}

void mock_vg_destroy_path(uint32_t path)
{
    ++g_vg->total_vg_calls;
    if (path == 0u || path >= MOCK_VG_MAX_HANDLES || !g_vg->path_alive[path]) {
        ++g_vg->invalid_handle_errs;
        mock_vg_set_error(0x1000u);
        return;
    }
    g_vg->path_alive[path] = 0u;
    --g_vg->live_paths;
}

void mock_vg_append_path_data(uint32_t path, int32_t num_segs,
                              const uint8_t *segs, const void *coords)
{
    ++g_vg->total_vg_calls;
    if (path == 0u || path >= MOCK_VG_MAX_HANDLES || !g_vg->path_alive[path]) {
        ++g_vg->invalid_handle_errs;
        mock_vg_set_error(0x1000u);
        return;
    }
    const uint32_t *cf = (const uint32_t *)coords;
    int32_t ci = 0;
    for (int32_t i = 0; i < num_segs; ++i) {
        if (g_vg->path_num_segs[path] < (int32_t)MOCK_VG_MAX_SEGS) {
            g_vg->path_segs[path][g_vg->path_num_segs[path]++] = segs[i];
        }
        int nc = coords_per_segment(segs[i]);
        for (int k = 0; k < nc; ++k) {
            if (g_vg->path_num_coords[path] < (int32_t)MOCK_VG_MAX_COORDS) {
                g_vg->path_coords[path][g_vg->path_num_coords[path]++] = cf[ci];
            }
            ++ci;
        }
    }
}

void mock_vg_draw_path(uint32_t path, uint32_t paint_modes)
{
    ++g_vg->total_vg_calls;
    if (path == 0u || path >= MOCK_VG_MAX_HANDLES || !g_vg->path_alive[path]) {
        ++g_vg->invalid_handle_errs;
        mock_vg_set_error(0x1000u);
        return;
    }
    ++g_vg->total_draw_path;
    if (g_vg->draw_count < MOCK_VG_MAX_DRAWS) {
        mock_vg_draw_rec_t *r = &g_vg->draws[g_vg->draw_count++];
        memset(r, 0, sizeof(*r));
        r->kind = 1u;
        r->paint_modes = paint_modes;
        r->num_segs = g_vg->path_num_segs[path];
        memcpy(r->segs, g_vg->path_segs[path], (size_t)r->num_segs);
        r->num_coords = g_vg->path_num_coords[path];
        memcpy(r->coords_f32, g_vg->path_coords[path], (size_t)r->num_coords * sizeof(uint32_t));
        if (g_vg->fill_paint < MOCK_VG_MAX_HANDLES) {
            memcpy(r->fill_rgba_f32, g_vg->paint_rgba[g_vg->fill_paint], sizeof(r->fill_rgba_f32));
        }
        if (g_vg->stroke_paint < MOCK_VG_MAX_HANDLES) {
            memcpy(r->stroke_rgba_f32, g_vg->paint_rgba[g_vg->stroke_paint], sizeof(r->stroke_rgba_f32));
        }
        r->stroke_width_f32 = g_vg->stroke_width_f32;
        r->stroke_cap = g_vg->stroke_cap;
        r->scissoring = g_vg->scissoring;
        memcpy(r->scissor_rect, g_vg->scissor_rect, sizeof(r->scissor_rect));
    }
}

uint32_t mock_vg_create_paint(void)
{
    ++g_vg->total_vg_calls;
    for (uint32_t h = 2u; h < MOCK_VG_MAX_HANDLES; ++h) {
        if (!g_vg->paint_alive[h]) {
            g_vg->paint_alive[h] = 1u;
            memset(g_vg->paint_rgba[h], 0, sizeof(g_vg->paint_rgba[h]));
            g_vg->paint_type[h] = Z8UI_VG_PAINT_TYPE_COLOR;
            ++g_vg->live_paints;
            ++g_vg->total_create_paint;
            return h;
        }
    }
    mock_vg_set_error(0x1002u);
    return 0u;
}

void mock_vg_destroy_paint(uint32_t paint)
{
    ++g_vg->total_vg_calls;
    if (paint < 2u || paint >= MOCK_VG_MAX_HANDLES || !g_vg->paint_alive[paint]) {
        ++g_vg->invalid_handle_errs;
        mock_vg_set_error(0x1000u);
        return;
    }
    g_vg->paint_alive[paint] = 0u;
    --g_vg->live_paints;
}

void mock_vg_set_paint(uint32_t paint, uint32_t paint_modes)
{
    ++g_vg->total_vg_calls;
    if (paint >= MOCK_VG_MAX_HANDLES || (paint != 0u && !g_vg->paint_alive[paint])) {
        ++g_vg->invalid_handle_errs;
        mock_vg_set_error(0x1000u);
        return;
    }
    if (paint_modes & Z8UI_VG_FILL_PATH) g_vg->fill_paint = paint;
    if (paint_modes & Z8UI_VG_STROKE_PATH) g_vg->stroke_paint = paint;
}

uint32_t mock_vg_get_paint(uint32_t paint_mode)
{
    ++g_vg->total_vg_calls;
    if (paint_mode == Z8UI_VG_STROKE_PATH) return g_vg->stroke_paint;
    return g_vg->fill_paint;
}

void mock_vg_set_parameteri(uint32_t obj, uint32_t param, int32_t val)
{
    ++g_vg->total_vg_calls;
    if (obj == 0u || obj >= MOCK_VG_MAX_HANDLES || !g_vg->paint_alive[obj]) {
        ++g_vg->invalid_handle_errs;
        mock_vg_set_error(0x1000u);
        return;
    }
    if (param == Z8UI_VG_PAINT_TYPE) {
        g_vg->paint_type[obj] = val;
    }
}

void mock_vg_set_parameterfv(uint32_t obj, uint32_t param, int32_t cnt, const void *vals)
{
    ++g_vg->total_vg_calls;
    if (obj == 0u || obj >= MOCK_VG_MAX_HANDLES || !g_vg->paint_alive[obj]) {
        ++g_vg->invalid_handle_errs;
        mock_vg_set_error(0x1000u);
        return;
    }
    if (param == Z8UI_VG_PAINT_COLOR && cnt == 4) {
        memcpy(g_vg->paint_rgba[obj], vals, 16u);
    }
}

uint32_t mock_vg_create_image(uint32_t fmt, int32_t w, int32_t h, uint32_t quality)
{
    (void)fmt;
    (void)quality;
    ++g_vg->total_vg_calls;
    if (w <= 0 || h <= 0) {
        mock_vg_set_error(0x1001u);
        return 0u;
    }
    for (uint32_t hnd = 1u; hnd < MOCK_VG_MAX_HANDLES; ++hnd) {
        if (!g_vg->image_alive[hnd]) {
            g_vg->image_alive[hnd] = 1u;
            g_vg->image_w[hnd] = w;
            g_vg->image_h[hnd] = h;
            g_vg->image_uploads[hnd] = 0u;
            ++g_vg->live_images;
            ++g_vg->total_create_image;
            return hnd;
        }
    }
    mock_vg_set_error(0x1002u);
    return 0u;
}

void mock_vg_destroy_image(uint32_t img)
{
    ++g_vg->total_vg_calls;
    if (img == 0u || img >= MOCK_VG_MAX_HANDLES || !g_vg->image_alive[img]) {
        ++g_vg->invalid_handle_errs;
        mock_vg_set_error(0x1000u);
        return;
    }
    g_vg->image_alive[img] = 0u;
    --g_vg->live_images;
}

void mock_vg_image_sub_data(uint32_t img, const void *data, int32_t stride,
                            uint32_t fmt, int32_t x, int32_t y, int32_t w, int32_t h)
{
    (void)data;
    (void)stride;
    (void)fmt;
    ++g_vg->total_vg_calls;
    if (img == 0u || img >= MOCK_VG_MAX_HANDLES || !g_vg->image_alive[img]) {
        ++g_vg->invalid_handle_errs;
        mock_vg_set_error(0x1000u);
        return;
    }
    if (x < 0 || y < 0 || w <= 0 || h <= 0 ||
        x + w > g_vg->image_w[img] || y + h > g_vg->image_h[img]) {
        mock_vg_set_error(0x1001u);
        return;
    }
    ++g_vg->image_uploads[img];
    ++g_vg->total_subdata_calls;
}

void mock_vg_draw_image(uint32_t img)
{
    ++g_vg->total_vg_calls;
    if (img == 0u || img >= MOCK_VG_MAX_HANDLES || !g_vg->image_alive[img]) {
        ++g_vg->invalid_handle_errs;
        mock_vg_set_error(0x1000u);
        return;
    }
    ++g_vg->total_draw_image;
    if (g_vg->draw_count < MOCK_VG_MAX_DRAWS) {
        mock_vg_draw_rec_t *r = &g_vg->draws[g_vg->draw_count++];
        memset(r, 0, sizeof(*r));
        r->kind = 2u;
        r->image_handle = img;
        r->image_mode = g_vg->image_mode;
        memcpy(r->image_mtx_f32, g_vg->image_mtx, sizeof(r->image_mtx_f32));
        if (g_vg->fill_paint < MOCK_VG_MAX_HANDLES) {
            memcpy(r->fill_rgba_f32, g_vg->paint_rgba[g_vg->fill_paint], sizeof(r->fill_rgba_f32));
        }
        r->scissoring = g_vg->scissoring;
        memcpy(r->scissor_rect, g_vg->scissor_rect, sizeof(r->scissor_rect));
    }
}

uint32_t mock_vg_get_error(void)
{
    ++g_vg->total_vg_calls;
    uint32_t e = g_vg->error;
    g_vg->error = 0u;
    return e;
}

void mock_vg_seti(uint32_t param, int32_t val)
{
    ++g_vg->total_vg_calls;
    switch (param) {
        case Z8UI_VG_MATRIX_MODE:       g_vg->matrix_mode = val; break;
        case Z8UI_VG_FILL_RULE:         g_vg->fill_rule = val; break;
        case Z8UI_VG_IMAGE_QUALITY:     g_vg->image_quality = val; break;
        case Z8UI_VG_BLEND_MODE:        g_vg->blend_mode = val; break;
        case Z8UI_VG_IMAGE_MODE:        g_vg->image_mode = val; break;
        case Z8UI_VG_STROKE_CAP_STYLE:  g_vg->stroke_cap = val; break;
        case Z8UI_VG_STROKE_JOIN_STYLE: g_vg->stroke_join = val; break;
        case Z8UI_VG_MASKING:           g_vg->masking = val; break;
        case Z8UI_VG_SCISSORING:        g_vg->scissoring = val; break;
        case Z8UI_VG_COLOR_TRANSFORM:   g_vg->color_transform = val; break;
        default: break;
    }
}

uint32_t mock_vg_geti(uint32_t param)
{
    ++g_vg->total_vg_calls;
    switch (param) {
        case Z8UI_VG_MATRIX_MODE:       return (uint32_t)g_vg->matrix_mode;
        case Z8UI_VG_FILL_RULE:         return (uint32_t)g_vg->fill_rule;
        case Z8UI_VG_IMAGE_QUALITY:     return (uint32_t)g_vg->image_quality;
        case Z8UI_VG_BLEND_MODE:        return (uint32_t)g_vg->blend_mode;
        case Z8UI_VG_IMAGE_MODE:        return (uint32_t)g_vg->image_mode;
        case Z8UI_VG_STROKE_CAP_STYLE:  return (uint32_t)g_vg->stroke_cap;
        case Z8UI_VG_STROKE_JOIN_STYLE: return (uint32_t)g_vg->stroke_join;
        case Z8UI_VG_MASKING:           return (uint32_t)g_vg->masking;
        case Z8UI_VG_SCISSORING:        return (uint32_t)g_vg->scissoring;
        case Z8UI_VG_COLOR_TRANSFORM:   return (uint32_t)g_vg->color_transform;
        default: return 0u;
    }
}

void mock_vg_setfv(uint32_t param, int32_t cnt, const void *vals)
{
    const uint32_t *u = (const uint32_t *)vals;
    ++g_vg->total_vg_calls;
    if (param == Z8UI_VG_STROKE_LINE_WIDTH && cnt == 1) {
        g_vg->stroke_width_f32 = u[0];
    } else if (param == Z8UI_VG_STROKE_MITER_LIMIT && cnt == 1) {
        g_vg->stroke_miter_f32 = u[0];
    } else if (param == Z8UI_VG_CLEAR_COLOR && cnt == 4) {
        memcpy(g_vg->clear_color, u, 16u);
    }
}

void mock_vg_getfv(uint32_t param, int32_t cnt, void *vals)
{
    uint32_t *u = (uint32_t *)vals;
    ++g_vg->total_vg_calls;
    if (param == Z8UI_VG_STROKE_LINE_WIDTH && cnt == 1) {
        u[0] = g_vg->stroke_width_f32;
    } else if (param == Z8UI_VG_STROKE_MITER_LIMIT && cnt == 1) {
        u[0] = g_vg->stroke_miter_f32;
    } else if (param == Z8UI_VG_CLEAR_COLOR && cnt == 4) {
        memcpy(u, g_vg->clear_color, 16u);
    }
}

void mock_vg_setiv(uint32_t param, int32_t cnt, const int32_t *vals)
{
    ++g_vg->total_vg_calls;
    if (param == Z8UI_VG_SCISSOR_RECTS && cnt == 4) {
        memcpy(g_vg->scissor_rect, vals, 16u);
    }
}

void mock_vg_getiv(uint32_t param, int32_t cnt, int32_t *vals)
{
    ++g_vg->total_vg_calls;
    if (param == Z8UI_VG_SCISSOR_RECTS && cnt == 4) {
        memcpy(vals, g_vg->scissor_rect, 16u);
    }
}

void mock_vg_load_matrix(const void *m)
{
    ++g_vg->total_vg_calls;
    if (g_vg->matrix_mode == Z8UI_VG_MATRIX_IMAGE) {
        memcpy(g_vg->image_mtx, m, 36u);
    } else {
        memcpy(g_vg->path_mtx, m, 36u);
    }
}

void mock_vg_get_matrix(void *m)
{
    ++g_vg->total_vg_calls;
    if (g_vg->matrix_mode == Z8UI_VG_MATRIX_IMAGE) {
        memcpy(m, g_vg->image_mtx, 36u);
    } else {
        memcpy(m, g_vg->path_mtx, 36u);
    }
}

void mock_vg_clear(int32_t x, int32_t y, int32_t w, int32_t h)
{
    if (g_vg) ++g_vg->clear_calls;
    (void)x; (void)y; (void)w; (void)h;
    ++g_vg->total_vg_calls;
}

void mock_vg_fill_ops(z8ui_vg_ops_t *ops, int enable_scissor_iv)
{
    memset(ops, 0, sizeof(*ops));
    ops->create_path_f32  = mock_vg_create_path_f32;
    ops->vgClearPath      = mock_vg_clear_path;
    ops->vgDestroyPath    = mock_vg_destroy_path;
    ops->vgAppendPathData = mock_vg_append_path_data;
    ops->vgDrawPath       = mock_vg_draw_path;
    ops->vgCreatePaint    = mock_vg_create_paint;
    ops->vgDestroyPaint   = mock_vg_destroy_paint;
    ops->vgSetPaint       = mock_vg_set_paint;
    ops->vgGetPaint       = mock_vg_get_paint;
    ops->vgSetParameteri  = mock_vg_set_parameteri;
    ops->vgSetParameterfv = mock_vg_set_parameterfv;
    ops->vgCreateImage    = mock_vg_create_image;
    ops->vgDestroyImage   = mock_vg_destroy_image;
    ops->vgImageSubData   = mock_vg_image_sub_data;
    ops->vgDrawImage      = mock_vg_draw_image;
    ops->vgGetError       = mock_vg_get_error;
    ops->vgSeti           = mock_vg_seti;
    ops->vgGeti           = mock_vg_geti;
    ops->vgSetfv          = mock_vg_setfv;
    ops->vgGetfv          = mock_vg_getfv;
    ops->vgLoadMatrix     = mock_vg_load_matrix;
    ops->vgGetMatrix      = mock_vg_get_matrix;
    ops->vgClear          = mock_vg_clear;
    if (enable_scissor_iv) {
        ops->vgSetiv = mock_vg_setiv;
        ops->vgGetiv = mock_vg_getiv;
    }
}
