#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
Z8_EXT="${Z8_EXTENDED_DIR:-$ROOT/../z8-extended-wt/z8ui-phase1}"
UI_SDK_DIR="$Z8_EXT/ui/sdk"
UI_RT_DIR="$Z8_EXT/ui/runtime"
HOST_CC="${CC:-clang}"
FW_CC="${CLANG_FW:-clang-21}"

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

collect_lvgl_srcs() {
  find "$ROOT/lvgl/src/core" \
       "$ROOT/lvgl/src/display" \
       "$ROOT/lvgl/src/indev" \
       "$ROOT/lvgl/src/misc" \
       "$ROOT/lvgl/src/tick" \
       "$ROOT/lvgl/src/font" \
       "$ROOT/lvgl/src/image" \
       "$ROOT/lvgl/src/fs" \
       "$ROOT/lvgl/src/stdlib/builtin" \
       "$ROOT/lvgl/src/stdlib" \
       "$ROOT/lvgl/src/osal" \
       "$ROOT/lvgl/src/layouts/flex" \
       "$ROOT/lvgl/src/layouts" \
       "$ROOT/lvgl/src/themes/default" \
       "$ROOT/lvgl/src/themes" \
       "$ROOT/lvgl/src/widgets/label" \
       "$ROOT/lvgl/src/widgets/button" \
       "$ROOT/lvgl/src/widgets/list" \
       "$ROOT/lvgl/src/widgets/switch" \
       "$ROOT/lvgl/src/widgets/line" \
       "$ROOT/lvgl/src/widgets/image" \
       "$ROOT/lvgl/src/widgets/bar" \
       "$ROOT/lvgl/src/widgets/slider" \
       -maxdepth 1 -name '*.c' | sort -u
  find "$ROOT/lvgl/src/draw" -maxdepth 1 -name '*.c' | sort -u
  find "$ROOT/lvgl/src/draw/convert" -name '*.c' | sort -u
  find "$ROOT/lvgl/src/misc/cache" -name '*.c' | sort -u
  echo "$ROOT/lvgl/src/lv_init.c"
}

mapfile -t LVGL_SRCS < <(collect_lvgl_srcs)
echo "LVGL source count: ${#LVGL_SRCS[@]}"

COMMON_INC=(
  "-I$ROOT/port"
  "-I$ROOT/draw_openvg"
  "-I$ROOT/adapter"
  "-I$ROOT/lvgl"
  "-I$ROOT/lvgl/include"
  "-I$ROOT/lvgl/src"
  "-DLV_CONF_INCLUDE_SIMPLE"
)

echo "=== [1/4] Compiling LVGL + Z8UI host library (ASan + UBSan) ==="
mkdir -p "$work/host_objs"
HOST_CFLAGS=(
  -std=c11 -O1 -g -D_POSIX_C_SOURCE=200809L
  -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
  -Wall -Wextra -Wno-unused-parameter -Wno-unused-function
  "${COMMON_INC[@]}"
)

