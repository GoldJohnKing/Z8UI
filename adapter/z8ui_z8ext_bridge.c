/**
 * @file z8ui_z8ext_bridge.c
 * Full configuration-UI bridge (zero .data/.bss, pure integer).
 */
#include "z8ui_z8ext_bridge.h"
#include "z8_faceprio_abi.h"
#include "z8_subject_policy_abi.h"
#include "z8_subject_policy_v2_abi.h"
#include "z8_af_b1_abi.h"

enum { Z8UI_C64_DEL_PAGE_SIZE = 10u };

int z8ui_view_is_config(uint32_t view_id)
{
    if (view_id >= 0x100u) {
        return 1; /* Per-module VIEW_FEATURE page IDs (0x100 + feature_index) */
    }
    if (z8ui_page(view_id) != NULL) {
        return 1;
    }
    switch (view_id) {
        case VIEW_C64:
        case VIEW_C64_DEL:
        case VIEW_DIAG:
        case VIEW_SQ:
        case VIEW_FACEPRIO:
        case VIEW_AF_OPT:
        case VIEW_AF_MORE:
#ifdef Z8_BIRD_MENU_AVAILABLE
        case VIEW_BIRD:
#endif
        case VIEW_FEATURE:
            return 1;
        /* Explicitly excluded non-config face enrollment UIs. */
        case VIEW_FACE_LIST:
        case VIEW_FACE_DETAIL:
        case VIEW_PHOTO_SOURCE:
        default:
            return 0;
    }
}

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
    dst[n] = 0;
    return n;
}

static void str_set(char *dst, size_t cap, const char *src)
{
    if (!dst || cap == 0u) return;
    size_t i = 0u;
    if (src) {
        while (i + 1u < cap && src[i]) {
            dst[i] = src[i];
            ++i;
        }
    }
    dst[i] = 0;
}

static void str_cat(char *dst, size_t cap, const char *src)
{
    if (!dst || !src || cap == 0u) return;
    size_t i = 0u;
    while (i < cap && dst[i]) ++i;
    while (i + 1u < cap && *src) dst[i++] = *src++;
    if (i < cap) dst[i] = 0;
}

static void str_cat_u32(char *dst, size_t cap, uint32_t v)
{
    char tmp[12];
    uint32_t n = 0u;
    do { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; } while (v);
    char rev[12];
    for (uint32_t i = 0u; i < n; ++i) rev[i] = tmp[n - 1u - i];
    rev[n] = 0;
    str_cat(dst, cap, rev);
}

static const char *pick_str4(uint32_t lang, const char *en, const char *sc,
                             const char *tc, const char *ja)
{
    if (lang == EXT_LANG_ZH_CN) return sc;
    if (lang == EXT_LANG_ZH_TW) return tc;
    if (lang == EXT_LANG_JA)    return ja;
    return en;
}

static const char *default_page_title(uint32_t view_id, uint32_t lang)
{
    switch (view_id) {
        case VIEW_ROOT:
            return pick_str4(lang, "Z8 Extensions", "Z8 扩展设置", "Z8 擴展設定", "Z8 拡張設定");
        case VIEW_LIVE:
            return pick_str4(lang, "Live Photo", "实况照片", "實況照片", "ライブフォト");
        case VIEW_FILMSIM:
            return pick_str4(lang, "Film Sim / HDF", "胶片模拟 / HDF", "膠片模擬 / HDF", "フィルム / HDF");
        case VIEW_LUT:
            return pick_str4(lang, "3D LUT Grading", "3D LUT 调色", "3D LUT 調色", "3D LUT 調整");
        case VIEW_C64:
            return pick_str4(lang, "C64 Slots", "C64 滤镜槽", "C64 濾鏡槽", "C64 枠");
        case VIEW_DIAG:
            return pick_str4(lang, "Diagnostics & Reset", "诊断与恢复默认", "系統與恢復預設", "情報と初期化");
        case VIEW_SQ:
            return pick_str4(lang, "Slow & Quick (S&Q)", "慢与快动作 (S&Q)", "慢與快動作 (S&Q)", "スロー&クイック (S&Q)");
        case VIEW_FACEPRIO:
            return pick_str4(lang, "Face Priority & Reg", "人脸优先与注册", "人臉優先與註冊", "顔優先・登録");
        case VIEW_AF_OPT:
            return pick_str4(lang, "AF Strategy", "对焦策略", "對焦策略", "AF 方式");
        case VIEW_AF_MORE:
            return pick_str4(lang, "AF Advanced", "对焦高级设置", "對焦進階設定", "AF 詳細設定");
#ifdef Z8_BIRD_MENU_AVAILABLE
        case VIEW_BIRD:
            return pick_str4(lang, "Bird AF settings", "鸟类对焦设置", "鳥類對焦設定", "鳥 AF の設定");
#endif
        case VIEW_C64_DEL:
            return pick_str4(lang, "Delete C10-64", "删除机内 C10-64", "刪除機內 C10-64", "機内 C10-64 削除");
        case VIEW_LIVE_FORMAT:
            return pick_str4(lang, "Live Photo Format", "实况照片格式", "實況照片格式", "ライブフォト形式");
        case VIEW_FACE_LIST:
            return pick_str4(lang, "Registered People", "已注册人脸", "已註冊人臉列表", "登録リスト");
        case VIEW_FACE_DETAIL:
            return pick_str4(lang, "Person Details", "人像管理", "人像設定", "人物詳細");
        case VIEW_PHOTO_SOURCE:
            return pick_str4(lang, "Register Person", "人像注册", "人像註冊", "人物登録");
        default:
            return pick_str4(lang, "Z8 Settings", "Z8 设置", "Z8 設定", "Z8 設定");
    }
}

void z8ui_fill_page_chrome(z8ui_page_model_t *m, uint32_t page_id, uint32_t lang)
{
    if (!m) return;
    if (m->title[0] == '\0') {
        str_set(m->title, sizeof(m->title), default_page_title(page_id, lang));
    }
    if (m->footer_hint[0] == '\0') {
        const char *hint = (page_id == VIEW_ROOT)
            ? pick_str4(lang,
                        "[OK] Select   [?] Help   [MENU] Back",
                        "[OK] 进入/切换   [?] 说明   [MENU] 返回",
                        "[OK] 進入/切換   [?] 說明   [MENU] 返回",
                        "[OK] 選択/切替   [?] 説明   [MENU] 戻る")
            : pick_str4(lang,
                        "[OK] Toggle/OK   [?] Help   [MENU] Back",
                        "[OK] 切换/确认   [?] 说明   [MENU] 返回",
                        "[OK] 切換/確認   [?] 說明   [MENU] 返回",
                        "[OK] 切替/決定   [?] 説明   [MENU] 戻る");
        str_set(m->footer_hint, sizeof(m->footer_hint), hint);
    }
    if (m->help_close_hint[0] == '\0') {
        str_set(m->help_close_hint, sizeof(m->help_close_hint),
                pick_str4(lang, "[?] Close", "[?] 关闭", "[?] 關閉", "[?] 閉じる"));
    }
}

