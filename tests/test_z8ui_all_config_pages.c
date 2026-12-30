/**
 * @file test_z8ui_all_config_pages.c
 * Phase 4 full configuration-UI migration verification across all 12 config
 * pages (ROOT, LIVE, LIVE_FORMAT, FILMSIM, LUT, C64, C64_DEL, DIAG, SQ,
 * AF_OPT, AF_MORE, FACEPRIO config) plus exclusion of non-config face
 * enrollment UIs (FACE_LIST, FACE_DETAIL, PHOTO_SOURCE).
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "z8_ui.h"
#include "z8ui_port.h"
#include "z8ui_z8ext_bridge.h"
#include "z8_faceprio_abi.h"
#include "z8_subject_policy_abi.h"
#include "z8_subject_policy_v2_abi.h"
#include "z8_af_b1_abi.h"
#include "mock_vg.h"

typedef struct {
    ExtSnapshot snap;
    ExtC64SlotSummary c64_slots[16];
    uint32_t c64_slot_count;
    uint32_t c64_deleted_mask;
    uint32_t last_action_bit;
    uint32_t action_calls;
    uint32_t sq_reset_calls;
} FullSimCam;

static FullSimCam g_sim;
static uint32_t g_clock = 9000u;
static uint32_t sim_clock_ms(void) { return g_clock; }

/* Stubs for all ext_cfg_* symbols used by table + legacy config pages. */
void ext_cfg_apply_live(uint8_t req, uint8_t mute, uint8_t pb_key) {
    g_sim.snap.live_req = req; g_sim.snap.live_mute = mute; g_sim.snap.live_pb_key = pb_key;
}
void ext_cfg_apply_live_storage(uint8_t st) { g_sim.snap.live_storage = st; }
void ext_cfg_apply_live_format(uint8_t fmt) { g_sim.snap.live_format = fmt; }
uint32_t ext_cfg_get_live_format(void) { return g_sim.snap.live_format; }
void ext_cfg_apply_filmsim(const Z8FilmSimConfig *cfg) { if (cfg) g_sim.snap.fs_cfg = *cfg; }
void ext_cfg_apply_lut(uint8_t m, uint8_t p, uint8_t st, uint8_t lv) {
    g_sim.snap.lut_state.master_on = m; g_sim.snap.lut_state.preview_on = p;
    g_sim.snap.lut_state.still_on = st; g_sim.snap.lut_state.live_on = lv;
}
void ext_cfg_clear_lut(void) { g_sim.snap.lut_state.active_path[0] = 0; g_sim.snap.lut_state.master_on = 0; }
void ext_cfg_reset_lut_preview(void) {}
void ext_cfg_apply_portrait(uint32_t on) { g_sim.snap.portrait_on = on; }
void ext_cfg_apply_c64_limit(uint32_t lim) { g_sim.snap.c64_limit = lim; }
void ext_cfg_apply_c64_hide_c20(uint32_t on) { g_sim.snap.c64_hide_c20 = on; }
void ext_cfg_apply_pref_drive(uint32_t drv) { g_sim.snap.pref_drive = drv; }
void ext_cfg_request_action(uint32_t bit) { g_sim.last_action_bit = bit; ++g_sim.action_calls; }
uint32_t ext_cfg_list_c64_slots(ExtC64SlotSummary *out, uint32_t cap) {
    uint32_t n = 0u;
    for (uint32_t i = 0u; i < g_sim.c64_slot_count && n < cap; ++i) {
        if (g_sim.c64_deleted_mask & (1u << i)) continue;
        out[n++] = g_sim.c64_slots[i];
    }
    return n;
}
int ext_cfg_delete_c64_slot(uint32_t idx) {
    for (uint32_t i = 0u; i < g_sim.c64_slot_count; ++i) {
        if (g_sim.c64_slots[i].idx == idx) {
            g_sim.c64_deleted_mask |= (1u << i);
            if (g_sim.snap.c64_used_slots > 0u) --g_sim.snap.c64_used_slots;
            return 0;
        }
    }
    return -1;
}
void ext_cfg_apply_sq_master(uint32_t on) { g_sim.snap.sq_master_on = on; }
void ext_cfg_apply_sq_reset_mode(void) { g_sim.snap.sq_mode = 0u; ++g_sim.sq_reset_calls; }
void ext_cfg_follow_subject(uint32_t on) { g_sim.snap.af_follow_subject = on; }
void ext_cfg_bird_af(uint32_t on) { g_sim.snap.af_bird_on = on; }
void ext_cfg_apply_af_opt(uint32_t m, uint32_t p, uint32_t pfm, uint32_t bfm, uint32_t w2) {
    g_sim.snap.af_master_on = m; g_sim.snap.af_preset = p;
    g_sim.snap.af_pol_feat_mask = pfm; g_sim.snap.af_b1_feat_mask = bfm; g_sim.snap.af_wave2_on = w2;
}
void ext_cfg_apply_af_c2(uint32_t mode) { g_sim.snap.af_c2_hd_mode = mode; }
void ext_cfg_apply_faceprio(uint32_t mode, uint32_t bb, uint32_t sens, uint32_t mvip, uint32_t hk) {
    g_sim.snap.fp_mode = mode; g_sim.snap.fp_blue_box_on = bb; g_sim.snap.fp_sensitivity = sens;
    g_sim.snap.fp_multi_vip_policy = mvip; g_sim.snap.fp_hotkey_btn = hk;
}
void ext_cfg_apply_face_auto_learn(uint32_t on) { g_sim.snap.fp_auto_learn_on = on; }
uint32_t z8_faceprio_enrolled_count(void) { return 2u; }
void z8_af_preset_params(uint32_t preset, uint32_t *out_pol_profile,
                         uint32_t *out_pol_mask, uint32_t *out_b1_mask, uint8_t *out_wave2)
{
    (void)preset;
    if (out_pol_profile) *out_pol_profile = 0u;
    if (out_pol_mask) *out_pol_mask = Z8_POL_FEAT_STICKY | Z8_POL_FEAT_COAST_REACQ;
    if (out_b1_mask) *out_b1_mask = Z8_B1_FEAT_COAST_REFRESH;
    if (out_wave2) *out_wave2 = 1u;
}

