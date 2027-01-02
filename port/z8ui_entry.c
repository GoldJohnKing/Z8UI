/**
 * @file z8ui_entry.c
 * Fixed-address entry table and overlay host orchestrator for Z8UI.
 */
#include "z8ui_entry.h"

static void z8ui_entry_zero(void *dst, size_t n)
{
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; ++i) p[i] = 0u;
}

#if defined(Z8_UI_DIRECT_PAINT) && Z8_UI_DIRECT_PAINT

static int z8ui_host_plugin_accept(const ZpView *v) { (void)v; return 1; }
static int z8ui_host_plugin_compose(const ZpView *v, ZpFrame *f, uint16_t progress)
{
    (void)v; (void)f; (void)progress;
    return 0; /* Direct-paint backend owns rendering; scene compose is unused. */
}

static const ZpPlugin k_z8ui_host_plugin = {
    .abi     = ZP_ABI,
    .accept  = z8ui_host_plugin_accept,
    .compose = z8ui_host_plugin_compose,
};

static void host_apply_page_fonts(z8ui_overlay_host_t *host)
{
    z8ui_page_view_t *view = &host->controller.view;
    if (host->has_menu_fonts) {
        z8ui_page_view_set_big_font(view, &host->menu_fonts[0]);
        z8ui_page_view_set_fonts(view, &host->menu_fonts[1], &host->menu_fonts[1],
                                 &host->menu_fonts[2]);
    } else {
        z8ui_page_view_set_big_font(view, NULL);
        z8ui_page_view_set_fonts(view, host->has_fonts ? &host->fonts[0] : NULL,
                                 host->has_fonts ? &host->fonts[1] : NULL,
                                 host->has_fonts ? &host->fonts[2] : NULL);
    }
}

static FxResult host_on_update_provider(z8ui_overlay_host_t *host, z8ui_context_t *ui)
{
    if (!host->ctrl_ready) {
        if (z8ui_page_view_init(&host->controller.view, ui) != 0) {
            return FX_IO;
        }
        host_apply_page_fonts(host);
        host->ctrl_ready = 1u;
    }

    if (!host->skip_model_rebuild) {
        z8ui_entry_zero(&host->controller.scratch_model, sizeof(host->controller.scratch_model));
        int rc = host->provider.build_model(host->provider.user_data,
                                            &host->controller.scratch_model);
        if (rc == 1) {
            host->controller.bypass_active = 1u;
            host->backend.release_vg_pending = 1u;
            return FX_OK;
        }
        if (rc < 0) {
            return FX_IO;
        }
        host->controller.bypass_active = 0u;
        host->controller.non_config_requested = 0u;
        z8ui_fill_page_chrome(&host->controller.scratch_model,
                              host->controller.scratch_model.page_id,
                              host->controller.lang);
        z8ui_page_view_sync(&host->controller.view, &host->controller.scratch_model);
    }
    host->skip_model_rebuild = 0u;

    if (host->has_pending_focus) {
        host->has_pending_focus = 0u;
        uint8_t idx = (uint8_t)host->pending_focus;
        if (host->controller.view.row_count > 0u && idx >= host->controller.view.row_count) {
            idx = (uint8_t)(host->controller.view.row_count - 1u);
        }
        if (host->controller.view.focus_idx != idx) {
            z8ui_page_view_set_focus(&host->controller.view, idx);
        }
    }
    return FX_OK;
}

static FxResult host_on_update(void *user_data, z8ui_context_t *ui,
                               const ZpView *view, uint32_t now_ms)
{
    z8ui_overlay_host_t *host = (z8ui_overlay_host_t *)user_data;
    (void)view;
    (void)now_ms;
    if (!host) {
        return FX_ARGUMENT;
    }
    if (host->has_provider && host->provider.build_model) {
        return host_on_update_provider(host, ui);
    }
    if (!host->ctrl_ready) {
        if (z8ui_menu_controller_init(&host->controller, ui,
                                      host->controller.current_page,
                                      host->controller.lang,
                                      host->controller.read_snapshot,
                                      host->controller.user_data) != 0) {
            return FX_IO;
        }
        host_apply_page_fonts(host);
        host->ctrl_ready = 1u;
        if (host->has_pending_focus) {
            uint8_t idx = (uint8_t)host->pending_focus;
            if (host->controller.view.row_count > 0u && idx >= host->controller.view.row_count) {
                idx = (uint8_t)(host->controller.view.row_count - 1u);
            }
            if (host->controller.current_page < Z8UI_VIEW_COUNT) {
                host->controller.focus_memory[host->controller.current_page] = idx;
            }
            z8ui_page_view_set_focus(&host->controller.view, idx);
        }
        return FX_OK;
    }
    /* Sync pending focus into focus_memory BEFORE controller_sync so sync does not
     * temporarily jump focus back to 0 and reset scroll_top on every key press. */
    if (host->has_pending_focus && host->controller.current_page < Z8UI_VIEW_COUNT) {
        host->controller.focus_memory[host->controller.current_page] = (uint8_t)host->pending_focus;
    }
    int rc = z8ui_menu_controller_sync(&host->controller);
    if (rc == 1 || rc == -2) {
        /* Release cached VG handles inside the upcoming paint() pass before detaching. */
        host->backend.release_vg_pending = 1u;
        return FX_OK;
    }
    if (rc == 0 && host->has_pending_focus) {
        uint8_t idx = (uint8_t)host->pending_focus;
        if (host->controller.view.row_count > 0u && idx >= host->controller.view.row_count) {
            idx = (uint8_t)(host->controller.view.row_count - 1u);
        }
        if (host->controller.current_page < Z8UI_VIEW_COUNT) {
            host->controller.focus_memory[host->controller.current_page] = idx;
        }
        if (host->controller.view.focus_idx != idx) {
            z8ui_page_view_set_focus(&host->controller.view, idx);
        }
    }
    return (rc == 0) ? FX_OK : FX_IO;
}

