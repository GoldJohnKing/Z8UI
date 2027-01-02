/**
 * @file test_z8ui_openvg.c
 * Host ASan+UBSan verification of LVGL 9.6.1 freestanding port and OpenVG Draw Unit.
 */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "z8ui_port.h"
#include "z8ui_font.h"
#include "mock_vg.h"

static uint32_t g_now_ms = 1000u;
static uint32_t test_clock_ms(void) { return g_now_ms; }

static float bits_to_f32(uint32_t b)
{
    float f;
    memcpy(&f, &b, sizeof(f));
    return f;
}

static void assert_vg_state_eq(const mock_vg_state_t *before, const mock_vg_state_t *after)
{
    assert(before->matrix_mode == after->matrix_mode);
    assert(memcmp(before->path_mtx, after->path_mtx, sizeof(before->path_mtx)) == 0);
    assert(memcmp(before->image_mtx, after->image_mtx, sizeof(before->image_mtx)) == 0);
    assert(before->fill_paint == after->fill_paint);
    assert(before->stroke_paint == after->stroke_paint);
    assert(before->stroke_width_f32 == after->stroke_width_f32);
    assert(before->stroke_miter_f32 == after->stroke_miter_f32);
    assert(before->stroke_cap == after->stroke_cap);
    assert(before->stroke_join == after->stroke_join);
    assert(before->fill_rule == after->fill_rule);
    assert(before->image_mode == after->image_mode);
    assert(before->scissoring == after->scissoring);
    assert(memcmp(before->scissor_rect, after->scissor_rect, sizeof(before->scissor_rect)) == 0);
    assert(after->error == 0u);
    assert(after->invalid_handle_errs == 0u);
}

static void test_float_helpers(void)
{
    assert(bits_to_f32(z8ui_i32_to_f32(0)) == 0.0f);
    assert(bits_to_f32(z8ui_i32_to_f32(640)) == 640.0f);
    assert(bits_to_f32(z8ui_i32_to_f32(-42)) == -42.0f);
    assert(bits_to_f32(z8ui_half_i32_to_f32(1)) == 0.5f);
    assert(bits_to_f32(z8ui_half_i32_to_f32(3)) == 1.5f);
    assert(bits_to_f32(z8ui_half_i32_to_f32(-5)) == -2.5f);
    assert(fabsf(bits_to_f32(z8ui_u8_norm_to_f32(0)) - 0.0f) < 1e-6f);
    assert(fabsf(bits_to_f32(z8ui_u8_norm_to_f32(255)) - 1.0f) < 1e-6f);
    assert(fabsf(bits_to_f32(z8ui_u8_norm_to_f32(128)) - (128.0f / 255.0f)) < 1e-5f);
    assert(fabsf(bits_to_f32(z8ui_ratio_to_f32(3, 2)) - 1.5f) < 1e-6f);
    assert(fabsf(bits_to_f32(z8ui_ratio_to_f32(1, 4)) - 0.25f) < 1e-6f);
    printf("[PASS] integer IEEE-754 float-bit helpers\n");
}

