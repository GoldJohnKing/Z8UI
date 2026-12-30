/**
 * @file lv_conf.h
 * Freestanding LVGL 9.6.1 configuration for Z8UI (Nikon Z8 C 3.11 EL1).
 *
 * Guarantees zero .data and zero .bss when compiled with AArch64
 * -ffreestanding -mgeneral-regs-only.
 */
#ifndef LV_CONF_H
#define LV_CONF_H

/* Default display format: 32-bit XRGB8888 (no software framebuffer clear on dummy_buf). */
#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_XRGB8888

/* Builtin freestanding stdlib (TLSF allocator, string, sprintf). */
#define LV_USE_STDLIB_MALLOC  LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_STRING  LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_BUILTIN

/* Caller-owned DRAM heap pool (zero .bss). */
#define LV_MEM_SIZE         (192U * 1024U)
#define LV_MEM_ADR          0x0
#define LV_MEM_POOL_INCLUDE "z8ui_port_hooks.h"
#define LV_MEM_POOL_ALLOC(size) z8ui_port_get_mem_pool(size)

/* Custom caller-owned lv_global_t (zero .data / zero .bss). */
#define LV_ENABLE_GLOBAL_CUSTOM      1
#define LV_GLOBAL_USE_CUSTOM_INCLUDE 1
#define LV_GLOBAL_CUSTOM_INCLUDE     "z8ui_port_hooks.h"
#define LV_GLOBAL_CUSTOM()           z8ui_port_get_global()

/* Standard C freestanding headers. */
#define LV_STDINT_INCLUDE   "stdint.h"
#define LV_STDDEF_INCLUDE   "stddef.h"
#define LV_STDBOOL_INCLUDE  "stdbool.h"
#define LV_INTTYPES_INCLUDE "z8ui_inttypes.h"
#define LV_LIMITS_INCLUDE   "limits.h"
#define LV_STDARG_INCLUDE   "stdarg.h"

/* Bare-metal single-owner model; locking is owned by z8-extended host. */
#define LV_USE_OS LV_OS_NONE

/* Strictly integer-only build (-mgeneral-regs-only). */
#define LV_USE_FLOAT  0
#define LV_USE_MATRIX 0

/* Disable software pixel renderer; OpenVG Draw Unit handles all drawing. */
#define LV_USE_DRAW_SW 0

/* Timing and display defaults. */
#define LV_DEF_REFR_PERIOD 16
#define LV_DPI_DEF         130

/* Minimal caches (OpenVG Draw Unit owns its persistent VGImage LRU cache). */
#define LV_CACHE_DEF_SIZE       0
#define LV_IMAGE_HEADER_CACHE_DEF_CNT 0
#define LV_GRADIENT_MAX_STOPS   2

/* Disable logging, asserts, profiler, sysmon, snapshot, observers. */
#define LV_USE_LOG         0
#define LV_USE_ASSERT      0
#define LV_USE_ASSERT_MALLOC 0
#define LV_USE_ASSERT_NULL 0
#define LV_USE_ASSERT_STYLE 0
#define LV_USE_ASSERT_MEM_INTEGRITY 0
#define LV_USE_ASSERT_OBJ  0
#define LV_USE_SYSMON      0
#define LV_USE_PROFILER    0
#define LV_USE_SNAPSHOT    0
#define LV_USE_OBJ_ID      0
#define LV_USE_OBJ_NAME    0
#define LV_USE_OBSERVER    0
#define LV_USE_BIDI        0
#define LV_USE_ARABIC_PERSIAN_CHARS 0
#define LV_USE_TRANSLATION 0

/* Single font adapter isolated in port/z8ui_font.c. */
#define LV_FONT_MONTSERRAT_14 0
#define LV_FONT_MONTSERRAT_14_ALIGNED 0
#define LV_FONT_DEFAULT_CUSTOM 1
#define LV_FONT_CUSTOM_DECLARE extern const lv_font_t z8ui_font_default;
#define LV_FONT_DEFAULT        (&z8ui_font_default)
#define LV_USE_FONT_COMPRESSED 0
#define LV_USE_FONT_PLACEHOLDER 1
#define LV_TXT_ENC LV_TXT_ENC_UTF8

/* Layout engines. */
#define LV_USE_FLEX 1
#define LV_USE_GRID 0

/* Themes. */
#define LV_USE_THEME_DEFAULT 1
#define LV_THEME_DEFAULT_DARK 1
#define LV_THEME_DEFAULT_GROW 0
#define LV_THEME_DEFAULT_TRANSITION_TIME 0
#define LV_USE_THEME_SIMPLE 0
#define LV_USE_THEME_MONO   0

/* Core widgets needed for Phase 1 & Phase 2 config pages. */
#define LV_USE_LABEL        1
#define LV_USE_BUTTON       1
#define LV_USE_LIST         1
#define LV_USE_SWITCH       1
#define LV_USE_LINE         1
#define LV_USE_IMAGE        1
#define LV_USE_BAR          1
#define LV_USE_SLIDER       1

/* Disable unused widgets to keep ROM footprint small. */
#define LV_USE_ANIMIMG      0
#define LV_USE_ARC          0
#define LV_USE_ARCLABEL     0
#define LV_USE_BUTTONMATRIX 0
#define LV_USE_CALENDAR     0
#define LV_USE_CANVAS       0
#define LV_USE_CHART        0
#define LV_USE_CHECKBOX     0
#define LV_USE_DROPDOWN     0
#define LV_USE_IMAGEBUTTON  0
#define LV_USE_KEYBOARD     0
#define LV_USE_LED          0
#define LV_USE_LOTTIE       0
#define LV_USE_MENU         0
#define LV_USE_MSGBOX       0
#define LV_USE_QRCODE       0
#define LV_USE_ROLLER       0
#define LV_USE_SCALE        0
#define LV_USE_SPAN         0
#define LV_USE_SPANGROUP    0
#define LV_USE_SPINBOX      0
#define LV_USE_SPINNER      0
#define LV_USE_TABLE        0
#define LV_USE_TABVIEW      0
#define LV_USE_TEXTAREA     0
#define LV_USE_TILEVIEW     0
#define LV_USE_WIN          0

#endif /* LV_CONF_H */
