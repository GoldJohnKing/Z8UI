/**
 * @file test_z8ui_lut_pilot.c
 * Phase 2 pilot test: real modules/lut-3d/ui/lut_page.c + core/ui/z8_ui.c
 * rendered and driven interactively through Z8UI (LVGL 9.6.1 + OpenVG Draw Unit).
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "z8_ui.h"
#include "z8ui_port.h"
#include "z8ui_z8ext_bridge.h"
#include "mock_vg.h"

typedef struct {
    ExtSnapshot snap;
    uint32_t apply_lut_calls;
    uint32_t clear_lut_calls;
    uint32_t reset_pool_calls;
    uint32_t apply_live_calls;
    uint32_t apply_filmsim_calls;
    int lut_disabled_stub;
} SimCam;

static SimCam g_cam;
static uint32_t g_now_ms = 2000u;
static uint32_t pilot_clock_ms(void) { return g_now_ms; }

void ext_cfg_apply_lut(uint8_t master, uint8_t preview, uint8_t still_on, uint8_t live_on)
{
    ++g_cam.apply_lut_calls;
    if (g_cam.lut_disabled_stub) {
        return;
    }
    g_cam.snap.lut_state.master_on = master ? 1u : 0u;
    g_cam.snap.lut_state.preview_on = preview ? 1u : 0u;
    g_cam.snap.lut_state.still_on = still_on ? 1u : 0u;
    g_cam.snap.lut_state.live_on = live_on ? 1u : 0u;
}

void ext_cfg_clear_lut(void)
{
    ++g_cam.clear_lut_calls;
    g_cam.snap.lut_state.active_path[0] = 0;
    g_cam.snap.lut_state.master_on = 0u;
}

void ext_cfg_reset_lut_preview(void) { ++g_cam.reset_pool_calls; }

void ext_cfg_apply_live(uint8_t req, uint8_t mute, uint8_t pb_key)
{
    ++g_cam.apply_live_calls;
    g_cam.snap.live_req = req;
    g_cam.snap.live_mute = mute;
    g_cam.snap.live_pb_key = pb_key;
}
void ext_cfg_apply_live_storage(uint8_t storage_target) { g_cam.snap.live_storage = storage_target; }
void ext_cfg_apply_live_format(uint8_t format) { g_cam.snap.live_format = format; }
uint32_t ext_cfg_get_live_format(void) { return g_cam.snap.live_format; }
void ext_cfg_apply_filmsim(const Z8FilmSimConfig *cfg)
{
    ++g_cam.apply_filmsim_calls;
    if (cfg) g_cam.snap.fs_cfg = *cfg;
}
void ext_cfg_apply_portrait(uint32_t on) { g_cam.snap.portrait_on = on; }
void ext_cfg_request_action(uint32_t act_bit) { (void)act_bit; }
void ext_cfg_apply_c64_limit(uint32_t lim) { (void)lim; }
void ext_cfg_apply_c64_hide_c20(uint32_t on) { (void)on; }
void ext_cfg_apply_pref_drive(uint32_t drv) { (void)drv; }
uint32_t ext_cfg_list_c64_slots(ExtC64SlotSummary *out, uint32_t cap) { (void)out; (void)cap; return 0u; }
int ext_cfg_delete_c64_slot(uint32_t idx) { (void)idx; return 0; }
void ext_cfg_apply_sq_master(uint32_t on) { (void)on; }
void ext_cfg_apply_sq_reset_mode(void) {}
void ext_cfg_follow_subject(uint32_t on) { (void)on; }
void ext_cfg_bird_af(uint32_t on) { (void)on; }
void ext_cfg_apply_af_opt(uint32_t m, uint32_t p, uint32_t pfm, uint32_t bfm, uint32_t w2) { (void)m; (void)p; (void)pfm; (void)bfm; (void)w2; }
void ext_cfg_apply_af_c2(uint32_t mode) { (void)mode; }
void ext_cfg_apply_faceprio(uint32_t m, uint32_t bb, uint32_t s, uint32_t mv, uint32_t hk) { (void)m; (void)bb; (void)s; (void)mv; (void)hk; }
void ext_cfg_apply_face_auto_learn(uint32_t on) { (void)on; }
uint32_t z8_faceprio_enrolled_count(void) { return 0u; }
void z8_af_preset_params(uint32_t preset, uint32_t *out_pol_profile,
                         uint32_t *out_pol_mask, uint32_t *out_b1_mask, uint8_t *out_wave2)
{
    (void)preset;
    if (out_pol_profile) *out_pol_profile = 0u;
    if (out_pol_mask) *out_pol_mask = 0u;
    if (out_b1_mask) *out_b1_mask = 0u;
    if (out_wave2) *out_wave2 = 0u;
}
/* Shared text constants normally exported by ext_menu_ui.c (used by root_page.c). */
const Z8UiText k_fp_m_reid  = LABEL4("VIP Re-ID", "VIP 重识别", "VIP 重識別", "VIP 再識別");
const Z8UiText k_fp_m_left  = LABEL4("Left", "左侧", "左側", "左");
const Z8UiText k_fp_m_right = LABEL4("Right", "右侧", "右側", "右");
const Z8UiText k_af_strategy[4] = {
    LABEL4("Balanced", "均衡", "均衡", "バランス"),
    LABEL4("Stick", "锁定", "鎖定", "追従"),
    LABEL4("Responsive", "灵敏", "靈敏", "敏速"),
    LABEL4("Custom", "自定义", "自訂", "カスタム"),
};