static void run_scene_suite(int enable_scissor_iv)
{
    mock_vg_state_t vg_st;
    mock_vg_init(&vg_st);
    mock_vg_bind(&vg_st);

    z8ui_vg_ops_t ops;
    mock_vg_fill_ops(&ops, enable_scissor_iv);

    uint8_t *pool = (uint8_t *)malloc(LV_MEM_SIZE);
    assert(pool != NULL);
    z8ui_context_t *ctx = (z8ui_context_t *)malloc(sizeof(*ctx));
    assert(ctx != NULL);

    assert(z8ui_init(ctx, pool, LV_MEM_SIZE, 640u, 480u, test_clock_ms) == 0);

    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x101418), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    /* Rounded card with border. */
    lv_obj_t *card = lv_obj_create(scr);
    lv_obj_set_pos(card, 40, 30);
    lv_obj_set_size(card, 240, 80);
    lv_obj_set_style_radius(card, 12, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x204060), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_set_style_border_opa(card, LV_OPA_COVER, 0);

    /* Label inside card (repeated letters 'L' and 'T' exercise glyph cache). */
    lv_obj_t *lbl = lv_label_create(card);
    lv_label_set_text(lbl, "LUT TEST");
    lv_obj_set_style_text_color(lbl, lv_color_hex(0xF0F0F0), 0);
    lv_obj_align(lbl, LV_ALIGN_LEFT_MID, 8, 0);

    /* Line primitive. */
    static const lv_point_precise_t line_pts[2] = { {40, 140}, {280, 140} };
    lv_obj_t *line = lv_line_create(scr);
    lv_line_set_points(line, line_pts, 2);
    lv_obj_set_style_line_color(line, lv_color_hex(0x00FF80), 0);
    lv_obj_set_style_line_width(line, 3, 0);
    lv_obj_set_style_line_rounded(line, true, 0);

    /* Image primitive (4x4 ARGB8888). */
    static const uint8_t px_4x4[4 * 4 * 4] = {
        0x10,0x20,0x30,0xFF, 0x10,0x20,0x30,0xFF, 0x10,0x20,0x30,0xFF, 0x10,0x20,0x30,0xFF,
        0x10,0x20,0x30,0xFF, 0x10,0x20,0x30,0xFF, 0x10,0x20,0x30,0xFF, 0x10,0x20,0x30,0xFF,
        0x10,0x20,0x30,0xFF, 0x10,0x20,0x30,0xFF, 0x10,0x20,0x30,0xFF, 0x10,0x20,0x30,0xFF,
        0x10,0x20,0x30,0xFF, 0x10,0x20,0x30,0xFF, 0x10,0x20,0x30,0xFF, 0x10,0x20,0x30,0xFF,
    };
    static const lv_image_dsc_t img_dsc = {
        .header = {
            .magic = LV_IMAGE_HEADER_MAGIC,
            .cf = LV_COLOR_FORMAT_ARGB8888,
            .w = 4,
            .h = 4,
            .stride = 16,
        },
        .data_size = sizeof(px_4x4),
        .data = px_4x4,
    };
    lv_obj_t *img = lv_image_create(scr);
    lv_image_set_src(img, &img_dsc);
    lv_obj_set_pos(img, 300, 30);

    /* Phase 1: update() MUST NOT flush or make any OpenVG calls. */
    g_now_ms += 16u;
    (void)z8ui_update(ctx);
    assert(ctx->flush_count == 0u);
    assert(vg_st.total_vg_calls == 0u);

    /* Snapshot VG state before paint(). */
    mock_vg_state_t before = vg_st;

    /* Phase 2: paint() renders entire scene in a single pass. */
    assert(z8ui_paint(ctx, &ops, 10, 20, 640, 480, 520) == 0);
    assert(ctx->flush_count == 1u);
    assert_vg_state_eq(&before, &vg_st);

    z8ui_vg_stats_t st1;
    z8ui_draw_openvg_get_stats(ctx->draw_unit, &st1);
    assert(st1.fill_tasks >= 2u);
    assert(st1.border_tasks >= 1u);
    assert(st1.line_tasks == 1u);
    assert(st1.label_tasks >= 1u);
    assert(st1.image_tasks == 1u);
    assert(st1.vg_errors == 0u);

    /* Verify at least one rounded-rect fill emitted VG_SCCWARC_TO_ABS segments
     * and that Y-flip mapped LVGL top-left (y=30..110 inside vp_y=20, surf_h=520)
     * to OpenVG bottom=390, top=470. */
    int saw_fill_image = 0;
    int saw_line_round_cap = 0;
    int saw_normal_image = 0;
    int saw_scissor = 0;
    for (uint32_t i = 0u; i < vg_st.draw_count; ++i) {
        const mock_vg_draw_rec_t *r = &vg_st.draws[i];
        if (r->kind == 2u && r->image_mode == Z8UI_VG_DRAW_IMAGE_NORMAL) {
            saw_normal_image = 1;
            if (fabsf(bits_to_f32(r->image_mtx_f32[7]) - 391.0f) < 0.01f) {
                saw_fill_image = 1;
            }
        }
        if (r->kind == 1u && (r->paint_modes & Z8UI_VG_STROKE_PATH) &&
            r->stroke_cap == Z8UI_VG_CAP_ROUND) {
            saw_line_round_cap = 1;
        }
        if (r->scissoring == 1) {
            saw_scissor = 1;
        }
    }
    assert(saw_fill_image == 1);
    assert(saw_line_round_cap == 1);
    assert(saw_normal_image == 1);
    assert(saw_scissor == (enable_scissor_iv ? 1 : 0));

    /* Clean frame: second paint() with no dirty areas MUST emit zero VG calls. */
    mock_vg_reset_draws(&vg_st);
    assert(z8ui_paint(ctx, &ops, 10, 20, 640, 480, 520) == 0);
    assert(ctx->flush_count == 1u);
    assert(vg_st.total_vg_calls == 0u);

    /* Forced repaint (simulating native overwrite): persistent VGImage cache
     * MUST hit 100% with ZERO new vgCreateImage / vgImageSubData calls. */
    uint32_t creates_before = vg_st.total_create_image;
    uint32_t subdata_before = vg_st.total_subdata_calls;
    z8ui_invalidate_all(ctx);
    assert(z8ui_paint(ctx, &ops, 10, 20, 640, 480, 520) == 0);
    assert(ctx->flush_count == 2u);
    assert(vg_st.total_create_image == creates_before);
    assert(vg_st.total_subdata_calls == subdata_before);
    assert_vg_state_eq(&before, &vg_st);

    /* Verify cache hits increased on second repaint. */
    z8ui_vg_stats_t st2;
    z8ui_draw_openvg_get_stats(ctx->draw_unit, &st2);
    assert(st2.cache_hits > st1.cache_hits);

    /* Teardown: release VG resources and deinit LVGL -> ZERO leaked handles. */
    z8ui_release_vg(ctx, &ops);
    assert(vg_st.live_paths == 0u);
    assert(vg_st.live_paints == 0u);
    assert(vg_st.live_images == 0u);
    assert(vg_st.invalid_handle_errs == 0u);

    z8ui_deinit(ctx);
    free(ctx);
    free(pool);
    printf("[PASS] OpenVG Draw Unit suite (scissor_iv=%d, cached_imgs=%u, hits=%u->%u)\n",
           enable_scissor_iv, creates_before, st1.cache_hits, st2.cache_hits);
}

