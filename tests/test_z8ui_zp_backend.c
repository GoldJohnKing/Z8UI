/**
 * @file test_z8ui_zp_backend.c
 * End-to-end integration test linking Z8UI directly against z8-extended's
 * real ZpBackend / ZpNative / FxNativeDisplay direct-paint host pipeline.
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "z8_present_native.h"
#include "z8ui_backend.h"
#include "mock_vg.h"

/* Minimal Nikon GUI page + surface stubs matching native_display.c offsets. */
typedef struct {
    _Alignas(8) uint8_t raw[0x140];
    void *attached;
    uint32_t width;
    uint32_t height;
    uint32_t draw_calls;
} FakeSurface;

typedef struct {
    _Alignas(8) uint8_t raw[96]; /* offset +8 = parent (NULL), offset +32 = surface ptr */
} FakePage;

static mock_vg_state_t g_mock_vg;
static FakeSurface g_surface;
static FakePage g_page;
static uint32_t g_view_id = 3u;
static uint32_t g_view_state = 1u;
static uint8_t  g_view_mem[0x140];
static uint8_t *g_current_view = g_view_mem;
static uint32_t g_mutex_depth = 0u;
static uint32_t g_gfx_depth = 0u;
static uint32_t g_paint_calls_locked = 0u;
static uint32_t g_now_ms = 5000u;

static uint32_t host_clock_ms(void) { return g_now_ms; }