static void populate_chrome_strings(z8ui_page_model_t *m, uint32_t page_id,
                                    const ExtSnapshot *snap, uint32_t lang)
{
    const char *hint = (page_id == VIEW_ROOT)
        ? pick_str4(lang,
                    "[OK] Select   [?] Help   [MENU] Back",
                    "[OK] 进入/切换   [?] 说明   [MENU] 返回",
                    "[OK] 進入/切換   [?] 說明   [MENU] 返回",
                    "[OK] 選択/切替   [?] 説明   [MENU] 戻る")
        : pick_str4(lang,
                    "[OK] Toggle/OK   [?] Help   [MENU] Back",
                    "[OK] 切换/确认   [?] 说明   [MENU] 返回",
                    "[OK] 切換/確認   [?] 說明   [MENU] 返回",
                    "[OK] 切替/決定   [?] 説明   [MENU] 戻る");
    str_set(m->footer_hint, sizeof(m->footer_hint), hint);

    const char *status = "";
    if (snap) {
        if (snap->active_drive == 2u) {
            status = pick_str4(lang, "Pure EL1 (B:)", "纯净模式 (B卡)", "純淨模式 (B卡)", "EL1 (B)");
        } else {
            status = pick_str4(lang, "Pure EL1 (A:)", "纯净模式 (A卡)", "純淨模式 (A卡)", "EL1 (A)");
        }
    }
    str_set(m->footer_status, sizeof(m->footer_status), status);
    str_set(m->help_close_hint, sizeof(m->help_close_hint),
            pick_str4(lang, "[?] Close", "[?] 关闭", "[?] 關閉", "[?] 閉じる"));
}

static z8ui_page_row_t *push_row(z8ui_page_model_t *m, uint16_t id, uint8_t kind,
                                 uint8_t state, uint8_t checked,
                                 const char *label, const char *value, const char *help)
{
    if (kind == Z8UI_ROW_BACK) return NULL;
    if (m->count >= Z8UI_PAGE_MAX_ROWS) return NULL;
    z8ui_page_row_t *r = &m->rows[m->count++];
    r->id = id;
    r->kind = kind;
    r->state = state;
    r->checked = checked;
    str_set(r->label, sizeof(r->label), label);
    str_set(r->value, sizeof(r->value), value);
    str_set(r->help, sizeof(r->help), help);
    return r;
}

static void format_row_label_and_value(const Z8UiRow *row, const ExtSnapshot *snap,
                                       uint32_t lang, z8ui_page_row_t *out)
{
    Z8UiLine full;
    z8ui_begin(&full, lang);
    z8ui_format(row, snap, &full);

    if (row->kind == Z8UI_KIND_TOGGLE) {
        z8ui_utf16_to_utf8(out->label, sizeof(out->label), z8ui_pick(row->label, lang));
        out->value[0] = 0;
        return;
    }

    if (row->kind == Z8UI_KIND_PICK || row->kind == Z8UI_KIND_BACK ||
        row->kind == Z8UI_KIND_ACTION || (!row->value && !row->size)) {
        z8ui_utf16_to_utf8(out->label, sizeof(out->label), full.buf);
        out->value[0] = 0;
        return;
    }

    z8ui_utf16_to_utf8(out->label, sizeof(out->label), z8ui_pick(row->label, lang));
    uint32_t sep = 0u;
    while (sep + 1u < full.len && !(full.buf[sep] == ':' && full.buf[sep + 1u] == ' ')) {
        ++sep;
    }
    if (sep + 2u <= full.len && full.buf[sep] == ':' && full.buf[sep + 1u] == ' ') {
        z8ui_utf16_to_utf8(out->value, sizeof(out->value), full.buf + sep + 2u);
    } else {
        out->value[0] = 0;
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
    str_set(out->title, sizeof(out->title), title_utf8 ? title_utf8 : default_page_title(page_id, lang));
    populate_chrome_strings(out, page_id, snap, lang);

    uint8_t local_shown[EXT_CHILD_ROWS];
    uint32_t n = z8ui_layout(page, snap, local_shown);
    uint32_t out_n = 0u;

    for (uint32_t i = 0u; i < n && out_n < Z8UI_PAGE_MAX_ROWS; ++i) {
        uint8_t row_idx = local_shown[i];
        const Z8UiRow *r = &page->rows[row_idx];
        if (r->kind == Z8UI_KIND_BACK) continue;
        if (shown_out) shown_out[out_n] = row_idx;
        z8ui_page_row_t *dst = &out->rows[out_n++];
        dst->id = (uint16_t)(row_idx + 1u);
        dst->kind = r->kind;
        dst->state = (z8ui_state(r, snap) == Z8UI_GREY) ? Z8UI_ROW_GREY : Z8UI_ROW_SHOW;
        dst->checked = (uint8_t)(z8ui_checked(r, snap) ? 1u : 0u);
        format_row_label_and_value(r, snap, lang, dst);
        if (r->help) {
            z8ui_utf16_to_utf8(dst->help, sizeof(dst->help), z8ui_pick(r->help, lang));
        }
    }
    out->count = (uint8_t)out_n;
    return 0;
}

/* ---- Legacy config page builders & press handlers ---- */

static uint32_t legacy_parent_page(uint32_t view_id)
{
    if (view_id == VIEW_C64_DEL) return VIEW_C64;
    if (view_id == VIEW_AF_MORE) return VIEW_AF_OPT;
#ifdef Z8_BIRD_MENU_AVAILABLE
    if (view_id == VIEW_BIRD) return VIEW_AF_OPT;
#endif
    return VIEW_ROOT;
}

static int af_is_grey(const ExtSnapshot *s, uint32_t id)
{
    return (id == 2u && s->af_follow_subject) || (s->af_birds && id >= 2u && id <= 8u)
#ifdef Z8_BIRD_MENU_AVAILABLE
           || (id == 14u && !s->af_bird_on)
#endif
        ;
}

static void build_c64_model(z8ui_page_model_t *m, const ExtSnapshot *s, uint32_t lang)
{
    char val[Z8UI_PAGE_VALUE_MAX];
    const char *back_s = pick_str4(lang, "< Back", "< 返回上一级", "< 返回上一層", "< 戻る");
    push_row(m, 0u, Z8UI_ROW_BACK, Z8UI_ROW_SHOW, 0u, back_s, "", "");

    val[0] = 0; str_cat_u32(val, sizeof(val), s->c64_limit ? s->c64_limit : 9u);
    push_row(m, 1u, Z8UI_ROW_CHOICE, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "Slot Limit", "滤镜槽上限", "濾鏡槽上限", "枠上限"), val,
             "Cycle maximum custom Picture Control slots (9 / 32 / 64).");

    push_row(m, 2u, Z8UI_ROW_TOGGLE, Z8UI_ROW_SHOW, s->c64_hide_c20 ? 1u : 0u,
             pick_str4(lang, "Hide Stock C-10..C-20", "隐藏原厂 C-10..C-20", "隱藏原廠 C-10..C-20", "標準 C-10..20 を隠す"), "",
             "Hide built-in C-10..C-20 slots in Picture Control picker.");

    val[0] = 0; str_cat(val, sizeof(val), "("); str_cat_u32(val, sizeof(val), s->c64_used_slots); str_cat(val, sizeof(val), ")");
    push_row(m, 3u, Z8UI_ROW_LINK, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "Delete C64 Slot", "删除滤镜槽", "刪除濾鏡槽", "C64 枠を削除"), val,
             "Open occupied C64 slot list to delete individual slots.");

    const char *drv = (s->pref_drive == SC_DRIVE_A) ? "CFx (A)" :
                      (s->pref_drive == SC_DRIVE_B) ? "SD (B)" :
                      pick_str4(lang, "Auto", "自动", "自動", "オート");
    push_row(m, 4u, Z8UI_ROW_CHOICE, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "Preferred Drive", "优先存储卡", "優先記憶卡", "優先カード"), drv,
             "Choose preferred storage card for C64 slot database.");

    push_row(m, 5u, Z8UI_ROW_ACTION, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "Sync Slots Now", "立即同步滤镜槽", "立即同步濾鏡槽", "今すぐ同期"), "",
             "Force-sync C64 slot table to storage card.");

    val[0] = 0; str_cat_u32(val, sizeof(val), s->c64_used_slots);
    str_cat(val, sizeof(val), " Gen "); str_cat_u32(val, sizeof(val), s->c64_head_gen);
    str_cat(val, sizeof(val), " Save "); str_cat_u32(val, sizeof(val), s->c64_commits);
    push_row(m, 6u, Z8UI_ROW_INFO, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "Used Slots", "已用槽位", "已用槽位", "使用数"), val, "");

    push_row(m, 7u, Z8UI_ROW_INFO, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "Active Card", "当前卡槽", "目前卡槽", "使用カード"),
             s->active_drive == 2u ? "B: (SD)" : "A: (CFx)", "");
}

