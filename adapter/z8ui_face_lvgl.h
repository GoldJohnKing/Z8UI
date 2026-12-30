/**
 * @file z8ui_face_lvgl.h
 * Portable LVGL 9 Face Management, Enrollment Guidance & Confirmation Scenes
 * (zero .data/.bss, pure integer, heap-backed state).
 */
#ifndef Z8UI_FACE_LVGL_H
#define Z8UI_FACE_LVGL_H

#include <stdint.h>
#include "lvgl/lvgl.h"
#include "z8ui_port.h"

#define Z8UI_FACE_SLOTS      8u
#define Z8UI_FACE_TITLE_MAX  64u
#define Z8UI_FACE_TEXT_MAX   96u
#define Z8UI_FACE_LABEL_MAX  32u

typedef enum {
    Z8UI_FACE_SCENE_NONE = 0,
    Z8UI_FACE_SCENE_GRID,       /* 2x4 Avatar Grid / Quick Actions / Source Pick / Del Confirm */
    Z8UI_FACE_SCENE_INSPECTOR,  /* 600x380 Sample Inspector Wall */
    Z8UI_FACE_SCENE_CONFIRM,    /* Full-screen Direct / Album Enroll Confirmation */
    Z8UI_FACE_SCENE_GUIDE,      /* Transparent LiveView Photo-Capture Framing Guide */
    Z8UI_FACE_SCENE_ENROLL_HUD  /* 384x96 Multi-Angle LiveView Enrollment Guidance Card */
} z8ui_face_scene_kind_t;

typedef enum {
    Z8UI_GRID_MODE_BROWSE      = 0,
    Z8UI_GRID_MODE_ACTIONS     = 1,
    Z8UI_GRID_MODE_SOURCE_PICK = 2,
    Z8UI_GRID_MODE_DEL_CONFIRM = 3
} z8ui_grid_mode_t;

typedef struct {
    uint8_t         valid;
    uint8_t         enabled;
    uint8_t         is_active_vip;
    uint8_t         angle_count;
    uint8_t         adaptive_count;
    uint8_t         _pad[3];
    uint16_t        thumb_gen;
    uint16_t        _pad2;
    const uint16_t *thumb_rgb565; /* 64x64 RGB565 in Z8FaceVault, or NULL */
    char            label[Z8UI_FACE_LABEL_MAX];
} z8ui_face_grid_slot_t;

typedef struct {
    uint8_t  mode;          /* z8ui_grid_mode_t */
    uint8_t  cursor;        /* 0..7 */
    uint8_t  action_cursor; /* 0..3 */
    uint8_t  source_cursor; /* 0..1 */
    uint8_t  del_from_act;  /* 1 if delete confirm opened from actions */
    uint8_t  _pad[3];
    char     title[Z8UI_FACE_TITLE_MAX];
    char     footer_hint[Z8UI_FACE_TEXT_MAX];
    char     toast[Z8UI_FACE_TITLE_MAX];
    char     action_labels[4][Z8UI_FACE_LABEL_MAX];
    char     source_labels[2][Z8UI_FACE_LABEL_MAX];
    char     del_title[Z8UI_FACE_TITLE_MAX];
    char     del_body[Z8UI_FACE_TEXT_MAX];
    z8ui_face_grid_slot_t slots[Z8UI_FACE_SLOTS];
} z8ui_face_grid_model_t;

typedef struct {
    uint8_t         valid;
    uint8_t         eye_locked;
    uint8_t         is_adaptive;
    uint8_t         _pad;
    uint16_t        sharpness;
    uint16_t        thumb_gen;
    const uint16_t *thumb_rgb565; /* 64x64 RGB565 or NULL */
    char            tag[16];
} z8ui_face_sample_t;