const Z8UiText k_fp_m_reid  = LABEL4("VIP Re-ID", "VIP 重识别", "VIP 重識別", "VIP 再識別");
const Z8UiText k_fp_m_left  = LABEL4("Left", "左侧", "左側", "左");
const Z8UiText k_fp_m_right = LABEL4("Right", "右侧", "右側", "右");
const Z8UiText k_af_strategy[4] = {
    LABEL4("Standard", "标准", "標準", "標準"),
    LABEL4("Panasonic style", "松下风格", "松下風格", "パナソニック風"),
    LABEL4("Sony style", "索尼风格", "索尼風格", "ソニー風"),
    LABEL4("Hybrid", "融合", "融合", "MIX"),
};

static void read_full_snap(void *ud, ExtSnapshot *out) { *out = ((FullSimCam *)ud)->snap; }

int main(void)
{
    memset(&g_sim, 0, sizeof(g_sim));
    g_sim.snap.c64_limit = 9u;
    g_sim.snap.c64_used_slots = 12u;
    g_sim.snap.sq_mode = 4u;
    g_sim.snap.af_master_on = 1u;
    g_sim.c64_slot_count = 12u;
    for (uint32_t i = 0u; i < 12u; ++i) {
        g_sim.c64_slots[i].idx = (uint8_t)(9u + i);
        g_sim.c64_slots[i].slot_num = (uint8_t)(10u + i);
        snprintf(g_sim.c64_slots[i].name, sizeof(g_sim.c64_slots[i].name), "FILM_%u", i + 1u);
    }

    /* Non-config face enrollment views MUST be excluded from LVGL config migration. */
    assert(z8ui_view_is_config(VIEW_FACE_LIST) == 0);
    assert(z8ui_view_is_config(VIEW_FACE_DETAIL) == 0);
    assert(z8ui_view_is_config(VIEW_PHOTO_SOURCE) == 0);

    mock_vg_state_t vg_st;
    mock_vg_init(&vg_st);
    mock_vg_bind(&vg_st);
    z8ui_vg_ops_t ops;
    mock_vg_fill_ops(&ops, 1);

    uint8_t *pool = (uint8_t *)malloc(LV_MEM_SIZE);
    z8ui_context_t *ui = (z8ui_context_t *)malloc(sizeof(*ui));
    z8ui_menu_controller_t *ctrl = (z8ui_menu_controller_t *)malloc(sizeof(*ctrl));
    assert(pool && ui && ctrl);
    assert(z8ui_init(ui, pool, LV_MEM_SIZE, 720u, 480u, sim_clock_ms) == 0);
    assert(z8ui_menu_controller_init(ctrl, ui, VIEW_ROOT, EXT_LANG_EN, read_full_snap, &g_sim) == 0);

    z8ui_page_input_t in_ok   = { Z8UI_INPUT_OK, 0, 0, 0 };
    z8ui_page_input_t in_back = { Z8UI_INPUT_BACK, 0, 0, 0 };

    /* 1. Render all 12 config pages in all 4 languages without error. */
    const uint32_t all_cfg_views[12] = {
        VIEW_ROOT, VIEW_LIVE, VIEW_LIVE_FORMAT, VIEW_FILMSIM, VIEW_LUT,
        VIEW_C64, VIEW_C64_DEL, VIEW_DIAG, VIEW_SQ, VIEW_AF_OPT, VIEW_AF_MORE, VIEW_FACEPRIO
    };
    for (size_t i = 0; i < 12u; ++i) {
        assert(z8ui_view_is_config(all_cfg_views[i]) == 1);
        ctrl->current_page = all_cfg_views[i];
        for (uint32_t lang = EXT_LANG_EN; lang <= EXT_LANG_JA; ++lang) {
            ctrl->lang = lang;
            assert(z8ui_menu_controller_sync(ctrl) == 0);
            assert(ctrl->view.row_count >= 2u);
            assert(z8ui_paint(ui, &ops, 0, 0, 720, 480, 480) == 0);
        }
    }
    ctrl->lang = EXT_LANG_EN;

    /* 2. VIEW_C64 -> cycle limit, toggle hide_c20, enter VIEW_C64_DEL, paginate & 2-click delete. */
    ctrl->current_page = VIEW_C64;
    assert(z8ui_menu_controller_sync(ctrl) == 0);
    z8ui_page_view_set_focus(&ctrl->view, 0u);
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_sim.snap.c64_limit == 64u);
    z8ui_page_view_set_focus(&ctrl->view, 1u);
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_sim.snap.c64_hide_c20 == 1u);
    z8ui_page_view_set_focus(&ctrl->view, 2u); /* Delete C64 link */
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(ctrl->current_page == VIEW_C64_DEL);
    assert(ctrl->view.row_count == 11u); /* 10 items + Next Page (no Back row) */
    /* Verify 1-row lookahead scroll on 11 rows (7 visible, max_top=4):
     * DOWN to row 6 (last visible) reveals row 7 immediately (scroll_top=1);
     * JUMP to row 10 -> scroll_top=4; UP through 9..5 keeps scroll_top=4;
     * UP to row 4 (first visible) immediately reveals row 3 (scroll_top=3). */
    z8ui_page_view_set_focus(&ctrl->view, 5u);
    assert(ctrl->view.scroll_top == 0u);
    z8ui_page_view_set_focus(&ctrl->view, 6u);
    assert(ctrl->view.scroll_top == 1u);
    z8ui_page_view_set_focus(&ctrl->view, 10u);
    assert(ctrl->view.scroll_top == 4u);
    z8ui_page_view_set_focus(&ctrl->view, 9u);
    assert(ctrl->view.scroll_top == 4u);
    z8ui_page_view_set_focus(&ctrl->view, 5u);
    assert(ctrl->view.scroll_top == 4u);
    z8ui_page_view_set_focus(&ctrl->view, 4u);
    assert(ctrl->view.scroll_top == 3u);
    z8ui_page_view_set_focus(&ctrl->view, 3u);
    assert(ctrl->view.scroll_top == 2u);
    /* First press arms deletion, second press deletes slot idx=9. */
    z8ui_page_view_set_focus(&ctrl->view, 0u);
    assert(ctrl->view.scroll_top == 0u);
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_sim.snap.c64_used_slots == 12u);
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_sim.snap.c64_used_slots == 11u);
    assert(z8ui_menu_controller_input(ctrl, &in_back) == 0);
    assert(ctrl->current_page == VIEW_C64);

    /* 3. VIEW_DIAG -> 2-click armed Reset All Defaults. */
    ctrl->current_page = VIEW_DIAG;
    assert(z8ui_menu_controller_sync(ctrl) == 0);
    uint32_t act0 = g_sim.action_calls;
    z8ui_page_view_set_focus(&ctrl->view, 4u);
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_sim.action_calls == act0 && ctrl->diag_reset_armed == 1u);
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_sim.action_calls == act0 + 1u && g_sim.last_action_bit == Z8_NF_ACT_RESET_ALL);
    assert(ctrl->diag_reset_done == 1u);

    /* 4. VIEW_SQ -> toggle master & reset mode. */
    ctrl->current_page = VIEW_SQ;
    assert(z8ui_menu_controller_sync(ctrl) == 0);
    z8ui_page_view_set_focus(&ctrl->view, 0u);
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_sim.snap.sq_master_on == 1u);
    z8ui_page_view_set_focus(&ctrl->view, 2u);
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_sim.snap.sq_mode == 0u && g_sim.sq_reset_calls == 1u);

    /* 5. VIEW_AF_OPT & VIEW_AF_MORE -> bird toggle, follow_subject grey-out, subpage nav. */
    ctrl->current_page = VIEW_AF_OPT;
    assert(z8ui_menu_controller_sync(ctrl) == 0);
    z8ui_page_view_set_focus(&ctrl->view, 0u); /* Bird AF */
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_sim.snap.af_bird_on == 1u);
#ifdef Z8_BIRD_MENU_AVAILABLE
    const uint32_t af_shift = 1u;