static void build_c64_del_model(z8ui_menu_controller_t *ctrl, z8ui_page_model_t *m, uint32_t lang)
{
    const char *back_s = pick_str4(lang, "< Back", "< 返回上一级", "< 返回上一層", "< 戻る");
    push_row(m, 0u, Z8UI_ROW_BACK, Z8UI_ROW_SHOW, 0u, back_s, "", "");

    ctrl->c64_del_count = ext_cfg_list_c64_slots(ctrl->c64_del_items, 64u);
    if (ctrl->c64_del_count == 0u) {
        push_row(m, 999u, Z8UI_ROW_INFO, Z8UI_ROW_SHOW, 0u,
                 pick_str4(lang, "No C64 slots stored", "暂无可删除滤镜槽", "尚無可刪除濾鏡槽", "登録枠なし"), "", "");
        return;
    }
    uint32_t max_page = (ctrl->c64_del_count - 1u) / Z8UI_C64_DEL_PAGE_SIZE;
    if (ctrl->c64_del_page > max_page) ctrl->c64_del_page = max_page;
    uint32_t start = ctrl->c64_del_page * Z8UI_C64_DEL_PAGE_SIZE;
    uint32_t rem = ctrl->c64_del_count - start;
    uint32_t items = (rem > Z8UI_C64_DEL_PAGE_SIZE) ? Z8UI_C64_DEL_PAGE_SIZE : rem;

    for (uint32_t i = 0u; i < items; ++i) {
        const ExtC64SlotSummary *it = &ctrl->c64_del_items[start + i];
        char lbl[Z8UI_PAGE_LABEL_MAX];
        lbl[0] = 0;
        if (ctrl->c64_del_armed_idx == (uint32_t)it->idx + 1u) {
            str_cat(lbl, sizeof(lbl), pick_str4(lang, "Confirm delete ", "再次确认删除 ", "再次確認刪除 ", "削除確定 "));
            str_cat(lbl, sizeof(lbl), it->bank ? "V C-" : "P C-");
            str_cat_u32(lbl, sizeof(lbl), it->slot_num);
        } else {
            str_cat(lbl, sizeof(lbl), it->bank ? "[V] C-" : "[P] C-");
            str_cat_u32(lbl, sizeof(lbl), it->slot_num);
            if (it->name[0]) { str_cat(lbl, sizeof(lbl), " "); str_cat(lbl, sizeof(lbl), it->name); }
        }
        push_row(m, (uint16_t)(100u + it->idx), Z8UI_ROW_ACTION, Z8UI_ROW_SHOW, 0u, lbl, "",
                 "Press OK twice to delete this custom Picture Control slot.");
    }
    if (ctrl->c64_del_page > 0u) {
        push_row(m, 900u, Z8UI_ROW_ACTION, Z8UI_ROW_SHOW, 0u,
                 pick_str4(lang, "< Previous Page", "< 上一页", "< 上一頁", "< 前のページ"), "", "");
    }
    if (start + items < ctrl->c64_del_count) {
        push_row(m, 901u, Z8UI_ROW_ACTION, Z8UI_ROW_SHOW, 0u,
                 pick_str4(lang, "Next Page >", "下一页 >", "下一頁 >", "次のページ >"), "", "");
    }
}