static int host_acquire_menu_busy(z8ui_overlay_host_t *host, uint8_t *out_prev)
{
    uint8_t cur = __atomic_load_n(&host->owner_state, __ATOMIC_ACQUIRE);
    for (;;) {
        if (cur != Z8UI_OWNER_IDLE && cur != Z8UI_OWNER_MENU) {
            return 0; /* FACE_BUSY or concurrent MENU_BUSY */
        }
        if (__atomic_compare_exchange_n(&host->owner_state, &cur, Z8UI_OWNER_MENU_BUSY,
                                        0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
            if (out_prev) {
                *out_prev = cur;
            }
            return 1;
        }
    }
}

static FxResult host_detach_internal_locked(z8ui_overlay_host_t *host, uint8_t quiet)
{
    if (!host->attached) {
        return FX_OK;
    }
    if (quiet) {
        host->native.display.exact_colors |= 2u;
    }
    /* Release cached OpenVG handles inside a valid paint() callback (under GUI+VG locks)
     * before detaching. If a frame is currently in flight, propagate FX_BUSY immediately. */
    if (host->native.display.attached && host->page && !host->native.defer_armed) {
        host->backend.release_vg_pending = 1u;
        FxResult prc = zp_native_present(&host->native, host->page, &host->session,
                                         &host->view, zp_clock_ms());
        host->backend.release_vg_pending = 0u;
        if (prc == FX_BUSY) {
            if (quiet) {
                host->native.display.exact_colors &= ~2u;
            }
            return FX_BUSY;
        }
    }
    FxResult rc = zp_native_release(&host->native);
    if (rc != FX_OK) {
        if (quiet) {
            host->native.display.exact_colors &= ~2u;
        }
        return rc; /* Caller retains host storage on FX_BUSY and retries. */
    }
    zp_close(&host->session);
    if (host->ctrl_ready) {
        z8ui_menu_controller_deinit(&host->controller);
        host->ctrl_ready = 0u;
    }
    /* If any VG handle survived (e.g. defer_armed skipped release paint), stash it
     * so the next OpenVG frame destroys it deterministically with zero leaks. */
    z8ui_detach_vg(&host->backend.ui, &host->detached_vg);
    z8ui_deinit(&host->backend.ui);
    host->attached = 0u;
    host->page = NULL;
    return FX_OK;
}

static FxResult host_detach_internal(z8ui_overlay_host_t *host, uint8_t quiet)
{
    uint8_t cur = __atomic_load_n(&host->owner_state, __ATOMIC_ACQUIRE);
    for (;;) {
        if (cur == Z8UI_OWNER_IDLE) {
            return FX_OK;
        }
        if (cur != Z8UI_OWNER_MENU) {
            return FX_BUSY;
        }
        if (__atomic_compare_exchange_n(&host->owner_state, &cur, Z8UI_OWNER_MENU_BUSY,
                                        0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
            break;
        }
    }
    FxResult rc = host_detach_internal_locked(host, quiet);
    __atomic_store_n(&host->owner_state,
                     (rc == FX_OK) ? Z8UI_OWNER_IDLE : Z8UI_OWNER_MENU,
                     __ATOMIC_RELEASE);
    return rc;
}

FxResult z8ui_host_open(z8ui_overlay_host_t *host,
                        void *page,
                        const ZpOutput *output,
                        uint32_t initial_view,
                        uint32_t lang,
                        void (*read_snapshot)(void *user_data, ExtSnapshot *out),
                        void *user_data)
{
    if (!host || !page || !output) {
        return FX_ARGUMENT;
    }
    if (!host->has_provider) {
        if (!read_snapshot) {
            return FX_ARGUMENT;
        }
        if (!z8ui_view_is_config(initial_view)) {
            return FX_EMPTY;
        }
    }
    uint8_t prev_owner = Z8UI_OWNER_IDLE;
    if (!host_acquire_menu_busy(host, &prev_owner)) {
        return FX_BUSY;
    }

    if (read_snapshot) {
        ExtSnapshot *snap = &host->controller.scratch_snap;
        z8ui_entry_zero(snap, sizeof(*snap));
        read_snapshot(user_data, snap);
        if (snap->safe_bypass) {
            __atomic_store_n(&host->owner_state, prev_owner, __ATOMIC_RELEASE);
            return FX_EMPTY;
        }
    }

    if (host->face_active) {
        /* Detach any cached face OpenVG handles before tearing down LVGL outside a VG
         * context; backend_paint() destroys them on the first Menu OpenVG frame. */
        z8ui_detach_vg(&host->backend.ui, &host->detached_vg);
        z8ui_face_view_deinit(&host->face_view);
        z8ui_deinit(&host->backend.ui);
        host->face_active = 0u;
    }
    if (host->attached) {
        FxResult drc = host_detach_internal_locked(host, 0u);
        if (drc != FX_OK) {
            __atomic_store_n(&host->owner_state, Z8UI_OWNER_MENU, __ATOMIC_RELEASE);
            return drc;
        }
    }

    uint32_t prev_epoch = host->output_epoch;
    uint8_t saved_has_fonts = host->has_fonts;
    uint8_t saved_has_prov = host->has_provider;
    uint8_t saved_defer_open = host->defer_open;
    uint8_t saved_has_pfocus = host->has_pending_focus;
    uint32_t saved_pfocus = host->pending_focus;
    z8ui_page_provider_t saved_prov = host->provider;
    z8ui_font_provider_t saved_provs[3];
    int32_t saved_lh[3], saved_bl[3];
    for (int i = 0; i < 3; ++i) {
        saved_provs[i] = host->font_provs[i];
        saved_lh[i] = host->font_lh[i];
        saved_bl[i] = host->font_bl[i];
    }
    /* Zero everything before detached_vg / owner_state so owner_state stays
     * atomically Z8UI_OWNER_MENU_BUSY and detached_vg handles stay intact. */
    z8ui_entry_zero(host, offsetof(z8ui_overlay_host_t, detached_vg));
    host->has_provider = saved_has_prov;
    host->provider = saved_prov;
    if (saved_defer_open && saved_has_pfocus) {
        host->has_pending_focus = 1u;
        host->pending_focus = saved_pfocus;
    }
    if (saved_has_fonts) {
        host->has_fonts = 1u;
        for (int i = 0; i < 3; ++i) {
            host->font_provs[i] = saved_provs[i];
            host->font_lh[i] = saved_lh[i];
            host->font_bl[i] = saved_bl[i];
            z8ui_font_init_with_provider(&host->fonts[i], &host->font_provs[i],
                                         host->font_lh[i], host->font_bl[i]);
        }
    }

    ZpOutput out_cfg = *output;
    if (out_cfg.epoch == 0u || (prev_epoch != 0u && (int32_t)(out_cfg.epoch - prev_epoch) <= 0)) {
        out_cfg.epoch = prev_epoch + 1u;
    }
    host->output_epoch = out_cfg.epoch;
    host->page = page;

    uint16_t logical_w = (out_cfg.viewport.w > 0) ? (uint16_t)out_cfg.viewport.w : out_cfg.width;
    uint16_t logical_h = (out_cfg.viewport.h > 0) ? (uint16_t)out_cfg.viewport.h : out_cfg.height;

    host->view.generation = 1u;
    host->view.page = 0x05D5u; /* Nikon Extensions menu page ID; constant while session is open */
    host->view.width = logical_w;
    host->view.height = logical_h;
    host->view.language = (uint8_t)lang;

    if (z8ui_init(&host->backend.ui, host->lvgl_pool, sizeof(host->lvgl_pool),
                  logical_w, logical_h, zp_clock_ms) != 0) {
        __atomic_store_n(&host->owner_state, Z8UI_OWNER_IDLE, __ATOMIC_RELEASE);
        return FX_IO;
    }

    host->controller.current_page = initial_view;
    host->controller.lang = lang;
    host->controller.read_snapshot = read_snapshot;
    host->controller.user_data = user_data;

    host->backend.on_update = host_on_update;
    host->backend.user_data = host;
    host->backend.detached_vg = &host->detached_vg;

    FxResult rc = zp_native_retarget(&host->native, &host->session, NULL, &out_cfg);
    if (rc != FX_OK) {
        z8ui_deinit(&host->backend.ui);
        __atomic_store_n(&host->owner_state, Z8UI_OWNER_IDLE, __ATOMIC_RELEASE);
        return rc;
    }
    if (!zp_open(&host->session, &k_z8ui_host_plugin, &host->view)) {
        z8ui_deinit(&host->backend.ui);
        __atomic_store_n(&host->owner_state, Z8UI_OWNER_IDLE, __ATOMIC_RELEASE);
        return FX_STATE;
    }
    rc = zp_native_set_backend(&host->native, &z8ui_zp_backend, &host->backend);
    if (rc != FX_OK) {
        zp_close(&host->session);
        z8ui_deinit(&host->backend.ui);
        __atomic_store_n(&host->owner_state, Z8UI_OWNER_IDLE, __ATOMIC_RELEASE);
        return rc;
    }
    host->attached = 1u;
    host->native.defer_present = saved_defer_open;

    rc = zp_native_present(&host->native, host->page, &host->session,
                           &host->view, zp_clock_ms());
    /* Auto-calibrate once if Nikon gui_target_dimensions() reported a different surface size. */
    if (rc == FX_STALE &&
        host->native.display.width > 0u && host->native.display.height > 0u &&
        (host->native.display.width != out_cfg.width ||
         host->native.display.height != out_cfg.height)) {
        uint16_t dw = (uint16_t)host->native.display.width;
        uint16_t dh = (uint16_t)host->native.display.height;
        int16_t vx = (out_cfg.viewport.x > 0 && out_cfg.viewport.x < (int16_t)dw) ? out_cfg.viewport.x : 0;
        int16_t vy = (out_cfg.viewport.y > 0 && out_cfg.viewport.y < (int16_t)dh) ? out_cfg.viewport.y : 0;
        uint16_t vw = (uint16_t)(dw - (uint16_t)vx);
        uint16_t vh = (uint16_t)(dh - (uint16_t)vy);
        (void)host_detach_internal_locked(host, 0u);
        out_cfg.epoch += 1u;
        out_cfg.width = dw;
        out_cfg.height = dh;
        out_cfg.viewport.x = vx;
        out_cfg.viewport.y = vy;
        out_cfg.viewport.w = (int16_t)vw;
        out_cfg.viewport.h = (int16_t)vh;
        host->output_epoch = out_cfg.epoch;
        host->view.width = vw;
        host->view.height = vh;
        host->page = page;
        if (z8ui_init(&host->backend.ui, host->lvgl_pool, sizeof(host->lvgl_pool),
                      vw, vh, zp_clock_ms) != 0) {
            __atomic_store_n(&host->owner_state, Z8UI_OWNER_IDLE, __ATOMIC_RELEASE);
            return FX_IO;
        }
        host->controller.current_page = initial_view;
        host->controller.lang = lang;
        host->controller.read_snapshot = read_snapshot;
        host->controller.user_data = user_data;
        host->backend.on_update = host_on_update;
        host->backend.user_data = host;
        host->backend.detached_vg = &host->detached_vg;
        rc = zp_native_retarget(&host->native, &host->session, NULL, &out_cfg);
        if (rc != FX_OK) {
            z8ui_deinit(&host->backend.ui);
            __atomic_store_n(&host->owner_state, Z8UI_OWNER_IDLE, __ATOMIC_RELEASE);
            return rc;
        }
        if (!zp_open(&host->session, &k_z8ui_host_plugin, &host->view)) {
            z8ui_deinit(&host->backend.ui);
            __atomic_store_n(&host->owner_state, Z8UI_OWNER_IDLE, __ATOMIC_RELEASE);
            return FX_STATE;
        }
        rc = zp_native_set_backend(&host->native, &z8ui_zp_backend, &host->backend);
        if (rc != FX_OK) {
            zp_close(&host->session);
            z8ui_deinit(&host->backend.ui);
            __atomic_store_n(&host->owner_state, Z8UI_OWNER_IDLE, __ATOMIC_RELEASE);
            return rc;
        }
        host->attached = 1u;
        host->native.defer_present = saved_defer_open;
        if (saved_defer_open && saved_has_pfocus) {
            host->has_pending_focus = 1u;
            host->pending_focus = saved_pfocus;
        }
        rc = zp_native_present(&host->native, host->page, &host->session,
                               &host->view, zp_clock_ms());
    }
    if (rc != FX_OK) {
        (void)host_detach_internal_locked(host, 0u);
        __atomic_store_n(&host->owner_state, Z8UI_OWNER_IDLE, __ATOMIC_RELEASE);
        return rc;
    }
    __atomic_store_n(&host->owner_state, Z8UI_OWNER_MENU, __ATOMIC_RELEASE);
    return FX_OK;
}

FxResult z8ui_host_sync_state(z8ui_overlay_host_t *host,
                              uint32_t view_id,
                              uint32_t lang,
                              uint32_t focus_row)
{
    if (!host || !host->attached) {
        return FX_STATE;
    }
    if (!host->has_provider && !z8ui_view_is_config(view_id)) {
        host->controller.non_config_requested = 1u;
        return z8ui_host_sync(host);
    }
    host->controller.current_page = view_id;
    host->controller.lang = lang;
    if (focus_row != UINT32_MAX) {
        host->pending_focus = focus_row;
        host->has_pending_focus = 1u;
    }
    return z8ui_host_sync(host);
}

FxResult z8ui_host_sync(z8ui_overlay_host_t *host)
{
    if (!host || !host->attached) {
        return FX_STATE;
    }
    if (!host->has_provider && !z8ui_view_is_config(host->controller.current_page)) {
        FxResult drc = host_detach_internal(host, 0u);
        return (drc == FX_OK) ? FX_EMPTY : drc;
    }
    z8ui_backend_request_repaint(&host->backend, &host->native);
    FxResult rc = zp_native_present(&host->native, host->page, &host->session,
                                    &host->view, zp_clock_ms());
    if (rc == FX_EMPTY || host->controller.bypass_active ||
        host->controller.non_config_requested ||
        (!host->has_provider && !z8ui_view_is_config(host->controller.current_page))) {
        FxResult drc = host_detach_internal(host, 0u);
        return (drc == FX_OK) ? FX_EMPTY : drc;
    }
    return rc;
}

FxResult z8ui_host_input_page(z8ui_overlay_host_t *host, const z8ui_page_input_t *in)
{
    if (!host || !host->attached || !host->ctrl_ready || !in) {
        return FX_STATE;
    }
    if (in->kind == Z8UI_INPUT_NONE) {
        return FX_OK;
    }
    int irc = z8ui_menu_controller_input(&host->controller, in);
    if (irc != 0 || host->controller.exited || host->controller.bypass_active ||
        host->controller.non_config_requested ||
        !z8ui_view_is_config(host->controller.current_page)) {
        FxResult drc = host_detach_internal(host, 0u);
        return (drc == FX_OK) ? FX_EMPTY : drc;
    }
    z8ui_backend_request_repaint(&host->backend, &host->native);
    return zp_native_present(&host->native, host->page, &host->session,
                             &host->view, zp_clock_ms());
}

FxResult z8ui_host_input(z8ui_overlay_host_t *host, ZpEvent ev)
{
    z8ui_page_input_t in = z8ui_input_from_zp_event(ev);
    return z8ui_host_input_page(host, &in);
}

FxResult z8ui_host_close(z8ui_overlay_host_t *host)
{
    if (!host) {
        return FX_ARGUMENT;
    }
    return host_detach_internal(host, 1u);
}

FxResult z8ui_host_set_fonts(z8ui_overlay_host_t *host,
                             const z8ui_font_provider_t *title_prov,
                             int32_t title_lh, int32_t title_bl,
                             const z8ui_font_provider_t *body_prov,
                             int32_t body_lh, int32_t body_bl,
                             const z8ui_font_provider_t *small_prov,
                             int32_t small_lh, int32_t small_bl)
{
    if (!host) {
        return FX_ARGUMENT;
    }
    uint8_t prev_owner = Z8UI_OWNER_IDLE;
    if (!host_acquire_menu_busy(host, &prev_owner)) {
        return FX_BUSY;
    }
    const z8ui_font_provider_t *in_p[3] = { title_prov, body_prov, small_prov };
    int32_t in_lh[3] = { title_lh, body_lh, small_lh };
    int32_t in_bl[3] = { title_bl, body_bl, small_bl };

    if (!title_prov && !body_prov && !small_prov) {
        host->has_fonts = 0u;
        if (host->ctrl_ready) {
            host_apply_page_fonts(host);
            host->backend.reset_vg_cache_pending = 1u;
        }
        __atomic_store_n(&host->owner_state, prev_owner, __ATOMIC_RELEASE);
        return FX_OK;
    }

    for (int i = 0; i < 3; ++i) {
        if (in_p[i]) {
            host->font_provs[i] = *in_p[i];
            host->font_lh[i] = in_lh[i];
            host->font_bl[i] = in_bl[i];
            z8ui_font_init_with_provider(&host->fonts[i], &host->font_provs[i],
                                         host->font_lh[i], host->font_bl[i]);
        } else {
            host->fonts[i] = z8ui_font_default;
        }
    }
    host->has_fonts = 1u;
    if (host->ctrl_ready) {
        host_apply_page_fonts(host);
        host->backend.reset_vg_cache_pending = 1u;
    }
    __atomic_store_n(&host->owner_state, prev_owner, __ATOMIC_RELEASE);
    return FX_OK;
}

FxResult z8ui_host_set_menu_fonts(z8ui_overlay_host_t *host,
                                  const z8ui_font_provider_t *provs,
                                  const int32_t *line_heights,
                                  const int32_t *base_lines)
{
    if (!host || (provs && (!line_heights || !base_lines))) {
        return FX_ARGUMENT;
    }
    uint8_t prev_owner = Z8UI_OWNER_IDLE;
    if (!host_acquire_menu_busy(host, &prev_owner)) {
        return FX_BUSY;
    }
    host->has_menu_fonts = provs ? 1u : 0u;
    for (int i = 0; provs && i < 3; ++i) {
        host->menu_provs[i] = provs[i];
        z8ui_font_init_with_provider(&host->menu_fonts[i], &host->menu_provs[i],
                                     line_heights[i], base_lines[i]);
    }
    if (host->ctrl_ready) {
        host_apply_page_fonts(host);
        host->backend.reset_vg_cache_pending = 1u;
    }
    __atomic_store_n(&host->owner_state, prev_owner, __ATOMIC_RELEASE);
    return FX_OK;
}

FxResult z8ui_host_set_provider(z8ui_overlay_host_t *host,
                                const z8ui_page_provider_t *provider)
{
    if (!host) {
        return FX_ARGUMENT;
    }
    if (!provider || !provider->build_model) {
        host->has_provider = 0u;
        host->provider.build_model = NULL;
        host->provider.user_data = NULL;
        return FX_OK;
    }
    host->provider = *provider;
    host->has_provider = 1u;
    return FX_OK;
}

uint32_t z8ui_host_get_focus(const z8ui_overlay_host_t *host)
{
    if (!host || !host->ctrl_ready) {
        return 0u;
    }
    return (uint32_t)host->controller.view.focus_idx;
}

int z8ui_host_is_modal_open(const z8ui_overlay_host_t *host)
{
    if (!host || !host->ctrl_ready) {
        return 0;
    }
    return z8ui_page_view_is_modal_open(&host->controller.view);
}

FxResult z8ui_host_set_alert(z8ui_overlay_host_t *host,
                             const char *title_utf8,
                             const char *body_utf8)
{
    if (!host || !host->attached || !host->ctrl_ready) {
        return FX_STATE;
    }
    z8ui_page_view_set_alert(&host->controller.view, title_utf8, body_utf8);
    host->skip_model_rebuild = 1u;
    z8ui_backend_request_repaint(&host->backend, &host->native);
    return zp_native_present(&host->native, host->page, &host->session,
                             &host->view, zp_clock_ms());
}

FxResult z8ui_host_view_input(z8ui_overlay_host_t *host,
                              const z8ui_page_input_t *in)
{
    if (!host || !host->attached || !host->ctrl_ready || !in) {
        return FX_STATE;
    }
    if (in->kind == Z8UI_INPUT_NONE) {
        return FX_OK;
    }
    z8ui_page_action_t act = z8ui_page_view_handle_input(&host->controller.view, in);
    host->skip_model_rebuild = 1u;
    z8ui_backend_request_repaint(&host->backend, &host->native);
    FxResult rc = zp_native_present(&host->native, host->page, &host->session,
                                    &host->view, zp_clock_ms());
    if (rc != FX_OK) {
        return rc;
    }
    return (act.kind == Z8UI_ACTION_BACK) ? FX_EMPTY : FX_OK;
}

#if !__STDC_HOSTED__
static uint32_t host_fw_create_path(void)
{
    return fx_native_vg_create_path(fx_native_display_profile.vgCreatePath);
}

static const z8ui_vg_ops_t *host_resolve_vg(z8ui_overlay_host_t *host,
                                            const z8ui_vg_ops_t *vg)
{
    if (vg) {
        return vg;
    }
    if (!host) {
        return NULL;
    }
    const FxNativeDisplayProfile *p = &fx_native_display_profile;
    z8ui_vg_ops_t *o = &host->default_vg;
    z8ui_entry_zero(o, sizeof(*o));
#define Z8_BIND(fn) o->fn = (__typeof__(o->fn))(uintptr_t)p->fn
    Z8_BIND(vgClearPath);
    Z8_BIND(vgDestroyPath);
    Z8_BIND(vgAppendPathData);
    Z8_BIND(vgDrawPath);
    Z8_BIND(vgCreatePaint);
    Z8_BIND(vgDestroyPaint);
    Z8_BIND(vgSetPaint);
    Z8_BIND(vgGetPaint);
    Z8_BIND(vgSetParameteri);
    Z8_BIND(vgSetParameterfv);
    Z8_BIND(vgCreateImage);
    Z8_BIND(vgDestroyImage);
    Z8_BIND(vgImageSubData);
    Z8_BIND(vgDrawImage);
    Z8_BIND(vgGetError);
    Z8_BIND(vgSeti);
    Z8_BIND(vgGeti);
    Z8_BIND(vgSetfv);
    Z8_BIND(vgGetfv);
    Z8_BIND(vgLoadMatrix);
    Z8_BIND(vgGetMatrix);
    Z8_BIND(vgClear);
    Z8_BIND(vgSetiv);
    Z8_BIND(vgGetiv);
    Z8_BIND(vgChildImage);
#undef Z8_BIND
    o->create_path = p->vgCreatePath ? host_fw_create_path : NULL;
    return o;
}
#else
static const z8ui_vg_ops_t *host_resolve_vg(z8ui_overlay_host_t *host,
                                            const z8ui_vg_ops_t *vg)
{
    (void)host;
    return vg;
}
#endif

z8ui_face_model_t *z8ui_host_face_model_buf(z8ui_overlay_host_t *host)
{
    return host ? &host->face_model : NULL;
}

FxResult z8ui_host_paint_face_overlay(z8ui_overlay_host_t *host,
                                      const z8ui_vg_ops_t *vg,
                                      int32_t vp_x, int32_t vp_y,
                                      int32_t vp_w, int32_t vp_h,
                                      int32_t surf_h,
                                      uint8_t clear_transp)
{
    vg = host_resolve_vg(host, vg);
    if (!host || !vg || vp_w <= 0 || vp_h <= 0) {
        return FX_ARGUMENT;
    }
    uint8_t expected = Z8UI_OWNER_IDLE;
    if (!__atomic_compare_exchange_n(&host->owner_state, &expected, Z8UI_OWNER_FACE_BUSY,
                                     0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        return FX_BUSY;
    }
    host->overlay_busy = 1u;

    /* Reclaim any previously detached OpenVG handles inside this valid VG context. */
    z8ui_destroy_detached_vg(&host->detached_vg, vg);

    uint16_t rot = host->face_model.rot_deg;
    uint32_t log_w = (rot == 90u || rot == 270u) ? (uint32_t)vp_h : (uint32_t)vp_w;
    uint32_t log_h = (rot == 90u || rot == 270u) ? (uint32_t)vp_w : (uint32_t)vp_h;

    if (!host->face_active) {
        if (host->backend.ui.initialized) {
            z8ui_release_vg(&host->backend.ui, vg);
            z8ui_deinit(&host->backend.ui);
        }
        if (z8ui_init(&host->backend.ui, host->lvgl_pool, sizeof(host->lvgl_pool),
                      log_w, log_h, zp_clock_ms) != 0) {
            host->overlay_busy = 0u;
            __atomic_store_n(&host->owner_state, Z8UI_OWNER_IDLE, __ATOMIC_RELEASE);
            return FX_IO;
        }
        if (z8ui_face_view_init(&host->face_view, &host->backend.ui) != 0) {
            z8ui_deinit(&host->backend.ui);
            host->overlay_busy = 0u;
            __atomic_store_n(&host->owner_state, Z8UI_OWNER_IDLE, __ATOMIC_RELEASE);
            return FX_IO;
        }
        host->face_active = 1u;
    } else {
        z8ui_resize(&host->backend.ui, log_w, log_h);
    }

    if (host->has_fonts) {
        z8ui_face_view_set_fonts(&host->face_view,
                                 &host->fonts[0], &host->fonts[1], &host->fonts[2]);
    } else {
        z8ui_face_view_set_fonts(&host->face_view, NULL, NULL, NULL);
    }

    if (host->backend.reset_vg_cache_pending) {
        z8ui_release_vg(&host->backend.ui, vg);
        host->backend.reset_vg_cache_pending = 0u;
    }

    int src = z8ui_face_view_sync(&host->face_view, &host->face_model);
    if (src != 0) {
        host->overlay_busy = 0u;
        __atomic_store_n(&host->owner_state, Z8UI_OWNER_IDLE, __ATOMIC_RELEASE);
        return FX_IO;
    }

    z8ui_draw_openvg_set_rotation(host->backend.ui.draw_unit, rot);
    z8ui_draw_openvg_set_clear_transparent(host->backend.ui.draw_unit, clear_transp);
    (void)z8ui_update(&host->backend.ui);
    z8ui_invalidate_all(&host->backend.ui);
    int prc = z8ui_paint(&host->backend.ui, vg, vp_x, vp_y,
                         (int32_t)log_w, (int32_t)log_h, surf_h);
    z8ui_draw_openvg_set_rotation(host->backend.ui.draw_unit, 0u);
    z8ui_draw_openvg_set_clear_transparent(host->backend.ui.draw_unit, 0u);

    host->overlay_busy = 0u;
    __atomic_store_n(&host->owner_state, Z8UI_OWNER_IDLE, __ATOMIC_RELEASE);
    return (prc == 0) ? FX_OK : FX_IO;
}

FxResult z8ui_host_release_face_overlay(z8ui_overlay_host_t *host,
                                        const z8ui_vg_ops_t *vg)
{
    if (!host) {
        return FX_ARGUMENT;
    }
    uint8_t cur = __atomic_load_n(&host->owner_state, __ATOMIC_ACQUIRE);
    for (;;) {
        if (cur == Z8UI_OWNER_MENU || cur == Z8UI_OWNER_MENU_BUSY) {
            return FX_OK; /* Menu already owns/reclaimed host and detached VG handles. */
        }
        if (cur != Z8UI_OWNER_IDLE) {
            return FX_BUSY;
        }
        if (__atomic_compare_exchange_n(&host->owner_state, &cur, Z8UI_OWNER_FACE_BUSY,
                                        0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
            break;
        }
    }
    host->overlay_busy = 1u;
    vg = host_resolve_vg(host, vg);
    if (vg) {
        z8ui_destroy_detached_vg(&host->detached_vg, vg);
    }
    if (host->face_active) {
        if (vg) {
            z8ui_release_vg(&host->backend.ui, vg);
        } else {
            z8ui_detach_vg(&host->backend.ui, &host->detached_vg);
        }
        z8ui_face_view_deinit(&host->face_view);
        z8ui_deinit(&host->backend.ui);
        host->face_active = 0u;
    }
    host->overlay_busy = 0u;
    __atomic_store_n(&host->owner_state, Z8UI_OWNER_IDLE, __ATOMIC_RELEASE);
    return FX_OK;
}

#if defined(Z8UI_HAS_FACE_ADAPTER) && Z8UI_HAS_FACE_ADAPTER
extern int z8_face_lvgl_build_model(z8ui_face_model_t *m, uint32_t status,
                                    uint32_t vw, uint32_t vh,
                                    uint16_t rot_deg, uint8_t *out_clear_transp);
#endif

int z8ui_host_prepare_face_overlay(z8ui_overlay_host_t *host,
                                   uint32_t status, uint32_t vw, uint32_t vh,
                                   uint16_t rot_deg, uint8_t *out_clear_transp)
{
    if (!host) {
        return 0;
    }
    uint8_t expected = Z8UI_OWNER_IDLE;
    if (!__atomic_compare_exchange_n(&host->owner_state, &expected, Z8UI_OWNER_FACE_BUSY,
                                     0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        return 0;
    }
    host->overlay_busy = 1u;
    int rc = 0;
#if defined(Z8UI_HAS_FACE_ADAPTER) && Z8UI_HAS_FACE_ADAPTER
    z8ui_entry_zero(&host->face_model, sizeof(host->face_model));
    rc = z8_face_lvgl_build_model(&host->face_model, status, vw, vh, rot_deg, out_clear_transp);
#else
    (void)status; (void)vw; (void)vh; (void)rot_deg; (void)out_clear_transp;
#endif
    host->overlay_busy = 0u;
    __atomic_store_n(&host->owner_state, Z8UI_OWNER_IDLE, __ATOMIC_RELEASE);
    return rc;
}

static void z8ui_host_set_defer_open(z8ui_overlay_host_t *host,
                                     uint8_t defer, uint32_t initial_focus)
{
    if (!host) {
        return;
    }
    host->defer_open = defer ? 1u : 0u;
    if (defer && initial_focus != UINT32_MAX) {
        host->has_pending_focus = 1u;
        host->pending_focus = initial_focus;
    } else {
        host->has_pending_focus = 0u;
    }
}

static int z8ui_host_is_defer_pending(const z8ui_overlay_host_t *host)
{
    if (!host || !host->attached) {
        return 0;
    }
    return (host->native.display.frames == 0u) ? 1 : 0;
}

#if defined(__ELF__)
__attribute__((section(".z8ui.entry"), used))
#endif
const z8ui_entry_table_t z8ui_entry_table = {
    .magic            = Z8UI_ENTRY_MAGIC,
    .version          = Z8UI_ENTRY_VERSION,
    .struct_size      = (uint32_t)sizeof(z8ui_entry_table_t),
    .host_bytes       = (uint32_t)sizeof(z8ui_overlay_host_t),
    .context_bytes    = (uint32_t)sizeof(z8ui_context_t),
    .backend_bytes    = (uint32_t)sizeof(z8ui_backend_ctx_t),
    .controller_bytes = (uint32_t)sizeof(z8ui_menu_controller_t),
    .zp_native_bytes  = (uint32_t)sizeof(ZpNative),
    .zp_session_bytes = (uint32_t)sizeof(ZpSession),
    .reserved0        = 0u,

    .zp_backend       = &z8ui_zp_backend,
    .view_is_config   = z8ui_view_is_config,

    .host_open        = z8ui_host_open,
    .host_sync        = z8ui_host_sync,
    .host_sync_state  = z8ui_host_sync_state,
    .host_input       = z8ui_host_input,
    .host_input_page  = z8ui_host_input_page,
    .host_close       = z8ui_host_close,

    .ctrl_init        = z8ui_menu_controller_init,
    .ctrl_sync        = z8ui_menu_controller_sync,
    .ctrl_input       = z8ui_menu_controller_input,
    .ctrl_deinit      = z8ui_menu_controller_deinit,
    .input_from_zp    = z8ui_input_from_zp_event,
    .request_repaint  = z8ui_backend_request_repaint,

    .zp_open              = zp_open,
    .zp_close             = zp_close,
    .zp_native_retarget   = zp_native_retarget,
    .zp_native_set_backend = zp_native_set_backend,
    .zp_native_present    = zp_native_present,
    .zp_native_release    = zp_native_release,
    .zp_native_request    = zp_native_request,
    .zp_native_wait       = zp_native_wait,
    .host_set_fonts       = z8ui_host_set_fonts,
    .host_set_provider    = z8ui_host_set_provider,
    .host_get_focus       = z8ui_host_get_focus,
    .host_is_modal_open   = z8ui_host_is_modal_open,
    .host_set_alert       = z8ui_host_set_alert,
    .host_view_input      = z8ui_host_view_input,
    .utf16_to_utf8        = z8ui_utf16_to_utf8,
    .host_face_model_buf  = z8ui_host_face_model_buf,
    .host_paint_face_overlay   = z8ui_host_paint_face_overlay,
    .host_release_face_overlay = z8ui_host_release_face_overlay,
    .host_prepare_face_overlay = z8ui_host_prepare_face_overlay,
    .host_set_defer_open       = z8ui_host_set_defer_open,
    .host_is_defer_pending     = z8ui_host_is_defer_pending,
    .host_set_menu_fonts       = z8ui_host_set_menu_fonts,
};

#endif /* Z8_UI_DIRECT_PAINT */