HOST_OBJS=()
HOST_PIDS=()
for src in "${LVGL_SRCS[@]}" "$ROOT/port/z8ui_font.c" "$ROOT/port/z8ui_port.c" "$ROOT/draw_openvg/z8ui_draw_openvg.c" "$ROOT/adapter/z8ui_page_lvgl.c" "$ROOT/adapter/z8ui_face_lvgl.c" "$ROOT/tests/mock_vg.c"; do
  rel="${src#$ROOT/}"
  obj="$work/host_objs/${rel//\//_}.o"
  extra=()
  if [[ "$rel" == lvgl/* ]]; then
    if "$HOST_CC" --version 2>/dev/null | grep -qi clang; then
      extra+=(-fno-sanitize=function)
    fi
  fi
  "$HOST_CC" "${HOST_CFLAGS[@]}" "${extra[@]}" -c "$src" -o "$obj" &
  HOST_PIDS+=($!)
  HOST_OBJS+=("$obj")
  if (( $(jobs -rp | wc -l) >= $(nproc) )); then
    wait -n
  fi
done
for pid in "${HOST_PIDS[@]}"; do
  wait "$pid"
done

echo "=== [1/4] Running test_z8ui_openvg ==="
"$HOST_CC" "${HOST_CFLAGS[@]}" -I"$ROOT/tests" \
  "$ROOT/tests/test_z8ui_openvg.c" "${HOST_OBJS[@]}" -lm -o "$work/test_z8ui_openvg"
"$work/test_z8ui_openvg"

if [[ -d "$UI_SDK_DIR" && -d "$Z8_EXT/core/ui" && -d "$Z8_EXT/core/display/include" ]]; then
  echo "=== [2/4] Running test_z8ui_zp_backend against z8-extended ($Z8_EXT) ==="
  "$HOST_CC" "${HOST_CFLAGS[@]}" -DZ8_UI_DIRECT_PAINT=1 -DV71R7_HOST_TEST \
    -I"$ROOT/tests" -I"$UI_SDK_DIR" \
    -I"$Z8_EXT/core/ui" -I"$Z8_EXT/core/display/include" -I"$Z8_EXT/core/include" \
    "$ROOT/port/z8ui_backend.c" \
    "$ROOT/tests/test_z8ui_zp_backend.c" \
    "$UI_RT_DIR/z8_present.c" \
    "$UI_RT_DIR/z8_output.c" \
    "$UI_RT_DIR/z8_refresh.c" \
    "$Z8_EXT/core/ui/z8_present_scene.c" \
    "$Z8_EXT/core/ui/z8_present_native.c" \
    "$Z8_EXT/core/display/memory.c" \
    "$Z8_EXT/core/display/scene.c" \
    "$Z8_EXT/core/display/fx_glyph_export.c" \
    "$Z8_EXT/core/display/native_display.c" \
    "${HOST_OBJS[@]}" -lm -o "$work/test_z8ui_zp_backend"
  "$work/test_z8ui_zp_backend"

  echo "=== [3/4] Running test_z8ui_lut_pilot against real Z8UI_PAGE tables ==="
  Z8_PAGE_SRCS=("$Z8_EXT/core/ui/z8_ui.c")
  while IFS= read -r file; do
    Z8_PAGE_SRCS+=("$Z8_EXT/$file")
  done < <(sed -n 's/^Z8UI_PAGE(.*\"\([^\"]*\)\")$/\1/p' "$Z8_EXT/core/ui/pages.def" | sort -u)
  Z8_EXT_INCS=(
    "-I$UI_SDK_DIR"
    "-I$Z8_EXT/core/ui"
    "-I$Z8_EXT/core/include"
    "-I$Z8_EXT/core/display/include"
    "-I$Z8_EXT/core/layer0"
    "-I$Z8_EXT/core/runtime/ext_menu"
    "-I$Z8_EXT/modules/c64-slots/src"
    "-I$Z8_EXT/modules/sq-video/src"
    "-I$Z8_EXT/modules/filmsim-hdf/src/include"
    "-I$Z8_EXT/modules/live-photo/src/ui"
    "-I$Z8_EXT/modules/ai-af"
    "-I$Z8_EXT/modules/ai-af/include"
    "-I$Z8_EXT/modules/face-priority"
    "-I$Z8_EXT/modules/face-priority/include"
    "-I$Z8_EXT/modules/face-priority/integration"
    "-I$Z8_EXT/modules/face-priority/reid_engine"
    "-I$Z8_EXT/modules/face-priority/ui"
  )
  "$HOST_CC" "${HOST_CFLAGS[@]}" -DZ8_UI_DIRECT_PAINT=1 -DV71R7_HOST_TEST -DZ8_MENU_SIM \
    -I"$ROOT/tests" "${Z8_EXT_INCS[@]}" \
    "$ROOT/adapter/z8ui_z8ext_bridge.c" \
    "$ROOT/tests/test_z8ui_lut_pilot.c" \
    "${Z8_PAGE_SRCS[@]}" \
    "${HOST_OBJS[@]}" -lm -o "$work/test_z8ui_lut_pilot"
  "$work/test_z8ui_lut_pilot"
  echo "=== [3b/4] Running test_z8ui_all_config_pages (all 12 config views) ==="
  "$HOST_CC" "${HOST_CFLAGS[@]}" -DZ8_UI_DIRECT_PAINT=1 -DV71R7_HOST_TEST -DZ8_MENU_SIM \
    -I"$ROOT/tests" "${Z8_EXT_INCS[@]}" \
    "$ROOT/adapter/z8ui_z8ext_bridge.c" \
    "$ROOT/tests/test_z8ui_all_config_pages.c" \
    "${Z8_PAGE_SRCS[@]}" \
    "${HOST_OBJS[@]}" -lm -o "$work/test_z8ui_all_config_pages"
  "$work/test_z8ui_all_config_pages"
  echo "=== [3c/4] Running test_z8ui_local_integration (entry table + overlay host + native_display) ==="
  "$HOST_CC" "${HOST_CFLAGS[@]}" -DZ8_UI_DIRECT_PAINT=1 -DV71R7_HOST_TEST -DZ8_MENU_SIM \
    -I"$ROOT/tests" "${Z8_EXT_INCS[@]}" \
    "$ROOT/port/z8ui_backend.c" \
    "$ROOT/port/z8ui_entry.c" \
    "$ROOT/adapter/z8ui_z8ext_bridge.c" \
    "$ROOT/tests/test_z8ui_local_integration.c" \
    "$UI_RT_DIR/z8_present.c" \
    "$UI_RT_DIR/z8_output.c" \
    "$UI_RT_DIR/z8_refresh.c" \
    "$Z8_EXT/core/ui/z8_present_scene.c" \
    "$Z8_EXT/core/ui/z8_present_native.c" \
    "$Z8_EXT/core/display/memory.c" \
    "$Z8_EXT/core/display/scene.c" \
    "$Z8_EXT/core/display/fx_glyph_export.c" \
    "$Z8_EXT/core/display/native_display.c" \
    "${Z8_PAGE_SRCS[@]}" \
    "${HOST_OBJS[@]}" -lm -o "$work/test_z8ui_local_integration"
  "$work/test_z8ui_local_integration"
else
  echo "=== [2/4 & 3/4] Skipping z8-extended host tests (Z8_EXTENDED_DIR/ui not found: $Z8_EXT) ==="
fi

if command -v "$FW_CC" >/dev/null 2>&1; then
  echo "=== [4/4] AArch64 EL1 freestanding cross-compile (-mgeneral-regs-only, zero .data/.bss) ==="
  mkdir -p "$work/fw_objs"
  FW_CFLAGS=(
    --target=aarch64-none-elf -mcpu=cortex-a53 -Oz -std=c11
    -ffreestanding -fno-builtin -fno-pic -fno-stack-protector
    -fno-unwind-tables -fno-asynchronous-unwind-tables
    -ffunction-sections -fdata-sections
    -mgeneral-regs-only -mstrict-align -moutline -mno-outline-atomics
    -Wall -Wextra -Wno-unused-parameter -Wno-unused-function
    "${COMMON_INC[@]}"
  )
  FW_OBJS=()
  FW_PIDS=()
  for src in "${LVGL_SRCS[@]}" "$ROOT/port/z8ui_font.c" "$ROOT/port/z8ui_port.c" "$ROOT/draw_openvg/z8ui_draw_openvg.c" "$ROOT/adapter/z8ui_page_lvgl.c" "$ROOT/adapter/z8ui_face_lvgl.c"; do
    rel="${src#$ROOT/}"
    obj="$work/fw_objs/${rel//\//_}.o"
    "$FW_CC" "${FW_CFLAGS[@]}" -c "$src" -o "$obj" &
    FW_PIDS+=($!)
    FW_OBJS+=("$obj")
    if (( $(jobs -rp | wc -l) >= $(nproc) )); then
      wait -n
    fi
  done
  "$FW_CC" --target=aarch64-none-elf -mcpu=cortex-a53 -c "$ROOT/draw_openvg/z8ui_vg_trampoline.S" -o "$work/fw_objs/tramp.o" &
  FW_PIDS+=($!)
  FW_OBJS+=("$work/fw_objs/tramp.o")
  if [[ -d "$UI_SDK_DIR" && -d "$Z8_EXT/core/ui" ]]; then
    "$FW_CC" "${FW_CFLAGS[@]}" -DZ8_UI_DIRECT_PAINT=1 \
      -I"$UI_SDK_DIR" -I"$Z8_EXT/core/ui" -I"$Z8_EXT/core/display/include" -I"$Z8_EXT/core/include" \
      -c "$ROOT/port/z8ui_backend.c" -o "$work/fw_objs/z8ui_backend.o" &
    FW_PIDS+=($!)
    FW_OBJS+=("$work/fw_objs/z8ui_backend.o")
    "$FW_CC" "${FW_CFLAGS[@]}" -DZ8_UI_DIRECT_PAINT=1 "${Z8_EXT_INCS[@]}" \
      -c "$ROOT/adapter/z8ui_z8ext_bridge.c" -o "$work/fw_objs/z8ui_z8ext_bridge.o" &
    FW_PIDS+=($!)
    FW_OBJS+=("$work/fw_objs/z8ui_z8ext_bridge.o")
    "$FW_CC" "${FW_CFLAGS[@]}" -DZ8_UI_DIRECT_PAINT=1 "${Z8_EXT_INCS[@]}" \
      -c "$ROOT/port/z8ui_entry.c" -o "$work/fw_objs/z8ui_entry.o" &
    FW_PIDS+=($!)
    FW_OBJS+=("$work/fw_objs/z8ui_entry.o")
  fi
  for pid in "${FW_PIDS[@]}"; do
    wait "$pid"
  done

  cat > "$work/z8ui_check.ld" <<'LD'
fx_native_vg_create_path  = 0x401a0100;
fx_native_display_profile = 0x401dee00;
zp_native_request         = 0x401b0100;
z8ui_page                 = 0x401b0104;
z8ui_layout               = 0x401b0108;
z8ui_state                = 0x401b010c;
z8ui_checked              = 0x401b0110;
z8ui_format               = 0x401b0114;
z8ui_press                = 0x401b0118;
z8ui_pick                 = 0x401b011c;
z8ui_begin                = 0x401b0120;
ext_cfg_apply_c64_limit   = 0x401b0124;
ext_cfg_apply_c64_hide_c20 = 0x401b0128;
ext_cfg_apply_pref_drive  = 0x401b012c;
ext_cfg_request_action    = 0x401b0130;
ext_cfg_list_c64_slots    = 0x401b0134;
ext_cfg_delete_c64_slot   = 0x401b0138;
ext_cfg_apply_sq_master   = 0x401b013c;
ext_cfg_apply_sq_reset_mode = 0x401b0140;
ext_cfg_follow_subject    = 0x401b0144;
ext_cfg_bird_af           = 0x401b0148;
ext_cfg_apply_af_opt      = 0x401b014c;
ext_cfg_apply_af_c2       = 0x401b0150;
ext_cfg_apply_faceprio    = 0x401b0154;
ext_cfg_apply_face_auto_learn = 0x401b0158;
z8_af_preset_params       = 0x401b015c;
memcpy                   = 0x401a0200;
memmove                  = 0x401a0204;
memset                   = 0x401a0208;
memcmp                   = 0x401a020c;
zp_open                   = 0x401b0160;
zp_close                  = 0x401b0164;
zp_native_retarget        = 0x401b0168;
zp_native_set_backend     = 0x401b016c;
zp_native_present         = 0x401b0170;
zp_native_release         = 0x401b0174;
zp_native_wait            = 0x401b0178;
zp_clock_ms               = 0x401b017c;
SECTIONS {
  . = 0x40A80000;
  .entry : { KEEP(*(.z8ui.entry)) }
  .text : { *(.text*) }
  .rodata : { *(.rodata*) }
  .data : { *(.data*) }
  .bss  : { *(.bss*) *(COMMON) }
  ASSERT(SIZEOF(.data) == 0 && SIZEOF(.bss) == 0, "Z8UI must have zero .data and zero .bss")
  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.ARM.attributes) }
}
LD
  KEEP_SYMS=(
    --undefined=z8ui_entry_table
    --undefined=z8ui_init
    --undefined=z8ui_resize
    --undefined=z8ui_update
    --undefined=z8ui_paint
    --undefined=z8ui_invalidate_all
    --undefined=z8ui_invalidate_area
    --undefined=z8ui_release_vg
    --undefined=z8ui_deinit
    --undefined=z8ui_font_default
    --undefined=z8ui_font_init_with_provider
    --undefined=z8ui_draw_openvg_get_stats
    --undefined=z8ui_vg_create_path_f32_tramp
    --undefined=z8ui_page_view_init
    --undefined=z8ui_page_view_deinit
    --undefined=z8ui_page_view_sync
    --undefined=z8ui_page_view_set_focus
    --undefined=z8ui_page_view_handle_input
    --undefined=lv_label_create
    --undefined=lv_label_set_text
    --undefined=lv_button_create
    --undefined=lv_list_create
    --undefined=lv_switch_create
    --undefined=lv_line_create
    --undefined=lv_image_create
    --undefined=lv_bar_create
    --undefined=lv_slider_create
  )
  if [[ -f "$work/fw_objs/z8ui_backend.o" ]]; then
    KEEP_SYMS+=(--undefined=z8ui_zp_backend --undefined=z8ui_backend_request_repaint)
  fi
  if [[ -f "$work/fw_objs/z8ui_z8ext_bridge.o" ]]; then
    KEEP_SYMS+=(--undefined=z8ui_view_is_config --undefined=z8ui_menu_controller_init --undefined=z8ui_menu_controller_sync --undefined=z8ui_menu_controller_input --undefined=z8ui_menu_controller_deinit --undefined=z8ui_input_from_zp_event)
  fi
  ld.lld --gc-sections --entry=z8ui_init "${KEEP_SYMS[@]}" -T "$work/z8ui_check.ld" "${FW_OBJS[@]}" -o "$work/z8ui_check.elf"
  llvm-size "$work/z8ui_check.elf"
  echo "[PASS] AArch64 EL1 linked with ld.lld --gc-sections: 0 B .data, 0 B .bss, 0 unresolved symbols"
else
  echo "=== [4/4] Skipping AArch64 cross-compile ($FW_CC not on PATH) ==="
fi