static void build_diag_model(const z8ui_menu_controller_t *ctrl, z8ui_page_model_t *m,
                             const ExtSnapshot *s, uint32_t lang)
{
    char val[Z8UI_PAGE_VALUE_MAX];
    push_row(m, 0u, Z8UI_ROW_BACK, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "< Back", "< 返回上一级", "< 返回上一層", "< 戻る"), "", "");
    push_row(m, 1u, Z8UI_ROW_INFO, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "Firmware", "固件版本", "韌體版本", "ファーム"), "C 4.71r2 AI+S&Q EL1", "");

    val[0] = 0; str_cat(val, sizeof(val), "OK "); str_cat_u32(val, sizeof(val), s->cfg_saves_ok);
    str_cat(val, sizeof(val), " ERR "); str_cat_u32(val, sizeof(val), s->cfg_saves_err);
    push_row(m, 2u, Z8UI_ROW_INFO, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "Config Saves", "配置保存", "設定儲存", "設定保存"), val, "");

    val[0] = 0; str_cat(val, sizeof(val), "LP:"); str_cat_u32(val, sizeof(val), s->live_tx);
    str_cat(val, sizeof(val), " FS:"); str_cat_u32(val, sizeof(val), s->fs_status.photo_applied);
    str_cat(val, sizeof(val), " XM6:"); str_cat_u32(val, sizeof(val), s->fs_status.xm6_still_ok);
    push_row(m, 3u, Z8UI_ROW_INFO, Z8UI_ROW_SHOW, 0u, "Counters", val, "");

    val[0] = 0; str_cat(val, sizeof(val), "LUT:"); str_cat_u32(val, sizeof(val), s->lut_state.grades);
    str_cat(val, sizeof(val), " C64:"); str_cat_u32(val, sizeof(val), s->c64_used_slots);
    push_row(m, 4u, Z8UI_ROW_INFO, Z8UI_ROW_SHOW, 0u, "LUT / C64", val, "");

    const char *rst_lbl = ctrl->diag_reset_done ? pick_str4(lang, "Reset Done", "已恢复默认", "已恢復預設", "初期化完了") :
                          ctrl->diag_reset_armed ? pick_str4(lang, "Press OK Again to Reset!", "再按 OK 确认恢复默认!", "再按 OK 確認恢復預設!", "もう一度 OK で初期化!") :
                          pick_str4(lang, "Reset All Defaults", "恢复全部默认设置", "恢復全部預設值", "全設定を初期化");
    push_row(m, 5u, Z8UI_ROW_ACTION, Z8UI_ROW_SHOW, 0u, rst_lbl, "",
             "Press OK twice to reset all extension settings to factory defaults.");
}

static void build_sq_model(z8ui_page_model_t *m, const ExtSnapshot *s, uint32_t lang)
{
    char val[Z8UI_PAGE_VALUE_MAX];
    push_row(m, 0u, Z8UI_ROW_BACK, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "< Back", "< 返回上一级", "< 返回上一層", "< 戻る"), "", "");
    push_row(m, 1u, Z8UI_ROW_TOGGLE, Z8UI_ROW_SHOW, s->sq_master_on ? 1u : 0u,
             pick_str4(lang, "S&Q Master", "S&Q 总开关", "S&Q 總開關", "S&Q 全体"), "",
             "Enable Slow & Quick video frame-rate override.");

    val[0] = 0; str_cat(val, sizeof(val), "Mode #"); str_cat_u32(val, sizeof(val), s->sq_mode);
    push_row(m, 2u, Z8UI_ROW_INFO, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "Active S&Q Mode", "当前 S&Q 档位", "目前 S&Q 檔位", "現在の S&Q"), val, "");

    push_row(m, 3u, Z8UI_ROW_ACTION, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "Reset S&Q Mode", "重置 S&Q 档位", "重設 S&Q 檔位", "S&Q をリセット"), "",
             "Return S&Q speed ratio to 1x normal.");

    val[0] = 0; str_cat(val, sizeof(val), "R "); str_cat_u32(val, sizeof(val), s->sq_sessions);
    str_cat(val, sizeof(val), " D "); str_cat_u32(val, sizeof(val), s->sq_isp_dropped);
    str_cat(val, sizeof(val), " K "); str_cat_u32(val, sizeof(val), s->sq_hotkey_cycles);
    push_row(m, 4u, Z8UI_ROW_INFO, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "S&Q Stats", "S&Q 统计", "S&Q 統計", "S&Q 統計"), val, "");
}