#else
    const uint32_t af_shift = 0u;
#endif
    z8ui_page_view_set_focus(&ctrl->view, 2u + af_shift); /* Follow Subject -> greys out Preset */
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_sim.snap.af_follow_subject == 1u);
    assert(ctrl->view.slots[3u + af_shift].state == Z8UI_ROW_GREY);
    uint32_t preset_before = g_sim.snap.af_preset;
    z8ui_page_view_set_focus(&ctrl->view, 3u + af_shift);
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_sim.snap.af_preset == preset_before); /* grey row blocked */
    z8ui_page_view_set_focus(&ctrl->view, 8u + af_shift); /* Advanced AF link -> VIEW_AF_MORE */
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(ctrl->current_page == VIEW_AF_MORE);
    z8ui_page_view_set_focus(&ctrl->view, 0u); /* Sticky Lock */
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert((g_sim.snap.af_pol_feat_mask & Z8_POL_FEAT_STICKY) != 0u);

    /* 6. VIEW_FACEPRIO (pure config only) -> mode, blue box, sensitivity, auto-learn. */
    ctrl->current_page = VIEW_FACEPRIO;
    assert(z8ui_menu_controller_sync(ctrl) == 0);
    z8ui_page_view_set_focus(&ctrl->view, 0u); /* Mode Off -> REID */
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_sim.snap.fp_mode == Z8_FP_MODE_REID);
    z8ui_page_view_set_focus(&ctrl->view, 1u); /* Blue Box */
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_sim.snap.fp_blue_box_on == 1u);
    z8ui_page_view_set_focus(&ctrl->view, 4u); /* Auto-Learn */
    assert(z8ui_menu_controller_input(ctrl, &in_ok) == 0);
    assert(g_sim.snap.fp_auto_learn_on == 1u);