typedef struct {
    uint8_t  person_slot;
    uint8_t  enabled;
    uint8_t  core_cnt;
    uint8_t  adapt_cnt;
    uint8_t  sel_sample; /* 0..7 */
    uint8_t  del_armed;
    uint8_t  del_err;
    uint8_t  _pad;
    char     title[Z8UI_FACE_TITLE_MAX];
    char     meta_line1[Z8UI_FACE_TEXT_MAX];
    char     meta_line2[Z8UI_FACE_TEXT_MAX];
    char     warn_text[Z8UI_FACE_TEXT_MAX];
    char     footer_hint[Z8UI_FACE_TEXT_MAX];
    z8ui_face_sample_t samples[Z8UI_FACE_SLOTS];
} z8ui_face_insp_model_t;

typedef struct {
    uint8_t         phase;     /* 0=detect, 1=confirm, 2=saving, 3=success, 4=error */
    uint8_t         focus_btn; /* 0=cancel, 1=confirm */
    uint8_t         show_btns; /* 1 to show OK/Cancel pills */
    uint8_t         _pad;
    uint16_t        portrait_w;
    uint16_t        portrait_h;
    uint16_t        portrait_gen;
    uint16_t        _pad2;
    const uint16_t *portrait_rgb565;
    char            title[Z8UI_FACE_TITLE_MAX];
    char            headline[Z8UI_FACE_TEXT_MAX];
    char            subline[Z8UI_FACE_TEXT_MAX];
    char            btn_ok[Z8UI_FACE_LABEL_MAX];
    char            btn_cancel[Z8UI_FACE_LABEL_MAX];
    char            footer_hint[Z8UI_FACE_TEXT_MAX];
} z8ui_face_confirm_model_t;

typedef struct {
    uint8_t ready; /* 0=white aiming, 1=green ready */
    uint8_t _pad[3];
    char    title[Z8UI_FACE_TITLE_MAX];
    char    hint[Z8UI_FACE_TEXT_MAX];
    char    footer_hint[Z8UI_FACE_TEXT_MAX];
} z8ui_face_guide_model_t;

typedef struct {
    uint8_t         phase;
    uint8_t         step_idx;
    uint8_t         steps_done;
    uint8_t         total_steps;   /* 3 or 4 */
    uint8_t         stability_pct; /* 0..100 */
    uint8_t         accent_mode;   /* 0=yellow, 1=green, 2=orange/alert, 3=grey */
    uint16_t        thumb_gen;
    const uint16_t *thumb_rgb565;  /* optional 64x64 RGB565 */
    char            headline[Z8UI_FACE_TITLE_MAX];
    char            subline[Z8UI_FACE_TITLE_MAX];
} z8ui_face_hud_model_t;

typedef struct {
    uint8_t  kind;     /* z8ui_face_scene_kind_t */
    uint8_t  _pad;
    uint16_t rot_deg;  /* 0, 90, or 270 */
    union {
        z8ui_face_grid_model_t    grid;
        z8ui_face_insp_model_t    insp;
        z8ui_face_confirm_model_t confirm;
        z8ui_face_guide_model_t   guide;
        z8ui_face_hud_model_t     hud;
    } u;
} z8ui_face_model_t;

typedef struct {
    z8ui_context_t  *ui;
    const lv_font_t *font_title;
    const lv_font_t *font_body;
    const lv_font_t *font_small;
    lv_obj_t        *root;
    uint8_t          active_kind;
    uint8_t          created;
    uint16_t         last_w;
    uint16_t         last_h;
    /* Persistent image descriptors referenced by active lv_image widgets. */
    lv_image_dsc_t   img_dscs[Z8UI_FACE_SLOTS + 1u];
} z8ui_face_view_t;

int  z8ui_face_view_init(z8ui_face_view_t *view, z8ui_context_t *ui);
void z8ui_face_view_deinit(z8ui_face_view_t *view);
void z8ui_face_view_set_fonts(z8ui_face_view_t *view,
                              const lv_font_t *font_title,
                              const lv_font_t *font_body,
                              const lv_font_t *font_small);

/* Synchronize LVGL scene tree to match model (transparent or opaque by scene kind). */
int  z8ui_face_view_sync(z8ui_face_view_t *view, const z8ui_face_model_t *model);

#endif /* Z8UI_FACE_LVGL_H */