static void build_af_model(z8ui_page_model_t *m, uint32_t view_id, const ExtSnapshot *s, uint32_t lang)
{
#ifdef Z8_BIRD_MENU_AVAILABLE
    static const uint8_t main_ids[] = { 0u, 13u, 14u, 1u, 11u, 2u, 8u, 4u, 5u, 12u, 10u };
#else
    static const uint8_t main_ids[] = { 0u, 13u, 1u, 11u, 2u, 8u, 4u, 5u, 12u, 10u };
#endif
    static const uint8_t more_ids[] = { 0u, 3u, 6u, 7u, 9u };
    const uint8_t *ids = (view_id == VIEW_AF_MORE) ? more_ids : main_ids;
    size_t cnt = (view_id == VIEW_AF_MORE) ? sizeof(more_ids) : sizeof(main_ids);

    for (size_t i = 0u; i < cnt; ++i) {
        uint8_t id = ids[i];
        uint8_t st = af_is_grey(s, id) ? Z8UI_ROW_GREY : Z8UI_ROW_SHOW;
        char val[Z8UI_PAGE_VALUE_MAX];
        val[0] = 0;
        switch (id) {
            case 0u:
                push_row(m, 0u, Z8UI_ROW_BACK, Z8UI_ROW_SHOW, 0u,
                         pick_str4(lang, "< Back", "< 返回上一级", "< 返回上一層", "< 戻る"), "", "");
                break;
            case 13u:
                push_row(m, 13u, Z8UI_ROW_TOGGLE, Z8UI_ROW_SHOW, s->af_bird_on ? 1u : 0u,
                         pick_str4(lang, "Bird AF Boost (beta)", "鸟类对焦增强（beta）", "鳥類對焦增強（beta）", "鳥 AF 強化 (beta)"), "",
                         "Enable Bird AF enhancement.");
                break;
#ifdef Z8_BIRD_MENU_AVAILABLE
            case 14u:
                push_row(m, 14u, Z8UI_ROW_LINK, st, 0u,
                         pick_str4(lang, "Bird AF settings", "鸟类对焦设置", "鳥類對焦設定", "鳥 AF の設定"), "",
                         pick_str4(lang, "Flight shutter threshold, VR by tier, Dynamic-area AF and FTZ limiter.",
                                   "飞版的快门挡位、飞版和静版各自的减震、多点识别与 FTZ 限位器。",
                                   "飛版的快門檔位、飛版和靜版各自的減震、多點識別與 FTZ 限位器。",
                                   "飛行とみなす速度、飛行時と静止時の手ブレ補正、ダイナミックエリア AF、FTZ のフォーカスリミッター。"));
                break;
#endif
            case 1u:
                push_row(m, 1u, Z8UI_ROW_TOGGLE, Z8UI_ROW_SHOW, s->af_master_on ? 1u : 0u,
                         pick_str4(lang, "AF Optimization", "AI 对焦优化总开关", "AI 對焦最佳化總開關", "AI AF 最適化"), "",
                         "Master switch for AI AF optimization.");
                break;
            case 11u:
                push_row(m, 11u, Z8UI_ROW_TOGGLE, Z8UI_ROW_SHOW, s->af_follow_subject ? 1u : 0u,
                         pick_str4(lang, "Follow Camera Subject", "跟随相机主体识别", "跟隨相機主體辨識", "被写体検出連動"), "",
                         "Select scene preset automatically from Nikon subject detection.");
                break;
            case 2u: {
                const char *pl = (s->af_preset == Z8_AF_PRESET_PORTRAIT) ? "Portrait" :
                                 (s->af_preset == Z8_AF_PRESET_SPORTS)   ? "Sports" :
                                 (s->af_preset == Z8_AF_PRESET_VEHICLE)  ? "Vehicle" :
                                 (s->af_preset == Z8_AF_PRESET_CUSTOM)   ? "Custom" : "Bird";
                str_set(val, sizeof(val), pl);
                if (s->af_follow_subject) str_cat(val, sizeof(val), " (A)");
                push_row(m, 2u, Z8UI_ROW_CHOICE, st, 0u,
                         pick_str4(lang, "Scene Preset", "场景预设", "場景預設", "シーンプリセット"), val,
                         "Choose AF tracking scene preset.");
                break;
            }
            case 8u: {
                static const char *const styles[4] = { "Standard", "Panasonic style", "Sony style", "Hybrid" };
                uint32_t si = (s->af_b1_feat_mask >> Z8_AF_STRATEGY_SHIFT) & 3u;
                push_row(m, 8u, Z8UI_ROW_CHOICE, st, 0u,
                         pick_str4(lang, "AF Style", "对焦风格", "對焦風格", "AF スタイル"), styles[si],
                         "Cycle AF tracking style.");
                break;
            }
            case 4u:
                push_row(m, 4u, Z8UI_ROW_TOGGLE, st, (s->af_pol_feat_mask & Z8_POL_FEAT_COAST_REACQ) ? 1u : 0u,
                         pick_str4(lang, "Coast Re-Acquire", "遮挡惯性重捕", "遮擋慣性重捕", "遮蔽復帰"), "", "");
                break;
            case 5u:
                push_row(m, 5u, Z8UI_ROW_TOGGLE, st, (s->af_pol_feat_mask & Z8_POL_FEAT_PART_STAB) ? 1u : 0u,
                         pick_str4(lang, "Part Stability", "部位防抖稳定", "部位防抖穩定", "部位安定化"), "", "");
                break;
            case 12u: {
                static const char *const c2s[3] = { "Off", "Auto", "Always" };
                uint32_t ci = s->af_c2_hd_mode < 3u ? s->af_c2_hd_mode : 0u;
                push_row(m, 12u, Z8UI_ROW_CHOICE, Z8UI_ROW_SHOW, 0u,
                         pick_str4(lang, "Core 2 HD Sub-NPU", "Core 2 高清副核", "Core 2 高清副核", "Core 2 HD 補助"), c2s[ci], "");
                break;
            }
            case 10u:
                push_row(m, 10u, Z8UI_ROW_LINK, Z8UI_ROW_SHOW, 0u,
                         pick_str4(lang, "Advanced AF", "高级设置", "進階設定", "詳細設定"), ">", "");
                break;
            case 3u:
                push_row(m, 3u, Z8UI_ROW_TOGGLE, st, (s->af_pol_feat_mask & Z8_POL_FEAT_STICKY) ? 1u : 0u,
                         pick_str4(lang, "Sticky Lock", "粘性锁定", "黏性鎖定", "粘着ロック"), "", "");
                break;
            case 6u:
                push_row(m, 6u, Z8UI_ROW_TOGGLE, st,
                         (Z8_AF_EFFECTIVE_B1(s->af_preset, s->af_b1_feat_mask) & Z8_B1_FEAT_DEPTH_SHRINK) ? 1u : 0u,
                         pick_str4(lang, "Depth Shrink Guard", "景深收缩保护", "景深收縮保護", "深度縮小ガード"), "", "");
                break;
            case 7u:
                push_row(m, 7u, Z8UI_ROW_TOGGLE, st, s->af_wave2_on ? 1u : 0u,
                         pick_str4(lang, "Wave 2 Tracker", "Wave 2 追踪器", "Wave 2 追蹤器", "Wave 2 追尾"), "", "");
                break;
            case 9u:
                str_cat(val, sizeof(val), "P "); str_cat_u32(val, sizeof(val), s->af_pol_hits);
                str_cat(val, sizeof(val), " B1 "); str_cat_u32(val, sizeof(val), s->af_b1_hits);
                str_cat(val, sizeof(val), " W2 "); str_cat_u32(val, sizeof(val), s->af_w2_hits);
                push_row(m, 9u, Z8UI_ROW_INFO, Z8UI_ROW_SHOW, 0u, "AF Status", val, "");
                break;
            default: break;
        }
    }
}