static void read_sim_snapshot(void *ud, ExtSnapshot *out)
{
    SimCam *cam = (SimCam *)ud;
    *out = cam->snap;
}

static void init_sim_cam(int lut_stub)
{
    memset(&g_cam, 0, sizeof(g_cam));
    g_cam.lut_disabled_stub = lut_stub;
    g_cam.snap.safe_bypass = 0u;
    g_cam.snap.lut_state.master_on = 0u;
    g_cam.snap.lut_state.preview_on = 1u;
    g_cam.snap.lut_state.still_on = 0u;
    g_cam.snap.lut_state.live_on = 0u;
    if (!lut_stub) {
        strcpy(g_cam.snap.lut_state.active_path, "cinematic.cube");
    }
}

static void test_lut_page_pilot(void)
{
    init_sim_cam(0);
    mock_vg_state_t vg_st;
    mock_vg_init(&vg_st);
    mock_vg_bind(&vg_st);
    z8ui_vg_ops_t ops;
    mock_vg_fill_ops(&ops, 1);

    uint8_t *pool = (uint8_t *)malloc(LV_MEM_SIZE);
    z8ui_context_t *ui = (z8ui_context_t *)malloc(sizeof(*ui));
    z8ui_menu_controller_t *ctrl = (z8ui_menu_controller_t *)malloc(sizeof(*ctrl));
    assert(pool && ui && ctrl);

    assert(z8ui_init(ui, pool, LV_MEM_SIZE, 720u, 480u, pilot_clock_ms) == 0);
    assert(z8ui_menu_controller_init(ctrl, ui, VIEW_LUT, EXT_LANG_EN, read_sim_snapshot, &g_cam) == 0);

    assert(ctrl->view.row_count == 7u);
    assert(ctrl->view.slots[0].kind == Z8UI_ROW_TOGGLE && ctrl->view.slots[0].checked == 0u);
    assert(ctrl->view.slots[1].kind == Z8UI_ROW_TOGGLE && ctrl->view.slots[1].checked == 1u);
    assert(ctrl->view.slots[2].kind == Z8UI_ROW_TOGGLE && ctrl->view.slots[2].checked == 0u);
    assert(ctrl->view.slots[3].kind == Z8UI_ROW_TOGGLE && ctrl->view.slots[3].checked == 0u);
    assert(ctrl->view.slots[4].kind == Z8UI_ROW_ACTION);
    assert(ctrl->view.slots[5].kind == Z8UI_ROW_ACTION);
    assert(ctrl->view.slots[6].kind == Z8UI_ROW_INFO);
    assert(strcmp(ctrl->view.slots[6].cached_value, "cinematic.cube") == 0);

    (void)z8ui_update(ui);
    assert(ui->flush_count == 0u);
    assert(z8ui_paint(ui, &ops, 0, 0, 720, 480, 480) == 0);
    assert(ui->flush_count == 1u);
    assert(vg_st.error == 0u);

    uint32_t creates0 = ctrl->view.widget_creates;
    uint32_t updates0 = ctrl->view.text_updates;
    assert(z8ui_menu_controller_sync(ctrl) == 0);
    assert(ctrl->view.widget_creates == creates0);
    assert(ctrl->view.text_updates == updates0);

    z8ui_page_input_t in_up   = { Z8UI_INPUT_UP, 0, 0, 0 };
    z8ui_page_input_t in_down = { Z8UI_INPUT_DOWN, 0, 0, 0 };
    z8ui_page_input_t in_ok   = { Z8UI_INPUT_OK, 0, 0, 0 };
    /* UP from row 0 wraps directly to last real row (6), never a Back row. */
    assert(z8ui_menu_controller_input(ctrl, &in_up) == 0);
    assert(ctrl->view.focus_idx == 6u);
    assert(z8ui_menu_controller_input(ctrl, &in_down) == 0);
    assert(ctrl->view.focus_idx == 0u);

    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_cam.apply_lut_calls == 1u);
    assert(g_cam.snap.lut_state.master_on == 1u);
    assert(ctrl->view.slots[0].checked == 1u);
    assert(lv_obj_has_state(ctrl->view.slots[0].switch_obj, LV_STATE_CHECKED));

    lv_obj_update_layout(ctrl->view.root);
    lv_area_t row1_box;
    lv_obj_get_coords(ctrl->view.slots[1].row_obj, &row1_box);
    z8ui_page_input_t in_tap = {
        Z8UI_INPUT_TOUCH_TAP,
        (int16_t)((row1_box.x1 + row1_box.x2) / 2),
        (int16_t)((row1_box.y1 + row1_box.y2) / 2),
        0,
    };
    assert(z8ui_menu_controller_input(ctrl, &in_tap) == 0);
    assert(ctrl->view.focus_idx == 1u);
    assert(g_cam.apply_lut_calls == 2u);
    assert(g_cam.snap.lut_state.preview_on == 0u);
    assert(ctrl->view.slots[1].checked == 0u);

    z8ui_page_input_t in_dial1 = { Z8UI_INPUT_REAR_DIAL, 0, 0, 1 };
    assert(z8ui_menu_controller_input(ctrl, &in_dial1) == 0);
    assert(ctrl->view.focus_idx == 2u);
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_cam.snap.lut_state.still_on == 1u);

    z8ui_page_input_t in_fdial1 = { Z8UI_INPUT_FRONT_DIAL, 0, 0, 1 };
    assert(z8ui_menu_controller_input(ctrl, &in_fdial1) == 0);
    assert(ctrl->view.focus_idx == 3u);
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_cam.snap.lut_state.live_on == 1u);

    z8ui_page_input_t in_help = { Z8UI_INPUT_HELP, 0, 0, 0 };
    z8ui_page_input_t in_back = { Z8UI_INPUT_BACK, 0, 0, 0 };
    assert(z8ui_menu_controller_input(ctrl, &in_help) == 0);
    assert(ctrl->view.help_visible == 1u);
    assert(z8ui_paint(ui, &ops, 0, 0, 720, 480, 480) == 0);
    assert(z8ui_menu_controller_input(ctrl, &in_back) == 0);
    assert(ctrl->view.help_visible == 0u);
    assert(ctrl->current_page == VIEW_LUT);

    assert(z8ui_menu_controller_input(ctrl, &in_down) == 0);
    assert(ctrl->view.focus_idx == 4u);
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_cam.clear_lut_calls == 1u);
    assert(strcmp(ctrl->view.slots[6].cached_value, "None") == 0);
    assert(ctrl->view.slots[0].checked == 0u);

    assert(z8ui_menu_controller_input(ctrl, &in_down) == 0);
    assert(ctrl->view.focus_idx == 5u);
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_cam.reset_pool_calls == 1u);

    uint32_t calls_before = g_cam.apply_lut_calls + g_cam.clear_lut_calls + g_cam.reset_pool_calls;
    assert(z8ui_menu_controller_input(ctrl, &in_down) == 0);
    assert(ctrl->view.focus_idx == 6u);
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_cam.apply_lut_calls + g_cam.clear_lut_calls + g_cam.reset_pool_calls == calls_before);

    assert(z8ui_paint(ui, &ops, 0, 0, 720, 480, 480) == 0);
    lv_mem_monitor_t mon;
    lv_mem_monitor(&mon);
    z8ui_vg_stats_t vst;
    z8ui_draw_openvg_get_stats(ui->draw_unit, &vst);
    assert(vst.vg_errors == 0u);
    assert(vst.cache_hits > 0u);

    assert(z8ui_menu_controller_input(ctrl, &in_back) == 0);
    assert(ctrl->current_page == VIEW_ROOT);
    assert(ctrl->view.row_count > 0u);
    assert(z8ui_paint(ui, &ops, 0, 0, 720, 480, 480) == 0);

    ctrl->current_page = VIEW_LUT;
    for (uint32_t lang = EXT_LANG_EN; lang <= EXT_LANG_JA; ++lang) {
        ctrl->lang = lang;
        assert(z8ui_menu_controller_sync(ctrl) == 0);
        assert(ctrl->view.slots[1].cached_label[0] != 0);
        assert(z8ui_paint(ui, &ops, 0, 0, 720, 480, 480) == 0);
    }

    const uint32_t table_pages[] = { VIEW_ROOT, VIEW_LIVE, VIEW_LIVE_FORMAT, VIEW_FILMSIM };
    for (size_t i = 0; i < sizeof(table_pages) / sizeof(table_pages[0]); ++i) {
        ctrl->lang = EXT_LANG_EN;
        ctrl->current_page = table_pages[i];
        assert(z8ui_menu_controller_sync(ctrl) == 0);
        assert(ctrl->view.row_count > 0u);
        assert(z8ui_paint(ui, &ops, 0, 0, 720, 480, 480) == 0);
    }

    g_cam.snap.safe_bypass = 1u;
    assert(z8ui_menu_controller_sync(ctrl) == 1);
    assert(ctrl->bypass_active == 1u);

    z8ui_menu_controller_deinit(ctrl);
    z8ui_release_vg(ui, &ops);
    assert(vg_st.live_paths == 0u && vg_st.live_paints == 0u && vg_st.live_images == 0u);
    assert(vg_st.invalid_handle_errs == 0u);
    z8ui_deinit(ui);

    printf("[PASS] lut_page.c pilot + all Z8UI_PAGE views (heap used=%zu/%zu B, max_used=%zu B, vg_hits=%u, vg_misses=%u, 0 leaks)\n",
           mon.total_size - mon.free_size, mon.total_size, mon.max_used,
           vst.cache_hits, vst.cache_misses);

    free(ctrl);
    free(ui);
    free(pool);
}