#ifdef Z8_BIRD_MENU_AVAILABLE
    /* 6b. Bird AF settings submenu (VIEW_BIRD): gray when off, active when on. */
    assert(z8ui_view_is_config(VIEW_BIRD) == 1);
    g_sim.snap.af_bird_on = 0u;
    ctrl->current_page = VIEW_BIRD;
    assert(z8ui_menu_controller_sync(ctrl) == 0);
    assert(ctrl->scratch_model.page_id == VIEW_BIRD);
    assert(ctrl->scratch_model.count == 5u);
    assert(ctrl->scratch_model.rows[0].state == Z8UI_ROW_GREY);
    g_sim.snap.af_bird_on = 1u;
    assert(z8ui_menu_controller_sync(ctrl) == 0);
    assert(ctrl->scratch_model.rows[0].kind == Z8UI_ROW_CHOICE && ctrl->scratch_model.rows[0].state == Z8UI_ROW_SHOW);
    assert(ctrl->scratch_model.rows[3].kind == Z8UI_ROW_TOGGLE && ctrl->scratch_model.rows[3].checked == 1u);
    assert(ctrl->scratch_model.rows[4].kind == Z8UI_ROW_TOGGLE && ctrl->scratch_model.rows[4].checked == 0u);
#endif

    /* 7. Non-config view request cleanly returns -2 for native handoff. */
    ctrl->current_page = VIEW_PHOTO_SOURCE;
    assert(z8ui_menu_controller_sync(ctrl) == -2 && ctrl->non_config_requested == 1u);

    assert(z8ui_paint(ui, &ops, 0, 0, 720, 480, 480) == 0);
    lv_mem_monitor_t mon;
    lv_mem_monitor(&mon);
    z8ui_menu_controller_deinit(ctrl);
    z8ui_release_vg(ui, &ops);
    assert(vg_st.live_paths == 0u && vg_st.live_paints == 0u && vg_st.live_images == 0u);
    assert(vg_st.invalid_handle_errs == 0u);
    z8ui_deinit(ui);
    free(ctrl); free(ui); free(pool);
    printf("[PASS] all 12 config pages (4 languages + C64_DEL + DIAG reset + SQ + AF grey-out + FACEPRIO config, max_heap=%zu B, 0 leaks)\n",
           mon.max_used);
    return 0;
}