static bool custom_prov_dsc(void *ud, uint32_t cp,
                            uint16_t *adv, uint16_t *bw, uint16_t *bh,
                            int16_t *ox, int16_t *oy)
{
    uint32_t *hits = (uint32_t *)ud;
    if (cp == 0x4E2Du) { /* U+4E2D ('中') */
        ++(*hits);
        *adv = 18u; *bw = 16u; *bh = 16u; *ox = 1; *oy = 0;
        return true;
    }
    return false;
}

static bool custom_prov_rast(void *ud, uint32_t cp,
                             uint8_t *dst, uint32_t stride,
                             uint16_t bw, uint16_t bh)
{
    (void)ud;
    if (cp != 0x4E2Du) return false;
    for (uint16_t y = 0u; y < bh; ++y) {
        memset(dst + (uint32_t)y * stride, 0xCC, bw);
    }
    return true;
}

static void test_font_provider_and_lru_eviction(void)
{
    mock_vg_state_t vg_st;
    mock_vg_init(&vg_st);
    mock_vg_bind(&vg_st);
    z8ui_vg_ops_t ops;
    mock_vg_fill_ops(&ops, 1);

    uint8_t *pool = (uint8_t *)malloc(LV_MEM_SIZE);
    z8ui_context_t *ctx = (z8ui_context_t *)malloc(sizeof(*ctx));
    assert(pool && ctx);
    assert(z8ui_init(ctx, pool, LV_MEM_SIZE, 640u, 480u, test_clock_ms) == 0);

    /* Custom CJK/outline font provider plugs into z8ui_font without touching Draw Unit. */
    uint32_t prov_calls = 0u;
    z8ui_font_provider_t prov = {
        .get_glyph_dsc = custom_prov_dsc,
        .rasterize_a8 = custom_prov_rast,
        .user_data = &prov_calls,
    };
    lv_font_t custom_font;
    z8ui_font_init_with_provider(&custom_font, &prov, 20, 2);

    lv_obj_t *scr = lv_screen_active();
    lv_obj_t *cjk_lbl = lv_label_create(scr);
    lv_obj_set_style_text_font(cjk_lbl, &custom_font, 0);
    lv_label_set_text(cjk_lbl, "\xE4\xB8\xAD"); /* UTF-8 U+4E2D */
    lv_obj_set_pos(cjk_lbl, 10, 10);

    /* Render > Z8UI_VG_IMG_CACHE_SLOTS (320) distinct (glyph, color) entries
     * across 4 tinted labels to exercise LRU cache eviction cleanly. */
    const uint32_t palette[4] = { 0xFFFFFFu, 0xF0B429u, 0x7CC4FAu, 0xCCCCCCu };
    for (int ci = 0; ci < 4; ++ci) {
        lv_obj_t *many_lbl = lv_label_create(scr);
        lv_obj_set_style_text_color(many_lbl, lv_color_hex(palette[ci]), 0);
        lv_label_set_text(many_lbl,
            "!\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ"
            "[\\]^_`abcdefghijklmnopqrstuvwxyz");
        lv_obj_set_width(many_lbl, 600);
        lv_obj_set_pos(many_lbl, 10, 36 + ci * 88);
    }

    assert(z8ui_paint(ctx, &ops, 0, 0, 640, 480, 480) == 0);
    assert(prov_calls > 0u);
    assert(vg_st.live_images <= Z8UI_VG_IMG_CACHE_SLOTS);
    z8ui_vg_stats_t st;
    z8ui_draw_openvg_get_stats(ctx->draw_unit, &st);
    assert(st.cache_evictions > 0u);
    assert(st.vg_errors == 0u);

    z8ui_release_vg(ctx, &ops);
    assert(vg_st.live_paths == 0u && vg_st.live_paints == 0u && vg_st.live_images == 0u);
    assert(vg_st.invalid_handle_errs == 0u);

    z8ui_deinit(ctx);
    free(ctx);
    free(pool);
    printf("[PASS] custom font provider + VGImage LRU eviction (evictions=%u, 0 leaks)\n",
           st.cache_evictions);
}