static void test_lut_disabled_stub_path(void)
{
    init_sim_cam(1);
    mock_vg_state_t vg_st;
    mock_vg_init(&vg_st);
    mock_vg_bind(&vg_st);
    z8ui_vg_ops_t ops;
    mock_vg_fill_ops(&ops, 0);

    uint8_t *pool = (uint8_t *)malloc(LV_MEM_SIZE);
    z8ui_context_t *ui = (z8ui_context_t *)malloc(sizeof(*ui));
    z8ui_menu_controller_t *ctrl = (z8ui_menu_controller_t *)malloc(sizeof(*ctrl));
    assert(pool && ui && ctrl);

    assert(z8ui_init(ui, pool, LV_MEM_SIZE, 720u, 480u, pilot_clock_ms) == 0);
    assert(z8ui_menu_controller_init(ctrl, ui, VIEW_LUT, EXT_LANG_EN, read_sim_snapshot, &g_cam) == 0);
    assert(ctrl->view.row_count == 7u);
    assert(strcmp(ctrl->view.slots[6].cached_value, "None") == 0);
    assert(z8ui_paint(ui, &ops, 0, 0, 720, 480, 480) == 0);

    z8ui_page_input_t in_ok   = { Z8UI_INPUT_OK, 0, 0, 0 };
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_cam.apply_lut_calls == 1u);
    assert(g_cam.snap.lut_state.master_on == 0u);
    assert(ctrl->view.slots[0].checked == 0u);

    z8ui_menu_controller_deinit(ctrl);
    z8ui_release_vg(ui, &ops);
    assert(vg_st.live_paths == 0u && vg_st.live_paints == 0u && vg_st.live_images == 0u);
    z8ui_deinit(ui);
    free(ctrl);
    free(ui);
    free(pool);
    printf("[PASS] lut_page.c disabled lut-3d stub path + non-scissor fallback (0 leaks)\n");
}

int main(void)
{
    test_lut_page_pilot();
    test_lut_disabled_stub_path();
    printf("ALL Z8UI LUT PILOT TESTS PASSED!\n");
    return 0;
}