static void stub_mutex_acq(void *m) { (void)m; ++g_mutex_depth; }
static void stub_mutex_rel(void *m) { (void)m; assert(g_mutex_depth > 0u); --g_mutex_depth; }
static void stub_gfx_acq(void) { assert(g_mutex_depth > 0u); ++g_gfx_depth; }
static void stub_gfx_rel(void) { assert(g_gfx_depth > 0u); --g_gfx_depth; }
static uint32_t stub_view_id(void *v) { (void)v; return g_view_id; }
static uint32_t stub_view_state(void *v) { (void)v; return g_view_state; }
static void *stub_current_page(void) { return &g_page; }
static void stub_gui_base_init(void *o) { (void)o; }
static void stub_gui_bind_target(void *o) { (void)o; }
static uint32_t stub_gui_target_dims(void) { return g_surface.width | (g_surface.height << 16); }
static void stub_gui_set_vis(void *o, uint32_t v) { *(uint32_t *)((uint8_t *)o + 0x28u) = v; }
static uint32_t stub_gui_get_vis(void *o) { return *(uint32_t *)((uint8_t *)o + 0x28u); }
static void stub_gui_mark_dirty(void *o) { *(uint32_t *)((uint8_t *)o + 0x3Cu) = 1u; }
static uint32_t stub_gui_insert(void *surface, void *child)
{
    FakeSurface *s = (FakeSurface *)surface;
    s->attached = child;
    *(void **)((uint8_t *)child + 0x40u) = surface;
    return 1u;
}
static uint32_t stub_gui_remove(void *surface, void *child)
{
    FakeSurface *s = (FakeSurface *)surface;
    if (s->attached == child) {
        s->attached = NULL;
    }
    *(void **)((uint8_t *)child + 0x40u) = NULL;
    return 1u;
}
static uint32_t stub_gui_draw_body(void *surf, void *progress)
{
    (void)progress;
    FakeSurface *s = (FakeSurface *)surf;
    if (s->attached) {
        uint32_t (*cb)(void *, void *) =
            *(uint32_t (**)(void *, void *))((uint8_t *)s->attached + 0x48u);
        if (cb) {
            ++s->draw_calls;
            assert(g_mutex_depth > 0u);
            ++g_paint_calls_locked;
            return cb(s->attached, NULL);
        }
    }
    return 1u;
}
static uint32_t stub_gui_ext_draw_body(void *surf, void *a, void *b)
{
    (void)a; (void)b;
    return stub_gui_draw_body(surf, NULL);
}
static uint32_t stub_obj_dispatch(void *surf, void *a, void *b)
{
    (void)a; (void)b;
    return stub_gui_draw_body(surf, NULL);
}
static void stub_compositor_submit(void *a, uint32_t b, uint32_t c)
{
    (void)a; (void)b; (void)c;
}
static uint32_t stub_list_count(void *l) { (void)l; return 0u; }
static void *stub_list_begin(void *l) { (void)l; return NULL; }
static void *stub_list_next(void *l, void **it) { (void)l; (void)it; return NULL; }
static void stub_rgba_f32(uint32_t rgba, void *out)
{
    uint32_t *o = (uint32_t *)out;
    o[0] = z8ui_u8_norm_to_f32((uint8_t)(rgba >> 24));
    o[1] = z8ui_u8_norm_to_f32((uint8_t)(rgba >> 16));
    o[2] = z8ui_u8_norm_to_f32((uint8_t)(rgba >> 8));
    o[3] = z8ui_u8_norm_to_f32((uint8_t)(rgba));
}
static void stub_const_rect(const uint16_t *b, const uint32_t *d, const void *br, void *p)
{
    (void)b; (void)d; (void)br; (void)p;
}
static uint32_t g_trans_clears = 0u;
static void stub_trans_clear(const uint16_t *b, const uint32_t *d, void *p)
{
    (void)b; (void)d; (void)p;
    ++g_trans_clears;
}
static uint32_t stub_target_enabled(uint32_t a, uint32_t b, uint32_t c) { (void)a; (void)b; (void)c; return 1u; }
static void stub_target_enable(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { (void)a; (void)b; (void)c; (void)d; }
static uint32_t stub_backing_rect(uint32_t a, uint32_t b, uint32_t c, void *out)
{
    (void)a; (void)b; (void)c;
    uint16_t *r = (uint16_t *)out;
    r[0] = 0; r[1] = 0; r[2] = (uint16_t)g_surface.width; r[3] = (uint16_t)g_surface.height;
    return 1u;
}
static uint32_t stub_cur_dev(void) { return 0u; }
static int32_t stub_vg_get_vector_size(uint32_t param) { return (param == Z8UI_VG_SCISSOR_RECTS) ? 4 : 0; }
static uint32_t stub_vg_child_image(uint32_t parent, int32_t x, int32_t y, int32_t w, int32_t h)
{
    (void)parent; (void)x; (void)y;
    return mock_vg_create_image(Z8UI_VG_FMT_SABGR_8888, w, h, 1u);
}

FxResult pb_output_initialize_global(void *s) { (void)s; return FX_OK; }
uint32_t pb_output_valid(const void *s) { (void)s; return 1u; }
uint32_t fx_native_vg_create_path(uintptr_t raw_fn) { return mock_vg_create_path_f32(raw_fn); }

static uint8_t g_fake_mutex[16];
const FxNativeDisplayProfile fx_native_display_profile = {
    .ram_begin = 0x1000u,
    .ram_end   = UINTPTR_MAX - 0x1000u,
    .current_view_pointer = (uintptr_t)&g_current_view,
    .gui_mutex = (uintptr_t)g_fake_mutex,
    .shooting_view_id = 3u,
    .gui_base_initialize = (uintptr_t)stub_gui_base_init,
    .gui_bind_target = (uintptr_t)stub_gui_bind_target,
    .gui_draw_body = (uintptr_t)stub_gui_draw_body,
    .gui_extended_draw_body = (uintptr_t)stub_gui_ext_draw_body,
    .native_object_dispatch = (uintptr_t)stub_obj_dispatch,
    .gui_target_dimensions = (uintptr_t)stub_gui_target_dims,
    .gui_set_visible = (uintptr_t)stub_gui_set_vis,
    .gui_get_visible = (uintptr_t)stub_gui_get_vis,
    .gui_mark_object_dirty = (uintptr_t)stub_gui_mark_dirty,
    .gui_object_insert = (uintptr_t)stub_gui_insert,
    .gui_object_remove = (uintptr_t)stub_gui_remove,
    .native_menu_compositor_submit = (uintptr_t)stub_compositor_submit,
    .native_mutex_acquire = (uintptr_t)stub_mutex_acq,
    .native_mutex_release = (uintptr_t)stub_mutex_rel,
    .native_graphics_acquire = (uintptr_t)stub_gfx_acq,
    .native_graphics_release = (uintptr_t)stub_gfx_rel,
    .native_graphics_current_device = (uintptr_t)stub_cur_dev,
    .native_graphics_target_enabled = (uintptr_t)stub_target_enabled,
    .native_graphics_target_enable = (uintptr_t)stub_target_enable,
    .native_graphics_backing_rectangle = (uintptr_t)stub_backing_rect,
    .native_view_id = (uintptr_t)stub_view_id,
    .native_view_state = (uintptr_t)stub_view_state,
    .native_current_page = (uintptr_t)stub_current_page,
    .native_list_count = (uintptr_t)stub_list_count,
    .native_list_begin = (uintptr_t)stub_list_begin,
    .native_list_next = (uintptr_t)stub_list_next,
    .native_rgba_float_conversion = (uintptr_t)stub_rgba_f32,
    .native_constant_paint_rectangle = (uintptr_t)stub_const_rect,
    .native_transparent_clear_rectangle = (uintptr_t)stub_trans_clear,
    .vgCreatePath = 0x1234u,
    .vgClearPath = (uintptr_t)mock_vg_clear_path,
    .vgDestroyPath = (uintptr_t)mock_vg_destroy_path,
    .vgAppendPathData = (uintptr_t)mock_vg_append_path_data,
    .vgDrawPath = (uintptr_t)mock_vg_draw_path,
    .vgCreatePaint = (uintptr_t)mock_vg_create_paint,
    .vgDestroyPaint = (uintptr_t)mock_vg_destroy_paint,
    .vgSetPaint = (uintptr_t)mock_vg_set_paint,
    .vgGetPaint = (uintptr_t)mock_vg_get_paint,
    .vgSetParameteri = (uintptr_t)mock_vg_set_parameteri,
    .vgSetParameterfv = (uintptr_t)mock_vg_set_parameterfv,
    .vgCreateImage = (uintptr_t)mock_vg_create_image,
    .vgDestroyImage = (uintptr_t)mock_vg_destroy_image,
    .vgImageSubData = (uintptr_t)mock_vg_image_sub_data,
    .vgDrawImage = (uintptr_t)mock_vg_draw_image,
    .vgGetError = (uintptr_t)mock_vg_get_error,
    .vgSeti = (uintptr_t)mock_vg_seti,
    .vgGeti = (uintptr_t)mock_vg_geti,
    .vgSetfv = (uintptr_t)mock_vg_setfv,
    .vgGetfv = (uintptr_t)mock_vg_getfv,
    .vgLoadMatrix = (uintptr_t)mock_vg_load_matrix,
    .vgGetMatrix = (uintptr_t)mock_vg_get_matrix,
    .vgClear = (uintptr_t)mock_vg_clear,
    .vgSetiv = (uintptr_t)mock_vg_setiv,
    .vgGetiv = (uintptr_t)mock_vg_getiv,
    .vgGetVectorSize = (uintptr_t)stub_vg_get_vector_size,
    .vgChildImage = (uintptr_t)stub_vg_child_image,
};

static int dummy_accept(const ZpView *v) { (void)v; return 1; }
static int dummy_compose(const ZpView *v, ZpFrame *f, uint16_t progress)
{
    (void)v; (void)f; (void)progress;
    return 0;
}
static const ZpPlugin g_dummy_plugin = {
    .abi = ZP_ABI,
    .accept = dummy_accept,
    .compose = dummy_compose,
};

/* Existing ZpFrame -> FxScene plugin to prove zero regression when direct paint is compiled in. */
static int scene_compose(const ZpView *v, ZpFrame *f, uint16_t progress)
{
    (void)v; (void)progress;
    zp_draw(f, ZP_FILL, (ZpRect){0, 0, 720, 480}, 0x202020u, 0u, 0, ZP_LEFT_ALIGN);
    zp_draw(f, ZP_FILL, (ZpRect){40, 40, 200, 40}, 0x336699u, 0u, 0, ZP_LEFT_ALIGN);
    return 1;
}
static const ZpPlugin g_scene_plugin = {
    .abi = ZP_ABI,
    .accept = dummy_accept,
    .compose = scene_compose,
};

typedef struct {
    lv_obj_t *label;
    uint32_t updates;
} PilotApp;

static FxResult on_pilot_update(void *ud, z8ui_context_t *ui, const ZpView *view, uint32_t now_ms)
{
    (void)ui;
    (void)now_ms;
    PilotApp *app = (PilotApp *)ud;
    assert(g_mutex_depth == 0u);
    assert(g_gfx_depth == 0u);
    ++app->updates;
    if (app->label && view->context) {
        lv_label_set_text(app->label, (const char *)view->context);
    }
    return FX_OK;
}

int main(void)
{
    mock_vg_init(&g_mock_vg);
    mock_vg_bind(&g_mock_vg);

    memset(&g_page, 0, sizeof(g_page));
    memset(&g_surface, 0, sizeof(g_surface));
    /* Wire page->surface (+24, direct-paint) and page->content (+32, legacy scene). */
    *(void **)(g_page.raw + 24u) = &g_surface;
    *(void **)(g_page.raw + 32u) = &g_surface;

    uint8_t *pool = (uint8_t *)malloc(LV_MEM_SIZE);
    z8ui_backend_ctx_t *bctx = (z8ui_backend_ctx_t *)calloc(1, sizeof(*bctx));
    ZpNative *native = (ZpNative *)calloc(1, sizeof(*native));
    ZpSession session;
    memset(&session, 0, sizeof(session));
    assert(pool && bctx && native);

    assert(z8ui_init(&bctx->ui, pool, LV_MEM_SIZE, 720u, 480u, host_clock_ms) == 0);

    PilotApp app = {0};
    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x14181E), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    app.label = lv_label_create(scr);
    lv_label_set_text(app.label, "Z8UI");
    lv_obj_align(app.label, LV_ALIGN_CENTER, 0, 0);

    bctx->on_update = on_pilot_update;
    bctx->user_data = &app;

    /* 1. Open on LCD (epoch=1, 720x480). */
    g_surface.width = 720u;
    g_surface.height = 480u;
    ZpOutput lcd_out = {
        .epoch = 1u, .target = ZP_LCD, .width = 720u, .height = 480u,
        .viewport = { 0, 0, 720, 480 },
    };
    ZpView view = {
        .generation = 1u,
        .page = 3u,
        .width = 720u,
        .height = 480u,
        .context = "3D LUT",
    };

    assert(zp_native_retarget(native, &session, NULL, &lcd_out) == FX_OK);
    assert(zp_open(&session, &g_dummy_plugin, &view) == 1);
    assert(zp_native_set_backend(native, &z8ui_zp_backend, bctx) == FX_OK);
    assert(zp_native_due(native, g_now_ms) == 1);

    mock_vg_state_t before = g_mock_vg;
    assert(zp_native_present(native, &g_page, &session, &view, g_now_ms) == FX_OK);
    assert(app.updates == 1u);
    assert(bctx->ui.flush_count == 1u);
    assert(g_surface.draw_calls == 1u);
    assert(g_mutex_depth == 0u && g_gfx_depth == 0u);
    assert(g_mock_vg.total_draw_image > 0u);
    assert(g_mock_vg.total_draw_image > 0u);
    assert(g_mock_vg.fill_paint == before.fill_paint);
    assert(g_mock_vg.stroke_paint == before.stroke_paint);
    assert(g_mock_vg.error == 0u);

    /* 2. Native overwrite -> request repaint -> redraws cleanly with cached glyphs. */
    uint32_t imgs_after_lcd = g_mock_vg.total_create_image;
    z8ui_backend_request_repaint(bctx, native);
    assert(zp_native_due(native, g_now_ms) == 1);
    g_now_ms += 16u;
    assert(zp_native_present(native, &g_page, &session, &view, g_now_ms) == FX_OK);
    assert(bctx->ui.flush_count == 2u);
    assert(g_mock_vg.total_create_image == imgs_after_lcd);

    /* 3. Retarget LCD -> EVF (epoch=2, 1024x768) -> back to LCD (epoch=3, 720x480). */
    ZpOutput evf_out = {
        .epoch = 2u, .target = ZP_EVF, .width = 1024u, .height = 768u,
        .viewport = { 0, 0, 1024, 768 },
    };
    assert(zp_native_retarget(native, &session, &view, &evf_out) == FX_OK);
    assert(g_surface.attached == NULL);

    g_surface.width = 1024u;
    g_surface.height = 768u;
    view.generation = 2u;
    view.width = 1024u;
    view.height = 768u;
    assert(zp_open(&session, &g_dummy_plugin, &view) == 1);
    assert(zp_native_set_backend(native, &z8ui_zp_backend, bctx) == FX_OK);
    g_now_ms += 16u;
    assert(zp_native_present(native, &g_page, &session, &view, g_now_ms) == FX_OK);
    assert(bctx->ui.width == 1024u && bctx->ui.height == 768u);
    assert(bctx->ui.flush_count == 3u);

    ZpOutput lcd_out2 = {
        .epoch = 3u, .target = ZP_LCD, .width = 720u, .height = 480u,
        .viewport = { 0, 0, 720, 480 },
    };
    assert(zp_native_retarget(native, &session, &view, &lcd_out2) == FX_OK);
    g_surface.width = 720u;
    g_surface.height = 480u;
    view.generation = 3u;
    view.width = 720u;
    view.height = 480u;
    assert(zp_open(&session, &g_dummy_plugin, &view) == 1);
    assert(zp_native_set_backend(native, &z8ui_zp_backend, bctx) == FX_OK);
    g_now_ms += 16u;
    assert(zp_native_present(native, &g_page, &session, &view, g_now_ms) == FX_OK);
    assert(bctx->ui.width == 720u && bctx->ui.height == 480u);
    assert(bctx->ui.flush_count == 4u);

    /* 4. Clean close & teardown -> zero leaked VG handles. */
    assert(zp_native_release(native) == FX_OK);
    assert(g_surface.attached == NULL);
    zp_close(&session);

    z8ui_vg_ops_t ops;
    mock_vg_fill_ops(&ops, 1);
    z8ui_release_vg(&bctx->ui, &ops);
    assert(g_mock_vg.live_paths == 0u);
    assert(g_mock_vg.live_paints == 0u);
    assert(g_mock_vg.live_images == 0u);
    assert(g_mock_vg.invalid_handle_errs == 0u);

    z8ui_deinit(&bctx->ui);

    /* 5. Verify unbound ZpNative still runs the legacy ZpFrame -> FxScene route cleanly. */
    FxSceneCommand cmd_buf[2][32];
    memset(native, 0, sizeof(*native));
    native->buffers[0].commands = cmd_buf[0];
    native->buffers[0].capacity = 32u;
    native->buffers[1].commands = cmd_buf[1];
    native->buffers[1].capacity = 32u;
    ZpOutput scene_out = {
        .epoch = 4u, .target = ZP_LCD, .width = 720u, .height = 480u,
        .viewport = { 0, 0, 720, 480 },
    };
    view.generation = 4u;
    uint32_t draws_before_scene = g_mock_vg.total_draw_path;
    assert(zp_native_retarget(native, &session, NULL, &scene_out) == FX_OK);
    assert(zp_open(&session, &g_scene_plugin, &view) == 1);
    assert(zp_native_present(native, &g_page, &session, &view, g_now_ms) == FX_OK);
    assert(g_mock_vg.total_draw_path > draws_before_scene);
    assert(zp_native_release(native) == FX_OK);
    zp_close(&session);
    assert(g_mock_vg.live_paths == 0u && g_mock_vg.live_paints == 0u && g_mock_vg.live_images == 0u);

    free(native);
    free(bctx);
    free(pool);
    printf("[PASS] ZpBackend + ZpNative + FxNativeDisplay end-to-end (LCD -> EVF -> LCD + legacy scene coexist, 0 leaks)\n");
    return 0;
}