#ifdef Z8_BIRD_MENU_AVAILABLE
static void build_bird_model(z8ui_page_model_t *m, const ExtSnapshot *s, uint32_t lang)
{
    static const char *const speeds[15] = {
        "Always flight", "1/500", "1/640", "1/800", "1/1000", "1/1250",
        "1/1600", "1/2000", "1/2500", "1/3200", "1/4000", "1/5000",
        "1/6400", "1/8000", "Never flight"
    };
    static const char *const vrs[4] = { "Off", "VR off", "Normal", "Sport" };
    uint8_t st = s->af_bird_on ? Z8UI_ROW_SHOW : Z8UI_ROW_GREY;
    push_row(m, 0u, Z8UI_ROW_BACK, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "< Back", "< 返回上一级", "< 返回上一層", "< 戻る"), "", "");
    uint32_t fl = (s->af_bird.flight & Z8_BIRD_FLIGHT_ALWAYS) ? 0u :
                  (s->af_bird.flight & Z8_BIRD_FLIGHT_NEVER)  ? 14u :
                  (s->af_bird.flight && s->af_bird.flight <= Z8_BIRD_SPEEDS) ? s->af_bird.flight : (Z8_BIRD_SPEED_1250 + 1u);
    push_row(m, 1u, Z8UI_ROW_CHOICE, st, 0u,
             pick_str4(lang, "Flight from", "飞版对焦挡位", "飛版對焦檔位", "飛行モードにする速度"),
             speeds[fl], "");
    push_row(m, 2u, Z8UI_ROW_CHOICE, st, 0u,
             pick_str4(lang, "VR while perched", "静版减震", "靜版減震", "静止時の手ブレ補正"),
             vrs[s->af_bird.vr & 3u], "");
    push_row(m, 3u, Z8UI_ROW_CHOICE, st, 0u,
             pick_str4(lang, "VR in flight", "飞版减震", "飛版減震", "飛行時の手ブレ補正"),
             vrs[(s->af_bird.vr >> 2) & 3u], "");
    push_row(m, 4u, Z8UI_ROW_TOGGLE, st, !(s->af_bird.switches & Z8_BIRD_DYNAMIC_OFF) ? 1u : 0u,
             pick_str4(lang, "Birds in Dynamic S/M/L", "解锁多点SML识别", "解鎖多點SML識別", "ダイナミック S/M/L で鳥認識"),
             "", "");
    push_row(m, 5u, Z8UI_ROW_TOGGLE, st, (s->af_bird.switches & Z8_BIRD_LIMITER_ON) ? 1u : 0u,
             pick_str4(lang, "FTZ focus limiter", "解锁FTZ限位器", "解鎖FTZ限位器", "FTZ フォーカスリミッター"),
             "", "");
}
#endif

static void build_faceprio_config_model(z8ui_page_model_t *m, const ExtSnapshot *s, uint32_t lang)
{
    /* Pure configuration rows only; special non-config face enrollment &
     * avatar grid UIs remain outside LVGL config migration scope. */
    char val[Z8UI_PAGE_VALUE_MAX];
    push_row(m, 0u, Z8UI_ROW_BACK, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "< Back", "< 返回上一级", "< 返回上一層", "< 戻る"), "", "");

    const char *mode_s = (s->fp_mode == Z8_FP_MODE_REID)      ? "VIP Re-ID" :
                         (s->fp_mode == Z8_FP_MODE_LEFTMOST)  ? "Left" :
                         (s->fp_mode == Z8_FP_MODE_RIGHTMOST) ? "Right" : "Off";
    push_row(m, 1u, Z8UI_ROW_CHOICE, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "Face Priority Mode", "人脸优先模式", "人臉優先模式", "顔優先モード"), mode_s,
             "Cycle face priority mode (Off / VIP Re-ID / Left / Right).");

    push_row(m, 4u, Z8UI_ROW_TOGGLE, Z8UI_ROW_SHOW, s->fp_blue_box_on ? 1u : 0u,
             pick_str4(lang, "VIP Sky-Blue Box", "VIP 天蓝色对焦框", "VIP 天藍色對焦框", "VIP 水色枠"), "", "");

    const char *sens_s = (s->fp_sensitivity == Z8_FP_SENS_LOOSE)  ? "Loose" :
                         (s->fp_sensitivity == Z8_FP_SENS_STRICT) ? "Strict" : "Standard";
    push_row(m, 5u, Z8UI_ROW_CHOICE, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "Match Sensitivity", "识别灵敏度", "辨識靈敏度", "一致感度"), sens_s, "");

    const char *mvip_s = (s->fp_multi_vip_policy == Z8_FP_VIP_POLICY_BEST) ? "Best Match" : "Priority Order";
    push_row(m, 6u, Z8UI_ROW_CHOICE, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "Multi-VIP Policy", "多 VIP 策略", "多 VIP 策略", "複数 VIP 方針"), mvip_s, "");

    push_row(m, 7u, Z8UI_ROW_TOGGLE, Z8UI_ROW_SHOW, s->fp_auto_learn_on ? 1u : 0u,
             pick_str4(lang, "Auto-Learn Samples", "自动补充样本", "自動補充樣本", "自動学習"), "", "");

    push_row(m, 8u, Z8UI_ROW_ACTION, Z8UI_ROW_SHOW, 0u,
             pick_str4(lang, "Reload VIP Gallery", "重新载入人脸库", "重新載入人臉庫", "顔データ再読込"), "", "");

    val[0] = 0; str_cat(val, sizeof(val), "P:"); str_cat_u32(val, sizeof(val), s->fp_promotions);
    str_cat(val, sizeof(val), " B:"); str_cat_u32(val, sizeof(val), s->fp_blue_recolors);
    push_row(m, 9u, Z8UI_ROW_INFO, Z8UI_ROW_SHOW, 0u, "Face Status", val, "");
}