static mock_vg_state_t *g_err_inject_vg = NULL;
static uint32_t g_err_inject_target_paint = 0u;
static uint32_t g_err_inject_target_mode = 0u; /* 0 = any */
static uint32_t g_err_inject_code = 0u;
static uint32_t g_err_inject_zero_code = 0u;
static uint32_t g_err_inject_zero_mode = 0u; /* 0 = any */
static uint32_t g_err_inject_render_code = 0u;
static uint32_t g_err_inject_triggered = 0u;
static uint32_t g_err_inject_fallback_calls = 0u;

static void inject_sticky_error(uint32_t err)
{
    if (g_err_inject_vg && err != 0u && g_err_inject_vg->error == 0u) {
        g_err_inject_vg->error = err;
    }
}

static void mock_vg_set_paint_inject_err(uint32_t paint, uint32_t paint_modes)
{
    if (g_err_inject_vg && g_err_inject_code != 0u &&
        paint == g_err_inject_target_paint &&
        (g_err_inject_target_mode == 0u || (paint_modes & g_err_inject_target_mode) != 0u)) {
        ++g_err_inject_triggered;
        inject_sticky_error(g_err_inject_code);
        return;
    }
    if (paint == 0u) {
        if (g_err_inject_triggered > 0u) {
            ++g_err_inject_fallback_calls;
        }
        if (g_err_inject_vg && g_err_inject_zero_code != 0u &&
            (g_err_inject_zero_mode == 0u || (paint_modes & g_err_inject_zero_mode) != 0u)) {
            inject_sticky_error(g_err_inject_zero_code);
            return;
        }
    }
    mock_vg_set_paint(paint, paint_modes);
}

static void mock_vg_draw_path_inject_err(uint32_t path, uint32_t paint_modes)
{
    mock_vg_draw_path(path, paint_modes);
    if (g_err_inject_render_code != 0u) {
        inject_sticky_error(g_err_inject_render_code);
        g_err_inject_render_code = 0u;
    }
}

static void create_fill_and_stroke_scene(void)
{
    static const lv_point_precise_t line_pts[2] = { { 20, 80 }, { 140, 80 } };
    lv_obj_t *scr = lv_screen_active();
    lv_label_set_text(lv_label_create(scr), "Look");
    lv_obj_t *line = lv_line_create(scr);
    lv_line_set_points(line, line_pts, 2);
    lv_obj_set_style_line_width(line, 2, 0);
    lv_obj_set_style_line_opa(line, LV_OPA_COVER, 0);
    lv_obj_set_style_line_color(line, lv_color_hex(0xFFFFFFu), 0);
}

