/**
 * @file test_z8ui_local_integration.c
 * Full local end-to-end integration test driving Z8UI through z8ui_entry_table
 * and z8ui_overlay_host_t against real z8-extended native_display.c,
 * z8_present_native.c, z8_ui.c, lut_page.c, and all Z8UI_PAGE tables.
 */
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "z8ui_entry.h"
#include "mock_vg.h"

/* ---- Simulated Nikon GUI + OpenVG host ---- */
typedef struct {
    _Alignas(8) uint8_t raw[0x140];
    void *attached;
    uint32_t width;
    uint32_t height;
    uint32_t draw_calls;
} FakeSurface;

typedef struct {
    _Alignas(8) uint8_t raw[96];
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
static uint32_t g_now_ms = 10000u; /* zp_clock_ms() provided by z8_refresh.c on host */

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
    if (s->attached == child) s->attached = NULL;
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
static uint32_t g_submit_calls;
static uint32_t g_trans_clear_calls;
static void stub_compositor_submit(void *a, uint32_t b, uint32_t c) { (void)a; (void)b; (void)c; ++g_submit_calls; }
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
static void stub_const_rect(const uint16_t *b, const uint32_t *d, const void *br, void *p) { (void)b; (void)d; (void)br; (void)p; }
static void stub_trans_clear(const uint16_t *b, const uint32_t *d, void *p) { (void)b; (void)d; (void)p; ++g_trans_clear_calls; }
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

/* ---- Simulated z8-extended ExtSnapshot & apply hooks ---- */
typedef struct {
    ExtSnapshot snap;
    uint32_t lut_apply_count;
    uint32_t af_apply_count;
} SimCam;

static SimCam g_cam;

void ext_cfg_apply_lut(uint8_t master, uint8_t preview, uint8_t still_on, uint8_t live_on)
{
    ++g_cam.lut_apply_count;
    g_cam.snap.lut_state.master_on = master ? 1u : 0u;
    g_cam.snap.lut_state.preview_on = preview ? 1u : 0u;
    g_cam.snap.lut_state.still_on = still_on ? 1u : 0u;
    g_cam.snap.lut_state.live_on = live_on ? 1u : 0u;
}
void ext_cfg_clear_lut(void) { g_cam.snap.lut_state.active_path[0] = 0; g_cam.snap.lut_state.master_on = 0u; }
void ext_cfg_reset_lut_preview(void) {}
void ext_cfg_apply_live(uint8_t r, uint8_t m, uint8_t p) { g_cam.snap.live_req = r; g_cam.snap.live_mute = m; g_cam.snap.live_pb_key = p; }
void ext_cfg_apply_live_storage(uint8_t s) { g_cam.snap.live_storage = s; }
void ext_cfg_apply_live_format(uint8_t f) { g_cam.snap.live_format = f; }
uint32_t ext_cfg_get_live_format(void) { return g_cam.snap.live_format; }
void ext_cfg_apply_filmsim(const Z8FilmSimConfig *c) { if (c) g_cam.snap.fs_cfg = *c; }
void ext_cfg_apply_portrait(uint32_t on) { g_cam.snap.portrait_on = on; }
void ext_cfg_request_action(uint32_t a) { (void)a; }
void ext_cfg_apply_c64_limit(uint32_t l) { g_cam.snap.c64_limit = l; }
void ext_cfg_apply_c64_hide_c20(uint32_t on) { g_cam.snap.c64_hide_c20 = on; }
void ext_cfg_apply_pref_drive(uint32_t d) { g_cam.snap.pref_drive = d; }
uint32_t ext_cfg_list_c64_slots(ExtC64SlotSummary *o, uint32_t c) { (void)o; (void)c; return 0u; }
int ext_cfg_delete_c64_slot(uint32_t i) { (void)i; return 0; }
void ext_cfg_apply_sq_master(uint32_t on) { g_cam.snap.sq_master_on = on; }
void ext_cfg_apply_sq_reset_mode(void) {}
void ext_cfg_follow_subject(uint32_t on) { g_cam.snap.af_follow_subject = on; }
void ext_cfg_bird_af(uint32_t on) { g_cam.snap.af_bird_on = on; }
void ext_cfg_apply_af_opt(uint32_t m, uint32_t p, uint32_t pfm, uint32_t bfm, uint32_t w2)
{
    ++g_cam.af_apply_count;
    g_cam.snap.af_master_on = m;
    g_cam.snap.af_preset = p;
    g_cam.snap.af_pol_feat_mask = pfm;
    g_cam.snap.af_b1_feat_mask = bfm;
    g_cam.snap.af_wave2_on = w2;
}
void ext_cfg_apply_af_c2(uint32_t mode) { g_cam.snap.af_c2_hd_mode = mode; }
void ext_cfg_apply_faceprio(uint32_t m, uint32_t bb, uint32_t s, uint32_t mv, uint32_t hk)
{
    (void)bb; (void)s; (void)mv; (void)hk;
    g_cam.snap.fp_mode = m;
}
void ext_cfg_apply_face_auto_learn(uint32_t on) { (void)on; }
uint32_t z8_faceprio_enrolled_count(void) { return 2u; }
void z8_af_preset_params(uint32_t p, uint32_t *pp, uint32_t *pm, uint32_t *bm, uint8_t *w2)
{
    (void)p;
    if (pp) *pp = 0u;
    if (pm) *pm = 0u;
    if (bm) *bm = 0u;
    if (w2) *w2 = 0u;
}
const Z8UiText k_fp_m_reid  = LABEL4("VIP Re-ID", "VIP 重识别", "VIP 重識別", "VIP 再識別");
const Z8UiText k_fp_m_left  = LABEL4("Left", "左侧", "左側", "左");
const Z8UiText k_fp_m_right = LABEL4("Right", "右侧", "右側", "右");
const Z8UiText k_af_strategy[4] = {
    LABEL4("Balanced", "均衡", "均衡", "バランス"),
    LABEL4("Stick", "锁定", "鎖定", "追従"),
    LABEL4("Responsive", "灵敏", "靈敏", "敏速"),
    LABEL4("Custom", "自定义", "自訂", "カスタム"),
};

static void read_cam_snapshot(void *ud, ExtSnapshot *out)
{
    *out = ((SimCam *)ud)->snap;
}

static void setup_fake_page(uint32_t w, uint32_t h)
{
    memset(&g_surface, 0, sizeof(g_surface));
    memset(&g_page, 0, sizeof(g_page));
    g_surface.width = w;
    g_surface.height = h;
    *(void **)(g_page.raw + 24u) = &g_surface;
    *(void **)(g_page.raw + 32u) = &g_surface;
}

typedef struct {
    uint32_t dsc_calls;
    uint32_t rast_calls;
} test_font_counter_t;

static bool test_fake_get_dsc(void *ud, uint32_t unicode,
                              uint16_t *adv_w, uint16_t *box_w, uint16_t *box_h,
                              int16_t *ofs_x, int16_t *ofs_y)
{
    (void)unicode;
    test_font_counter_t *c = (test_font_counter_t *)ud;
    ++c->dsc_calls;
    *adv_w = 10u; *box_w = 8u; *box_h = 12u; *ofs_x = 1; *ofs_y = -2;
    return true;
}

static bool test_fake_rast(void *ud, uint32_t unicode, uint8_t *dst, uint32_t stride,
                           uint16_t box_w, uint16_t box_h)
{
    (void)unicode;
    test_font_counter_t *c = (test_font_counter_t *)ud;
    ++c->rast_calls;
    for (uint16_t y = 0u; y < box_h; ++y)
        for (uint16_t x = 0u; x < box_w; ++x)
            dst[(size_t)y * stride + x] = 0xFFu;
    return true;
}

typedef struct { uint32_t page_id; uint32_t calls; } TestProvCtx;

static int test_prov_build(void *ud, z8ui_page_model_t *m)
{
    TestProvCtx *pc = (TestProvCtx *)ud;
    ++pc->calls;
    m->page_id = (uint16_t)pc->page_id;
    strcpy(m->title, "Face List");
    strcpy(m->help_close_hint, "[?] Close");
    m->count = 3u;
    m->rows[0].id = 1u; m->rows[0].kind = Z8UI_ROW_LINK;
    strcpy(m->rows[0].label, "#1 VIP 1"); strcpy(m->rows[0].value, "3/4 >");
    strcpy(m->rows[0].help, "Help for VIP 1");
    m->rows[1].id = 2u; m->rows[1].kind = Z8UI_ROW_TOGGLE; m->rows[1].checked = 1u;
    strcpy(m->rows[1].label, "Auto-Learn");
    strcpy(m->rows[1].help, "Help for Auto-Learn");
    m->rows[2].id = 3u; m->rows[2].kind = Z8UI_ROW_ACTION;
    strcpy(m->rows[2].label, "Delete");
    strcpy(m->rows[2].help, "Help for Delete");
    return 0;
}

int main(void)
{
    const z8ui_entry_table_t *tbl = &z8ui_entry_table;
    assert(tbl->magic == Z8UI_ENTRY_MAGIC);
    assert(tbl->version == Z8UI_ENTRY_VERSION);
    assert(tbl->struct_size == sizeof(z8ui_entry_table_t));
    assert(tbl->host_bytes == sizeof(z8ui_overlay_host_t));
    assert(tbl->zp_backend != NULL);
    assert(tbl->host_open != NULL && tbl->host_sync != NULL);
    assert(tbl->host_input != NULL && tbl->host_input_page != NULL && tbl->host_close != NULL);
    assert(tbl->view_is_config(VIEW_LUT) == 1);
    assert(tbl->view_is_config(VIEW_FACE_LIST) == 0);
    assert(tbl->view_is_config(VIEW_FACE_DETAIL) == 0);
    assert(tbl->view_is_config(VIEW_PHOTO_SOURCE) == 0);

    mock_vg_init(&g_mock_vg);
    mock_vg_bind(&g_mock_vg);
    setup_fake_page(720u, 480u);

    memset(&g_cam, 0, sizeof(g_cam));
    strcpy(g_cam.snap.lut_state.active_path, "local_test.cube");
    g_cam.snap.lut_state.preview_on = 1u;
    g_cam.snap.af_master_on = 1u;

    z8ui_overlay_host_t *host = (z8ui_overlay_host_t *)calloc(1, sizeof(*host));
    assert(host != NULL);

    /* 1. Open VIEW_LUT on LCD (720x480 surface, 644x480 viewport preserving x=0..75 left sidebar). */
    ZpOutput lcd = {
        .epoch = 1u, .target = ZP_LCD, .width = 720u, .height = 480u,
        .viewport = { 76, 0, 644, 480 },
    };
    assert(tbl->host_open(host, &g_page, &lcd, VIEW_LUT, 1u, read_cam_snapshot, &g_cam) == FX_OK);
    assert(host->attached == 1u && host->ctrl_ready == 1u);
    assert(host->backend.ui.width == 644 && host->backend.ui.height == 480);
    assert(host->view.width == 644 && host->view.height == 480);
    assert(g_surface.draw_calls >= 1u);
    assert(g_mock_vg.total_draw_image > 0u);
    assert(g_mock_vg.invalid_handle_errs == 0u);
    assert(g_mutex_depth == 0u && g_gfx_depth == 0u);

    /* 2. Row 0 is LUT Master (no Back row); press OK via ZpEvent -> mutates ExtSnapshot & repaints. */
    g_now_ms += 50u;
    uint32_t draws_before = g_surface.draw_calls;
    assert(tbl->host_input(host, (ZpEvent){ .kind = ZP_OK }) == FX_OK);
    assert(g_cam.lut_apply_count == 1u);
    assert(g_cam.snap.lut_state.master_on == 1u);
    assert(g_surface.draw_calls > draws_before);

    /* 3. Rear dial via ZpEvent + ? help via host_input_page. */
    g_now_ms += 50u;
    assert(tbl->host_input(host, (ZpEvent){ .kind = ZP_REAR_DIAL, .steps = 1 }) == FX_OK);
    z8ui_page_input_t help_ev = { .kind = Z8UI_INPUT_HELP };
    assert(tbl->host_input_page(host, &help_ev) == FX_OK);
    assert(host->controller.view.help_visible == 1u);
    assert(tbl->host_input_page(host, &help_ev) == FX_OK);
    assert(host->controller.view.help_visible == 0u);

    /* 4. Close LCD session cleanly, then test auto-dimension calibration (surface 800x600 vs requested 720x480) + host_sync_state. */
    assert(tbl->host_close(host) == FX_OK);
    assert(g_mock_vg.live_paths == 0u && g_mock_vg.live_paints == 0u && g_mock_vg.live_images == 0u);
    setup_fake_page(800u, 600u);
    ZpOutput evf_guess = {
        .epoch = 2u, .target = ZP_EVF, .width = 720u, .height = 480u,
        .viewport = { 0, 0, 720, 480 },
    };
    g_now_ms += 50u;
    assert(tbl->host_open(host, &g_page, &evf_guess, VIEW_AF_OPT, 0u, read_cam_snapshot, &g_cam) == FX_OK);
    assert(host->backend.ui.width == 800 && host->backend.ui.height == 600);
    assert(tbl->host_sync_state(host, VIEW_LUT, 0u, 2u) == FX_OK);
    assert(host->controller.current_page == VIEW_LUT);
    assert(host->controller.view.focus_idx == 2u);
    assert(g_surface.draw_calls >= 2u);
    ZpOutput evf = {
        .epoch = 5u, .target = ZP_EVF, .width = 800u, .height = 600u,
        .viewport = { 0, 0, 800, 600 },
    };

    /* 5. Opening non-config VIEW_FACE_LIST must refuse and leave active config host intact. */
    assert(tbl->host_open(host, &g_page, &evf, VIEW_FACE_LIST, 0u, read_cam_snapshot, &g_cam) == FX_EMPTY);

    /* 6. Safe bypass activation during active session cleanly detaches host on sync. */
    g_cam.snap.safe_bypass = 1u;
    g_now_ms += 50u;
    assert(tbl->host_sync(host) == FX_EMPTY);
    assert(host->attached == 0u && g_surface.attached == NULL);

    /* 6b. Test host_set_fonts before host_open (frame 0 uses external font providers) & mid-session swap. */
    assert(tbl->host_set_fonts != NULL);
    test_font_counter_t fctx = { 0u, 0u };
    z8ui_font_provider_t fp = { test_fake_get_dsc, test_fake_rast, &fctx };
    g_cam.snap.safe_bypass = 0u;
    g_now_ms += 50u;
    assert(tbl->host_set_fonts(host, &fp, 22, 3, &fp, 19, 3, &fp, 15, 2) == FX_OK);
    assert(tbl->host_open(host, &g_page, &evf, VIEW_ROOT, 8u, read_cam_snapshot, &g_cam) == FX_OK);
    assert(fctx.dsc_calls > 0u && fctx.rast_calls > 0u);
    assert(host->controller.view.font_title == &host->fonts[0]);
    assert(host->controller.view.font_body  == &host->fonts[1]);
    assert(host->controller.view.font_small == &host->fonts[2]);
    /* Verify 1-row lookahead scrolling through host_sync_state() on VIEW_ROOT (6 visible):
     * DOWN to row 5 immediately shifts scroll_top to 1 (revealing row 6).
     * Jump to last_r -> scroll_top=max_top; UP through (last_r-1)..(max_top+1) keeps max_top;
     * UP to max_top (first visible row) immediately shifts scroll_top to max_top-1 (revealing one above). */
    assert(host->controller.view.row_count >= 9u);
    uint8_t last_r = (uint8_t)(host->controller.view.row_count - 1u);
    uint8_t max_top = (uint8_t)(host->controller.view.row_count - 6u);
    g_now_ms += 50u;
    assert(tbl->host_sync_state(host, VIEW_ROOT, 8u, 4u) == FX_OK);
    assert(host->controller.view.scroll_top == 0u);
    g_now_ms += 50u;
    assert(tbl->host_sync_state(host, VIEW_ROOT, 8u, 5u) == FX_OK);
    assert(host->controller.view.scroll_top == 1u);
    g_now_ms += 50u;
    assert(tbl->host_sync_state(host, VIEW_ROOT, 8u, last_r) == FX_OK);
    assert(host->controller.view.scroll_top == max_top);
    for (uint8_t r = (uint8_t)(last_r - 1u); r > max_top; --r) {
        g_now_ms += 50u;
        assert(tbl->host_sync_state(host, VIEW_ROOT, 8u, r) == FX_OK);
        assert(host->controller.view.scroll_top == max_top);
    }
    g_now_ms += 50u;
    assert(tbl->host_sync_state(host, VIEW_ROOT, 8u, max_top) == FX_OK);
    assert(host->controller.view.scroll_top == (uint8_t)(max_top - 1u));
    /* Idempotence check: syncing same row again does not keep scrolling. */
    g_now_ms += 50u;
    assert(tbl->host_sync_state(host, VIEW_ROOT, 8u, max_top) == FX_OK);
    assert(host->controller.view.scroll_top == (uint8_t)(max_top - 1u));
    g_now_ms += 50u;
    assert(tbl->host_sync_state(host, VIEW_ROOT, 8u, 0u) == FX_OK);
    assert(host->controller.view.scroll_top == 0u);

    /* Swap fonts while attached and sync: triggers cache reset + re-render with 0 leaks. */
    uint32_t prev_rast = fctx.rast_calls;
    assert(tbl->host_set_fonts(host, &fp, 28, 4, &fp, 24, 3, &fp, 19, 3) == FX_OK);
    assert(host->backend.reset_vg_cache_pending == 1u);
    g_now_ms += 50u;
    assert(tbl->host_sync_state(host, VIEW_ROOT, 8u, 1u) == FX_OK);
    assert(host->backend.reset_vg_cache_pending == 0u);
    assert(fctx.rast_calls > prev_rast);
    /* The pages have sizes of their own: number, rows and titles, help. */
    test_font_counter_t mctx = { 0u, 0u };
    z8ui_font_provider_t menu[3];
    for (unsigned i = 0u; i < 3u; ++i) menu[i] = (z8ui_font_provider_t){ test_fake_get_dsc, test_fake_rast, &mctx };
    const int32_t line_heights[3] = { 112, 29, 23 }, base_lines[3] = { 20, 5, 4 };
    assert(tbl->host_set_menu_fonts(host, menu, line_heights, base_lines) == FX_OK);
    g_now_ms += 50u;
    assert(tbl->host_sync_state(host, VIEW_ROOT, 8u, 0u) == FX_OK);
    assert(mctx.rast_calls > 0u);
    assert(host->controller.view.font_body != &host->fonts[1] && host->controller.view.font_body->line_height == 29);
    assert(tbl->host_set_menu_fonts(host, NULL, NULL, NULL) == FX_OK);
    assert(tbl->host_set_fonts(host, NULL, 0, 0, NULL, 0, 0, NULL, 0, 0) == FX_OK);

    /* 6b. Regression: cross-page child widget ordering (ROOT -> C64 -> LIVE -> ROOT). */
    g_now_ms += 50u;
    assert(tbl->host_sync_state(host, VIEW_C64, 8u, 0u) == FX_OK);
    assert(host->controller.view.row_count == 7u);
    for (uint8_t i = 0u; i < host->controller.view.row_count; ++i) {
        assert(lv_obj_get_child(host->controller.view.list, (int32_t)i) ==
               host->controller.view.slots[i].row_obj);
    }
    /* Delete C64 Slot (row 2) must not duplicate '>' in value label. */
    assert(host->controller.view.slots[2].kind == Z8UI_ROW_LINK);
    assert(strcmp(lv_label_get_text(host->controller.view.slots[2].right_obj), "(0)") == 0);
    assert(host->controller.view.slots[2].chevron_obj != NULL);

    g_now_ms += 50u;
    assert(tbl->host_sync_state(host, VIEW_LIVE, 8u, 0u) == FX_OK);
    for (uint8_t i = 0u; i < host->controller.view.row_count; ++i) {
        assert(lv_obj_get_child(host->controller.view.list, (int32_t)i) ==
               host->controller.view.slots[i].row_obj);
    }
    g_now_ms += 50u;
    assert(tbl->host_sync_state(host, VIEW_LIVE_FORMAT, 8u, 0u) == FX_OK);
    assert(host->controller.view.slots[0].kind == Z8UI_ROW_PICK);
    assert(host->controller.view.slots[0].switch_obj != NULL);

    g_now_ms += 50u;
    assert(tbl->host_sync_state(host, VIEW_ROOT, 8u, 0u) == FX_OK);
    for (uint8_t i = 0u; i < host->controller.view.row_count; ++i) {
        assert(lv_obj_get_child(host->controller.view.list, (int32_t)i) ==
               host->controller.view.slots[i].row_obj);
    }

    assert(tbl->host_close(host) == FX_OK);
    assert(g_mock_vg.live_images == 0u);

    /* 6c. Single-source-of-truth provider mode: non-config views, UP/DOWN wrap,
     *     HELP modal + key swallow, Alert modal, and exported utf16_to_utf8. */
    {
        TestProvCtx pctx = { VIEW_FACE_LIST, 0u };
        z8ui_page_provider_t prov = { test_prov_build, &pctx };
        assert(tbl->host_set_provider(host, &prov) == FX_OK);
        g_now_ms += 50u;
        assert(tbl->host_open(host, &g_page, &lcd, VIEW_FACE_LIST, 8u, NULL, NULL) == FX_OK);
        assert(pctx.calls >= 1u);
        uint32_t calls_after_open = pctx.calls;
        assert(tbl->host_get_focus(host) == 0u);
        assert(strcmp(lv_label_get_text(host->controller.view.slots[0].right_obj), "3/4") == 0);

        /* UP from 0 wraps to 2 without rebuilding model. */
        z8ui_page_input_t in_up   = { Z8UI_INPUT_UP, 0, 0, 0 };
        z8ui_page_input_t in_help = { Z8UI_INPUT_HELP, 0, 0, 0 };
        z8ui_page_input_t in_back = { Z8UI_INPUT_BACK, 0, 0, 0 };
        z8ui_page_input_t in_ok   = { Z8UI_INPUT_OK, 0, 0, 0 };
        g_now_ms += 50u;
        assert(tbl->host_view_input(host, &in_up) == FX_OK);
        assert(tbl->host_get_focus(host) == 2u);
        assert(pctx.calls == calls_after_open);

        /* HELP opens modal, UP is swallowed, BACK closes modal (returns FX_OK). */
        g_now_ms += 50u;
        assert(tbl->host_view_input(host, &in_help) == FX_OK);
        assert(tbl->host_is_modal_open(host) == 1);
        g_now_ms += 50u;
        assert(tbl->host_view_input(host, &in_up) == FX_OK);
        assert(tbl->host_get_focus(host) == 2u);
        g_now_ms += 50u;
        assert(tbl->host_view_input(host, &in_back) == FX_OK);
        assert(tbl->host_is_modal_open(host) == 0);

        /* BACK with no modal returns FX_EMPTY so host knows to leave subview. */
        g_now_ms += 50u;
        assert(tbl->host_view_input(host, &in_back) == FX_EMPTY);

        /* Alert modal: open -> UP swallowed -> OK dismisses. */
        g_now_ms += 50u;
        assert(tbl->host_set_alert(host, "Notice", "Switch to Photo Mode") == FX_OK);
        assert(tbl->host_is_modal_open(host) == 1);
        g_now_ms += 50u;
        assert(tbl->host_view_input(host, &in_up) == FX_OK);
        assert(tbl->host_get_focus(host) == 2u);
        g_now_ms += 50u;
        assert(tbl->host_view_input(host, &in_ok) == FX_OK);
        assert(tbl->host_is_modal_open(host) == 0);

        /* Exported utf16_to_utf8 check. */
        const uint16_t u16[] = { 0x4EBAu, 0x8138u, 0u }; /* "人脸" */
        char u8[16];
        assert(tbl->utf16_to_utf8(u8, sizeof(u8), u16) == 6u);
        assert(strcmp(u8, "\xE4\xBA\xBA\xE8\x84\xB8") == 0);

        assert(tbl->host_close(host) == FX_OK);
        assert(tbl->host_set_provider(host, NULL) == FX_OK);
        assert(g_mock_vg.live_images == 0u);
    }

    /* 7. Re-open after bypass clears, simulate in-flight paint -> FX_BUSY guard, then clean close. */
    g_cam.snap.safe_bypass = 0u;
    g_now_ms += 50u;
    assert(tbl->host_open(host, &g_page, &evf, VIEW_ROOT, 0u, read_cam_snapshot, &g_cam) == FX_OK);
    assert(host->attached == 1u);
    atomic_store(&host->native.display.painting, 1);
    assert(tbl->host_close(host) == FX_BUSY);
    assert(host->attached == 1u);
    atomic_store(&host->native.display.painting, 0);
    /* 8. Shared pool arbitration: face overlay blocked with FX_BUSY while Menu attached. */
    {
        z8ui_vg_ops_t vg_ops;
        mock_vg_fill_ops(&vg_ops, 0);
        z8ui_face_model_t *fm = tbl->host_face_model_buf(host);
        assert(fm != NULL);
        memset(fm, 0, sizeof(*fm));
        fm->kind = Z8UI_FACE_SCENE_GUIDE;
        assert(tbl->host_paint_face_overlay(host, &vg_ops, 0, 0, 720, 480, 480, 1u) == FX_BUSY);
    }

    uint32_t submits_before_close = g_submit_calls;
    uint32_t clears_before_close = g_trans_clear_calls;
    assert(tbl->host_close(host) == FX_OK);
    assert(host->attached == 0u && g_surface.attached == NULL);
    /* Quiet page-exit close must release VG cache without flashing clear/submit frames. */
    assert(g_submit_calls == submits_before_close);
    assert(g_trans_clear_calls == clears_before_close);

    /* 9. Stages 2+3+4: All 5 Face LVGL scenes on shared pool (RGB565 thumbnails,
     *    transparent clear, 0/90/270 rotation, dynamic box zero-upload reuse, 0 leaks). */
    {
        z8ui_vg_ops_t vg_ops;
        mock_vg_fill_ops(&vg_ops, 0);
        static uint16_t thumb_a[64u * 64u];
        static uint16_t thumb_b[64u * 64u];
        for (uint32_t i = 0u; i < 64u * 64u; ++i) {
            thumb_a[i] = 0xF800u; /* red */
            thumb_b[i] = 0x07E0u; /* green */
        }
        z8ui_face_model_t *fm = tbl->host_face_model_buf(host);
        assert(fm != NULL);

        /* 9a. 2x4 Avatar Grid (BROWSE + ACTIONS + SOURCE_PICK + DEL_CONFIRM) */
        memset(fm, 0, sizeof(*fm));
        fm->kind = Z8UI_FACE_SCENE_GRID;
        strcpy(fm->u.grid.title, "Registered People");
        strcpy(fm->u.grid.footer_hint, "[OK] Actions  [MENU] Close");
        fm->u.grid.slots[0].valid = 1u; fm->u.grid.slots[0].enabled = 1u;
        fm->u.grid.slots[0].is_active_vip = 1u; fm->u.grid.slots[0].thumb_rgb565 = thumb_a;
        strcpy(fm->u.grid.slots[0].label, "VIP 1 (3/4)");
        fm->u.grid.slots[1].valid = 1u; fm->u.grid.slots[1].enabled = 0u; /* dimmed */
        fm->u.grid.slots[1].thumb_rgb565 = thumb_b;
        strcpy(fm->u.grid.slots[1].label, "VIP 2 (1/4)");
        for (uint8_t mode = 0u; mode < 4u; ++mode) {
            fm->u.grid.mode = mode;
            strcpy(fm->u.grid.del_title, "Delete VIP 1?");
            strcpy(fm->u.grid.del_body, "[OK] Delete  [MENU] Cancel");
            assert(tbl->host_paint_face_overlay(host, &vg_ops, 60, 50, 600, 380, 480, 0u) == FX_OK);
        }

        /* 9b. Sample Inspector Wall (64x64 + 128x128 2x GPU preview) */
        memset(fm, 0, sizeof(*fm));
        fm->kind = Z8UI_FACE_SCENE_INSPECTOR;
        strcpy(fm->u.insp.title, "#1 VIP 1  3/4");
        strcpy(fm->u.insp.meta_line1, "Sharpness: 88  Eye Lock");
        strcpy(fm->u.insp.warn_text, "Tap OK again to delete");
        fm->u.insp.del_armed = 1u;
        fm->u.insp.samples[0].valid = 1u;
        fm->u.insp.samples[0].thumb_rgb565 = thumb_a;
        strcpy(fm->u.insp.samples[0].tag, "Front");
        assert(tbl->host_paint_face_overlay(host, &vg_ops, 60, 50, 600, 380, 480, 0u) == FX_OK);

        /* 9c. Direct Confirm dialog with RGB565 portrait */
        memset(fm, 0, sizeof(*fm));
        fm->kind = Z8UI_FACE_SCENE_CONFIRM;
        fm->u.confirm.phase = 1u; fm->u.confirm.show_btns = 1u; fm->u.confirm.focus_btn = 1u;
        fm->u.confirm.portrait_rgb565 = thumb_a; fm->u.confirm.portrait_w = 64u; fm->u.confirm.portrait_h = 64u;
        strcpy(fm->u.confirm.title, "Register Person");
        strcpy(fm->u.confirm.headline, "Confirm Face Registration?");
        strcpy(fm->u.confirm.btn_ok, "Confirm"); strcpy(fm->u.confirm.btn_cancel, "Cancel");
        assert(tbl->host_paint_face_overlay(host, &vg_ops, 0, 0, 720, 480, 480, 0u) == FX_OK);

        /* 9d. Transparent LiveView Guide + zero-texture-upload reuse across repeated frames */
        memset(fm, 0, sizeof(*fm));
        fm->kind = Z8UI_FACE_SCENE_GUIDE;
        strcpy(fm->u.guide.title, "Aim Face in Box");
        strcpy(fm->u.guide.hint, "Hold steady");
        strcpy(fm->u.guide.footer_hint, "[Shutter] Capture");
        uint32_t clears_before = g_mock_vg.clear_calls;
        g_mock_vg.draw_count = 0u;
        assert(tbl->host_paint_face_overlay(host, &vg_ops, 0, 0, 720, 480, 480, 1u) == FX_OK);
        assert(g_mock_vg.clear_calls == clears_before + 1u);
        assert(lv_obj_get_style_bg_opa(lv_display_get_layer_bottom(host->backend.ui.disp), 0) == LV_OPA_TRANSP);
        /* Center viewfinder pixel (360, 240) MUST stay 100% transparent (no bottom_layer white fill). */
        for (uint32_t di = 0u; di < g_mock_vg.draw_count; ++di) {
            const mock_vg_draw_rec_t *dr = &g_mock_vg.draws[di];
            if (dr->kind == 2u) {
                float sx, sy, tx, ty;
                memcpy(&sx, &dr->image_mtx_f32[0], sizeof(float));
                memcpy(&sy, &dr->image_mtx_f32[4], sizeof(float));
                memcpy(&tx, &dr->image_mtx_f32[6], sizeof(float));
                memcpy(&ty, &dr->image_mtx_f32[7], sizeof(float));
                float iw = (float)g_mock_vg.image_w[dr->image_handle];
                float ih = (float)g_mock_vg.image_h[dr->image_handle];
                float x0 = tx, x1 = tx + sx * iw;
                float y0 = ty, y1 = ty + sy * ih;
                int covers_center = (x0 <= 360.0f && x1 >= 360.0f && y0 <= 240.0f && y1 >= 240.0f);
                assert(!covers_center);
            }
        }
        z8ui_vg_stats_t st1, st2;
        z8ui_draw_openvg_get_stats(host->backend.ui.draw_unit, &st1);
        for (int rep = 0; rep < 5; ++rep) {
            assert(tbl->host_paint_face_overlay(host, &vg_ops, 0, 0, 720, 480, 480, 1u) == FX_OK);
        }
        z8ui_draw_openvg_get_stats(host->backend.ui.draw_unit, &st2);
        assert(st2.cache_misses == st1.cache_misses); /* 0 texture uploads on repeated guide frames */

        /* 9e. 384x96 Enrollment Guidance Card at 0 / 90 / 270 deg rotation */
        memset(fm, 0, sizeof(*fm));
        fm->kind = Z8UI_FACE_SCENE_ENROLL_HUD;
        fm->u.hud.total_steps = 3u; fm->u.hud.steps_done = 1u; fm->u.hud.step_idx = 1u;
        fm->u.hud.stability_pct = 75u; fm->u.hud.thumb_rgb565 = thumb_b;
        strcpy(fm->u.hud.headline, "Turn slightly left");
        strcpy(fm->u.hud.subline, "Step 2/3");
        const uint16_t rots[3] = { 0u, 90u, 270u };
        for (int ri = 0; ri < 3; ++ri) {
            fm->rot_deg = rots[ri];
            int32_t pw = (rots[ri] == 0u) ? 384 : 96;
            int32_t ph = (rots[ri] == 0u) ? 96 : 384;
            assert(tbl->host_paint_face_overlay(host, &vg_ops, 168, 10, pw, ph, 480, 1u) == FX_OK);
        }

        /* Atomic ownership guard checks (FACE_BUSY / MENU_BUSY reject concurrent ops) */
        __atomic_store_n(&host->owner_state, Z8UI_OWNER_FACE_BUSY, __ATOMIC_RELEASE);
        assert(tbl->host_paint_face_overlay(host, &vg_ops, 168, 10, 384, 96, 480, 1u) == FX_BUSY);
        assert(tbl->host_release_face_overlay(host, &vg_ops) == FX_BUSY);
        assert(tbl->host_prepare_face_overlay(host, 0u, 384u, 96u, 0u, NULL) == 0);
        assert(tbl->host_open(host, &g_page, &evf, VIEW_ROOT, 1u, read_cam_snapshot, &g_cam) == FX_BUSY);
        assert(tbl->host_set_fonts(host, NULL, 0, 0, NULL, 0, 0, NULL, 0, 0) == FX_BUSY);
        __atomic_store_n(&host->owner_state, Z8UI_OWNER_IDLE, __ATOMIC_RELEASE);

        /* Orphaned Face -> Menu transition WITHOUT calling host_release_face_overlay():
         * host_open() must detach live Face VG handles and Menu's first paint must destroy
         * them deterministically (zero leaked VGPath/VGPaint/VGImage handles). */
        assert(host->face_active == 1u);
        assert(g_mock_vg.live_paths > 0u || g_mock_vg.live_paints > 0u || g_mock_vg.live_images > 0u);
        evf.epoch += 1u;
        assert(tbl->host_open(host, &g_page, &evf, VIEW_ROOT, 1u, read_cam_snapshot, &g_cam) == FX_OK);
        assert(host->owner_state == Z8UI_OWNER_MENU);
        assert(host->detached_vg.image_count == 0u && host->detached_vg.path_count == 0u && host->detached_vg.paint_count == 0u);
        /* While Menu owns host, Face prepare/paint must reject cleanly and release is a safe no-op. */
        assert(tbl->host_prepare_face_overlay(host, 0u, 384u, 96u, 0u, NULL) == 0);
        assert(tbl->host_paint_face_overlay(host, &vg_ops, 168, 10, 384, 96, 480, 1u) == FX_BUSY);
        assert(tbl->host_release_face_overlay(host, &vg_ops) == FX_OK);
        assert(tbl->host_close(host) == FX_OK);
        assert(host->owner_state == Z8UI_OWNER_IDLE);
        assert(g_mock_vg.live_paths == 0u && g_mock_vg.live_paints == 0u && g_mock_vg.live_images == 0u);

        /* Also verify clean Face release path directly */
        assert(tbl->host_paint_face_overlay(host, &vg_ops, 168, 10, 384, 96, 480, 1u) == FX_OK);
        assert(tbl->host_release_face_overlay(host, &vg_ops) == FX_OK);
        assert(g_mock_vg.live_paths == 0u && g_mock_vg.live_paints == 0u && g_mock_vg.live_images == 0u);
    }
    assert(g_mutex_depth == 0u && g_gfx_depth == 0u);
    assert(g_mock_vg.invalid_handle_errs == 0u);
    assert(g_mock_vg.live_paths == 0u && g_mock_vg.live_paints == 0u && g_mock_vg.live_images == 0u);

    /* Dynamic manifest feature views (VIEW_FEATURE and per-module 0x100+ page IDs) */
    assert(tbl->view_is_config(VIEW_FEATURE) == 1);
    assert(tbl->view_is_config(0x100u) == 1);
    assert(tbl->view_is_config(0x101u) == 1);

    free(host);
    printf("[PASS] test_z8ui_local_integration (entry table + overlay host + LCD/EVF + LUT/AF + non-config + safe_bypass + FX_BUSY + VIEW_FEATURE)\n");
    return 0;
}