static uint32_t press_legacy_config(z8ui_menu_controller_t *ctrl, uint16_t row_id, const ExtSnapshot *s)
{
    switch (ctrl->current_page) {
        case VIEW_C64:
            if (row_id == 1u) {
                uint32_t nxt = (s->c64_limit == 64u) ? 32u : (s->c64_limit == 32u) ? 9u : 64u;
                ext_cfg_apply_c64_limit(nxt);
            } else if (row_id == 2u) {
                ext_cfg_apply_c64_hide_c20(s->c64_hide_c20 ? 0u : 1u);
            } else if (row_id == 3u) {
                ctrl->c64_del_page = 0u;
                ctrl->c64_del_armed_idx = 0u;
                return VIEW_C64_DEL;
            } else if (row_id == 4u) {
                ext_cfg_apply_pref_drive((s->pref_drive + 1u) % 3u);
            } else if (row_id == 5u) {
                ext_cfg_request_action(Z8_NF_ACT_C64_SYNC);
            }
            return Z8UI_STAY;

        case VIEW_C64_DEL:
            if (row_id == 900u && ctrl->c64_del_page > 0u) {
                ctrl->c64_del_armed_idx = 0u;
                --ctrl->c64_del_page;
            } else if (row_id == 901u) {
                ctrl->c64_del_armed_idx = 0u;
                ++ctrl->c64_del_page;
            } else if (row_id >= 100u && row_id < 228u) {
                uint32_t idx = (uint32_t)(row_id - 100u);
                if (ctrl->c64_del_armed_idx == idx + 1u) {
                    ctrl->c64_del_armed_idx = 0u;
                    (void)ext_cfg_delete_c64_slot(idx);
                } else {
                    ctrl->c64_del_armed_idx = idx + 1u;
                }
            }
            return Z8UI_STAY;

        case VIEW_DIAG:
            if (row_id == 5u) {
                if (ctrl->diag_reset_armed) {
                    ctrl->diag_reset_armed = 0u;
                    ctrl->diag_reset_done = 1u;
                    ext_cfg_request_action(Z8_NF_ACT_RESET_ALL);
                } else {
                    ctrl->diag_reset_armed = 1u;
                    ctrl->diag_reset_done = 0u;
                }
            }
            return Z8UI_STAY;

        case VIEW_SQ:
            if (row_id == 1u) {
                ext_cfg_apply_sq_master(s->sq_master_on ? 0u : 1u);
            } else if (row_id == 3u) {
                ext_cfg_apply_sq_reset_mode();
            }
            return Z8UI_STAY;

        case VIEW_AF_OPT:
        case VIEW_AF_MORE:
            if (af_is_grey(s, row_id)) return Z8UI_STAY;
            if (row_id == 10u) return VIEW_AF_MORE;
#ifdef Z8_BIRD_MENU_AVAILABLE
            if (row_id == 14u) return VIEW_BIRD;
#endif
            if (row_id == 11u) { ext_cfg_follow_subject(!s->af_follow_subject); }
            else if (row_id == 13u) { ext_cfg_bird_af(!s->af_bird_on); }
            else if (row_id == 1u) {
                ext_cfg_apply_af_opt(s->af_master_on ? 0u : 1u, s->af_preset,
                                     s->af_pol_feat_mask, s->af_b1_feat_mask, s->af_wave2_on);
            } else if (row_id == 2u) {
                uint32_t np = (s->af_preset + 1u) % Z8_AF_PRESET_COUNT;
                uint32_t pfm = s->af_pol_feat_mask, bfm = s->af_b1_feat_mask;
                uint8_t w2 = (uint8_t)s->af_wave2_on;
                if (np < Z8_AF_PRESET_CUSTOM) {
                    z8_af_preset_params(np, NULL, &pfm, &bfm, &w2);
                    bfm |= s->af_b1_feat_mask & Z8_AF_STRATEGY_MASK;
                }
                ext_cfg_apply_af_opt(s->af_master_on, np, pfm, bfm, w2);
            } else if (row_id == 3u) {
                ext_cfg_apply_af_opt(s->af_master_on, s->af_preset,
                                     s->af_pol_feat_mask ^ Z8_POL_FEAT_STICKY,
                                     s->af_b1_feat_mask, s->af_wave2_on);
            } else if (row_id == 4u) {
                uint32_t on = (s->af_pol_feat_mask & Z8_POL_FEAT_COAST_REACQ) ? 0u : 1u;
                uint32_t pfm = on ? (s->af_pol_feat_mask | Z8_POL_FEAT_COAST_REACQ)
                                  : (s->af_pol_feat_mask & ~Z8_POL_FEAT_COAST_REACQ);
                uint32_t bfm = on ? (s->af_b1_feat_mask | Z8_B1_FEAT_COAST_REFRESH)
                                  : (s->af_b1_feat_mask & ~Z8_B1_FEAT_COAST_REFRESH);
                ext_cfg_apply_af_opt(s->af_master_on, s->af_preset, pfm, bfm, s->af_wave2_on);
            } else if (row_id == 5u) {
                uint32_t on = (s->af_pol_feat_mask & Z8_POL_FEAT_PART_STAB) ? 0u : 1u;
                uint32_t pfm = on ? (s->af_pol_feat_mask | Z8_POL_FEAT_PART_STAB)
                                  : (s->af_pol_feat_mask & ~Z8_POL_FEAT_PART_STAB);
                uint32_t bfm = on ? (s->af_b1_feat_mask | Z8_B1_FEAT_BIAS_CANCEL)
                                  : (s->af_b1_feat_mask & ~Z8_B1_FEAT_BIAS_CANCEL);
                ext_cfg_apply_af_opt(s->af_master_on, s->af_preset, pfm, bfm, s->af_wave2_on);
            } else if (row_id == 6u) {
                uint32_t bfm = s->af_b1_feat_mask ^ Z8_B1_FEAT_DEPTH_SHRINK;
                ext_cfg_apply_af_opt(s->af_master_on, Z8_AF_PRESET_CUSTOM,
                                     s->af_pol_feat_mask, bfm, s->af_wave2_on);
            } else if (row_id == 7u) {
                ext_cfg_apply_af_opt(s->af_master_on, s->af_preset,
                                     s->af_pol_feat_mask, s->af_b1_feat_mask, !s->af_wave2_on);
            } else if (row_id == 8u) {
                uint32_t st = ((s->af_b1_feat_mask >> Z8_AF_STRATEGY_SHIFT) + 1u) & 3u;
                uint32_t bfm = (s->af_b1_feat_mask & ~Z8_AF_STRATEGY_MASK) | (st << Z8_AF_STRATEGY_SHIFT);
                ext_cfg_apply_af_opt(s->af_master_on, s->af_preset,
                                     s->af_pol_feat_mask, bfm, s->af_wave2_on);
            } else if (row_id == 12u) {
                ext_cfg_apply_af_c2((s->af_c2_hd_mode + 1u) % 3u);
            }
            return Z8UI_STAY;

        case VIEW_FACEPRIO:
            if (row_id == 1u) {
                uint32_t nxt = (s->fp_mode == Z8_FP_MODE_OFF)      ? Z8_FP_MODE_REID :
                               (s->fp_mode == Z8_FP_MODE_REID)     ? Z8_FP_MODE_LEFTMOST :
                               (s->fp_mode == Z8_FP_MODE_LEFTMOST) ? Z8_FP_MODE_RIGHTMOST : Z8_FP_MODE_OFF;
                ext_cfg_apply_faceprio(nxt, s->fp_blue_box_on, s->fp_sensitivity,
                                       s->fp_multi_vip_policy, s->fp_hotkey_btn);
            } else if (row_id == 4u) {
                ext_cfg_apply_faceprio(s->fp_mode, s->fp_blue_box_on ? 0u : 1u, s->fp_sensitivity,
                                       s->fp_multi_vip_policy, s->fp_hotkey_btn);
            } else if (row_id == 5u) {
                ext_cfg_apply_faceprio(s->fp_mode, s->fp_blue_box_on,
                                       (s->fp_sensitivity + 1u) % Z8_FP_SENS_COUNT,
                                       s->fp_multi_vip_policy, s->fp_hotkey_btn);
            } else if (row_id == 6u) {
                ext_cfg_apply_faceprio(s->fp_mode, s->fp_blue_box_on, s->fp_sensitivity,
                                       (s->fp_multi_vip_policy + 1u) % Z8_FP_VIP_POLICY_COUNT,
                                       s->fp_hotkey_btn);
            } else if (row_id == 7u) {
                ext_cfg_apply_face_auto_learn(s->fp_auto_learn_on ? 0u : 1u);
            } else if (row_id == 8u) {
                ext_cfg_request_action(Z8_NF_ACT_RELOAD_FACE);
            }
            return Z8UI_STAY;

        default:
            return Z8UI_STAY;
    }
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

    if (z8ui_page_view_init(&ctrl->view, ui) != 0) return -1;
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

    ExtSnapshot *snap = &ctrl->scratch_snap;
    uint8_t *sraw = (uint8_t *)snap;
    for (size_t i = 0; i < sizeof(*snap); ++i) sraw[i] = 0u;
    ctrl->read_snapshot(ctrl->user_data, snap);

    if (snap->safe_bypass) {
        ctrl->bypass_active = 1u;
        return 1;
    }
    ctrl->bypass_active = 0u;

    if (!z8ui_view_is_config(ctrl->current_page)) {
        ctrl->non_config_requested = 1u;
        return -2;
    }
    ctrl->non_config_requested = 0u;

    z8ui_page_model_t *model = &ctrl->scratch_model;
    const Z8UiPage *page = z8ui_page(ctrl->current_page);
    if (page) {
        if (z8ui_build_page_model(model, (uint16_t)ctrl->current_page, NULL,
                                  page, snap, ctrl->lang, ctrl->shown) != 0) {
            return -1;
        }
    } else {
        uint8_t *mraw = (uint8_t *)model;
        for (size_t i = 0; i < sizeof(*model); ++i) mraw[i] = 0u;
        model->page_id = (uint16_t)ctrl->current_page;
        str_set(model->title, sizeof(model->title), default_page_title(ctrl->current_page, ctrl->lang));
        populate_chrome_strings(model, ctrl->current_page, snap, ctrl->lang);
        switch (ctrl->current_page) {
            case VIEW_C64:      build_c64_model(model, snap, ctrl->lang); break;
            case VIEW_C64_DEL:  build_c64_del_model(ctrl, model, ctrl->lang); break;
            case VIEW_DIAG:     build_diag_model(ctrl, model, snap, ctrl->lang); break;
            case VIEW_SQ:       build_sq_model(model, snap, ctrl->lang); break;
            case VIEW_AF_OPT:
            case VIEW_AF_MORE:  build_af_model(model, ctrl->current_page, snap, ctrl->lang); break;
#ifdef Z8_BIRD_MENU_AVAILABLE
            case VIEW_BIRD:     build_bird_model(model, snap, ctrl->lang); break;
#endif
            case VIEW_FACEPRIO: build_faceprio_config_model(model, snap, ctrl->lang); break;
            default:
                ctrl->non_config_requested = 1u;
                return -2;
        }
    }

    z8ui_page_view_sync(&ctrl->view, model);
    if (ctrl->current_page < Z8UI_VIEW_COUNT && ctrl->view.row_count > 0u) {
        uint8_t target = ctrl->focus_memory[ctrl->current_page];
        if (target >= ctrl->view.row_count) {
            target = (uint8_t)(ctrl->view.row_count - 1u);
            ctrl->focus_memory[ctrl->current_page] = target;
        }
        if (ctrl->view.focus_idx != target) {
            z8ui_page_view_set_focus(&ctrl->view, target);
        }
    }
    return 0;
}