/* The firmware left fill and stroke paints set that it has already destroyed. */
static void test_dead_caller_paints(void)
{
    mock_vg_state_t vg_st;
    mock_vg_init(&vg_st);
    mock_vg_bind(&vg_st);
    z8ui_vg_ops_t ops;
    mock_vg_fill_ops(&ops, 1);
    uint8_t *pool = (uint8_t *)malloc(LV_MEM_SIZE);
    z8ui_context_t *ctx = (z8ui_context_t *)malloc(sizeof(*ctx));
    assert(pool && ctx);
    assert(z8ui_init(ctx, pool, LV_MEM_SIZE, 640u, 480u, test_clock_ms) == 0);
    create_fill_and_stroke_scene();
    for (int i = 0; i < 2; ++i) {
        vg_st.fill_paint = vg_st.stroke_paint = MOCK_VG_MAX_HANDLES - 1u;
        z8ui_invalidate_all(ctx);
        assert(z8ui_paint(ctx, &ops, 0, 0, 640, 480, 480) == 0);
        assert(vg_st.error == 0u && vg_st.fill_paint == 0u && vg_st.stroke_paint == 0u);
    }
    /* Follow-up frame starting with default paints (0u) must restore 0u for both fill and
     * stroke instead of leaving Z8UI's internal paint handles bound. */
    assert(vg_st.fill_paint == 0u && vg_st.stroke_paint == 0u);
    z8ui_invalidate_all(ctx);
    assert(z8ui_paint(ctx, &ops, 0, 0, 640, 480, 480) == 0);
    assert(vg_st.error == 0u && vg_st.fill_paint == 0u && vg_st.stroke_paint == 0u);
    z8ui_vg_stats_t st;
    z8ui_draw_openvg_get_stats(ctx->draw_unit, &st);
    assert(st.vg_errors == 0u);

    /* ops.vgGetError == NULL must not crash. */
    ops.vgGetError = NULL;
    vg_st.fill_paint = 1u;
    vg_st.stroke_paint = 1u;
    z8ui_invalidate_all(ctx);
    assert(z8ui_paint(ctx, &ops, 0, 0, 640, 480, 480) == 0);
    assert(vg_st.fill_paint == 1u && vg_st.stroke_paint == 1u);
    ops.vgGetError = mock_vg_get_error;

    z8ui_release_vg(ctx, &ops);
    z8ui_deinit(ctx);
    free(ctx);
    free(pool);
    printf("[PASS] dead fill/stroke caller paints recover and default paint (0u) restores cleanly\n");
}