int z8ui_menu_controller_input(z8ui_menu_controller_t *ctrl,
                               const z8ui_page_input_t *in)
{
    if (!ctrl || !in || ctrl->exited || ctrl->bypass_active) return 1;
    if (!z8ui_view_is_config(ctrl->current_page)) return -2;

    const Z8UiPage *page = z8ui_page(ctrl->current_page);
    uint32_t parent_page = page ? page->parent : legacy_parent_page(ctrl->current_page);

    z8ui_page_action_t act = z8ui_page_view_handle_input(&ctrl->view, in);
    if (ctrl->current_page < Z8UI_VIEW_COUNT) {
        ctrl->focus_memory[ctrl->current_page] = ctrl->view.focus_idx;
    }
    if (act.kind == Z8UI_ACTION_NONE) return 0;

    if (act.kind == Z8UI_ACTION_BACK) {
        ctrl->diag_reset_armed = 0u;
        ctrl->c64_del_armed_idx = 0u;
        if (ctrl->current_page == VIEW_ROOT || parent_page == ctrl->current_page) {
            ctrl->exited = 1u;
            return 1;
        }
        ctrl->current_page = parent_page;
        return z8ui_menu_controller_sync(ctrl);
    }

    if (act.kind == Z8UI_ACTION_ACTIVATE && act.row_index < ctrl->view.row_count) {
        ExtSnapshot *snap = &ctrl->scratch_snap;
        uint8_t *sraw = (uint8_t *)snap;
        for (size_t i = 0; i < sizeof(*snap); ++i) sraw[i] = 0u;
        ctrl->read_snapshot(ctrl->user_data, snap);
        if (snap->safe_bypass) {
            ctrl->bypass_active = 1u;
            return 1;
        }

        uint32_t res = Z8UI_STAY;
        if (page) {
            uint8_t table_idx = ctrl->shown[act.row_index];
            if (table_idx < page->count) {
                res = z8ui_press(&page->rows[table_idx], snap);
            }
        } else {
            res = press_legacy_config(ctrl, act.row_id, snap);
        }

        if (res == Z8UI_LEAVE) {
            if (ctrl->current_page == VIEW_ROOT || parent_page == ctrl->current_page) {
                ctrl->exited = 1u;
                return 1;
            }
            ctrl->current_page = parent_page;
        } else if (res < Z8UI_STAY && z8ui_view_is_config(res)) {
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