/* Non-0x1000 errors, fallback errors, render-error + dead paint, and 0u-fill + dead-stroke. */
static void test_restore_paint_preserves_other_vg_errors(void)
{
    mock_vg_state_t vg_st;
    mock_vg_init(&vg_st);
    mock_vg_bind(&vg_st);
    z8ui_vg_ops_t ops;
    mock_vg_fill_ops(&ops, 1);
    ops.vgSetPaint = mock_vg_set_paint_inject_err;
    ops.vgDrawPath = mock_vg_draw_path_inject_err;

    uint8_t *pool = (uint8_t *)malloc(LV_MEM_SIZE);
    z8ui_context_t *ctx = (z8ui_context_t *)malloc(sizeof(*ctx));
    assert(pool && ctx);
    assert(z8ui_init(ctx, pool, LV_MEM_SIZE, 640u, 480u, test_clock_ms) == 0);
    create_fill_and_stroke_scene();

    /* 1. Non-0x1000 error on fill restore: no fallback to 0u, frame fails. */
    g_err_inject_vg = &vg_st;
    g_err_inject_target_paint = 1u;
    g_err_inject_target_mode = Z8UI_VG_FILL_PATH;
    g_err_inject_code = 0x1001u;
    g_err_inject_zero_code = 0u;
    g_err_inject_zero_mode = 0u;
    g_err_inject_render_code = 0u;
    g_err_inject_triggered = 0u;
    g_err_inject_fallback_calls = 0u;
    z8ui_invalidate_all(ctx);
    assert(z8ui_paint(ctx, &ops, 0, 0, 640, 480, 480) != 0);
    assert(g_err_inject_triggered == 1u && g_err_inject_fallback_calls == 0u);
    z8ui_vg_stats_t st;
    z8ui_draw_openvg_get_stats(ctx->draw_unit, &st);
    uint32_t prev_errs = st.vg_errors;
    assert(prev_errs > 0u);

    /* 2. Non-0x1000 error on stroke restore: no fallback to 0u, frame fails. */
    vg_st.fill_paint = 1u;
    vg_st.stroke_paint = 1u;
    g_err_inject_target_mode = Z8UI_VG_STROKE_PATH;
    g_err_inject_triggered = 0u;
    g_err_inject_fallback_calls = 0u;
    z8ui_invalidate_all(ctx);
    assert(z8ui_paint(ctx, &ops, 0, 0, 640, 480, 480) != 0);
    assert(g_err_inject_triggered == 1u && g_err_inject_fallback_calls == 0u);
    z8ui_draw_openvg_get_stats(ctx->draw_unit, &st);
    assert(st.vg_errors > prev_errs);
    prev_errs = st.vg_errors;

    /* 3. Fallback vgSetPaint(0u) failing after 0x1000 dead paint must fail the frame. */
    g_err_inject_code = 0u;
    g_err_inject_zero_code = 0x1003u;
    g_err_inject_zero_mode = Z8UI_VG_FILL_PATH;
    vg_st.fill_paint = MOCK_VG_MAX_HANDLES - 1u;
    vg_st.stroke_paint = MOCK_VG_MAX_HANDLES - 1u;
    z8ui_invalidate_all(ctx);
    assert(z8ui_paint(ctx, &ops, 0, 0, 640, 480, 480) != 0);
    /* Stroke recovery still succeeds because fill fallback error was drained before stroke. */
    assert(vg_st.stroke_paint == 0u);
    z8ui_draw_openvg_get_stats(ctx->draw_unit, &st);
    assert(st.vg_errors > prev_errs);
    prev_errs = st.vg_errors;

    /* 4. Render-phase sticky error (0x1005) + dead fill/stroke paints: render error fails
     * the frame, yet both dead paints still recover to 0u because pre-restore drained it. */
    g_err_inject_zero_code = 0u;
    g_err_inject_zero_mode = 0u;
    g_err_inject_render_code = 0x1005u;
    vg_st.fill_paint = MOCK_VG_MAX_HANDLES - 1u;
    vg_st.stroke_paint = MOCK_VG_MAX_HANDLES - 1u;
    z8ui_invalidate_all(ctx);
    assert(z8ui_paint(ctx, &ops, 0, 0, 640, 480, 480) != 0);
    assert(vg_st.fill_paint == 0u && vg_st.stroke_paint == 0u && vg_st.error == 0u);
    z8ui_draw_openvg_get_stats(ctx->draw_unit, &st);
    assert(st.vg_errors > prev_errs);
    prev_errs = st.vg_errors;

    /* 5. saved_fill_paint == 0u failing (0x1003) + dead saved_stroke_paint (0x1000):
     * non-zero stroke restores first, so 0u fill error cannot mask dead stroke recovery. */
    g_err_inject_zero_code = 0x1003u;
    g_err_inject_zero_mode = Z8UI_VG_FILL_PATH;
    vg_st.fill_paint = 0u;
    vg_st.stroke_paint = MOCK_VG_MAX_HANDLES - 1u;
    z8ui_invalidate_all(ctx);
    assert(z8ui_paint(ctx, &ops, 0, 0, 640, 480, 480) != 0);
    assert(vg_st.stroke_paint == 0u && vg_st.error == 0u);
    z8ui_draw_openvg_get_stats(ctx->draw_unit, &st);
    assert(st.vg_errors > prev_errs);

    g_err_inject_vg = NULL;
    g_err_inject_code = 0u;
    g_err_inject_zero_code = 0u;
    g_err_inject_render_code = 0u;
    ops.vgSetPaint = mock_vg_set_paint;
    ops.vgDrawPath = mock_vg_draw_path;
    z8ui_release_vg(ctx, &ops);
    z8ui_deinit(ctx);
    free(ctx);
    free(pool);
    printf("[PASS] non-0x1000, fallback, render-error+dead-paint, and 0u-fill+dead-stroke edge cases pass\n");
}

int main(void)
{
    test_float_helpers();
    run_scene_suite(1); /* Hardware VG_SCISSOR_RECTS active */
    run_scene_suite(0); /* Fallback mode (vgSetiv/vgGetiv NULL) */
    test_font_provider_and_lru_eviction();
    test_dead_caller_paints();
    test_restore_paint_preserves_other_vg_errors();
    printf("ALL Z8UI OPENVG HOST TESTS PASSED!\n");
    return 0;
}
