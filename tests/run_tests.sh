#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
Z8_EXT="${Z8_EXTENDED_DIR:-$ROOT/../z8-extended-wt/z8ui-phase1}"
HOST_CC="${CC:-clang}"
FW_CC="${CLANG_FW:-clang-21}"

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

# Collect minimal LVGL 9.6.1 source list (freestanding core + basic widgets).
collect_lvgl_srcs() {
  find "$ROOT/lvgl/src/core"        "$ROOT/lvgl/src/display"        "$ROOT/lvgl/src/indev"        "$ROOT/lvgl/src/misc"        "$ROOT/lvgl/src/tick"        "$ROOT/lvgl/src/font"        "$ROOT/lvgl/src/image"        "$ROOT/lvgl/src/fs"        "$ROOT/lvgl/src/stdlib/builtin"        "$ROOT/lvgl/src/stdlib"        "$ROOT/lvgl/src/osal"        "$ROOT/lvgl/src/layouts/flex"        "$ROOT/lvgl/src/layouts"        "$ROOT/lvgl/src/themes/default"        "$ROOT/lvgl/src/themes"        "$ROOT/lvgl/src/widgets/label"        "$ROOT/lvgl/src/widgets/button"        "$ROOT/lvgl/src/widgets/list"        "$ROOT/lvgl/src/widgets/switch"        "$ROOT/lvgl/src/widgets/line"        "$ROOT/lvgl/src/widgets/image"        "$ROOT/lvgl/src/widgets/bar"        "$ROOT/lvgl/src/widgets/slider"        -maxdepth 1 -name '*.c' | sort -u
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
  "-I$ROOT/lvgl"
  "-I$ROOT/lvgl/include"
  "-I$ROOT/lvgl/src"
  "-DLV_CONF_INCLUDE_SIMPLE"
)

echo "=== [1/3] Compiling LVGL + Z8UI host library (ASan + UBSan) ==="
mkdir -p "$work/host_objs"
HOST_CFLAGS=(
  -std=c11 -O1 -g -D_POSIX_C_SOURCE=200809L
  -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
  -Wall -Wextra -Wno-unused-parameter -Wno-unused-function
  "${COMMON_INC[@]}"
)

HOST_OBJS=()
HOST_PIDS=()
for src in "${LVGL_SRCS[@]}" "$ROOT/port/z8ui_font.c" "$ROOT/port/z8ui_port.c" "$ROOT/draw_openvg/z8ui_draw_openvg.c" "$ROOT/tests/mock_vg.c"; do
  rel="${src#$ROOT/}"
  obj="$work/host_objs/${rel//\//_}.o"
  extra=()
  # Upstream LVGL 9.6.1 casts void(*)(T*) callbacks to void(*)(void*) in lv_ll_clear_custom.
  if [[ "$rel" == lvgl/* ]]; then
    extra+=(-fno-sanitize=function)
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

echo "=== [1/3] Running test_z8ui_openvg ==="
"$HOST_CC" "${HOST_CFLAGS[@]}" -I"$ROOT/tests"   "$ROOT/tests/test_z8ui_openvg.c" "${HOST_OBJS[@]}" -lm -o "$work/test_z8ui_openvg"
"$work/test_z8ui_openvg"

if [[ -d "$Z8_EXT/core/ui" && -d "$Z8_EXT/core/display/include" ]]; then
  echo "=== [2/3] Running test_z8ui_zp_backend against z8-extended ($Z8_EXT) ==="
  "$HOST_CC" "${HOST_CFLAGS[@]}" -DZ8_UI_DIRECT_PAINT=1 -DV71R7_HOST_TEST     -I"$ROOT/tests"     -I"$Z8_EXT/core/ui" -I"$Z8_EXT/core/display/include" -I"$Z8_EXT/core/include"     "$ROOT/port/z8ui_backend.c"     "$ROOT/tests/test_z8ui_zp_backend.c"     "$Z8_EXT/core/ui/z8_present.c"     "$Z8_EXT/core/ui/z8_present_scene.c"     "$Z8_EXT/core/ui/z8_present_native.c"     "$Z8_EXT/core/ui/z8_output.c"     "$Z8_EXT/core/display/memory.c"     "$Z8_EXT/core/display/scene.c"     "$Z8_EXT/core/display/fx_glyph_export.c"     "$Z8_EXT/core/display/native_display.c"     "${HOST_OBJS[@]}" -lm -o "$work/test_z8ui_zp_backend"
  "$work/test_z8ui_zp_backend"
else
  echo "=== [2/3] Skipping ZpBackend host test (Z8_EXTENDED_DIR not found: $Z8_EXT) ==="
fi

if command -v "$FW_CC" >/dev/null 2>&1; then
  echo "=== [3/3] AArch64 EL1 freestanding cross-compile (-mgeneral-regs-only, zero .data/.bss) ==="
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
  for src in "${LVGL_SRCS[@]}" "$ROOT/port/z8ui_font.c" "$ROOT/port/z8ui_port.c" "$ROOT/draw_openvg/z8ui_draw_openvg.c"; do
    rel="${src#$ROOT/}"
    obj="$work/fw_objs/${rel//\//_}.o"
    "$FW_CC" "${FW_CFLAGS[@]}" -c "$src" -o "$obj" &
    FW_PIDS+=($!)
    FW_OBJS+=("$obj")
    if (( $(jobs -rp | wc -l) >= $(nproc) )); then
      wait -n
    fi
  done
  # Also assemble the AArch64 vgCreatePath trampoline
  "$FW_CC" --target=aarch64-none-elf -mcpu=cortex-a53 -c "$ROOT/draw_openvg/z8ui_vg_trampoline.S" -o "$work/fw_objs/tramp.o" &
  FW_OBJS+=("$work/fw_objs/tramp.o")
  if [[ -d "$Z8_EXT/core/ui" ]]; then
    "$FW_CC" "${FW_CFLAGS[@]}" -DZ8_UI_DIRECT_PAINT=1       -I"$Z8_EXT/core/ui" -I"$Z8_EXT/core/display/include" -I"$Z8_EXT/core/include"       -c "$ROOT/port/z8ui_backend.c" -o "$work/fw_objs/z8ui_backend.o" &
    FW_OBJS+=("$work/fw_objs/z8ui_backend.o")
  fi
  wait

  # Link with ld.lld --gc-sections using a zero-.data/.bss linker script
  # (identical invariant to z8-extended RX-only ROM banks).
  cat > "$work/z8ui_check.ld" <<'LD'
fx_native_vg_create_path = 0x401a0100;
zp_native_request        = 0x401b0100;
memcpy                   = 0x401a0200;
memmove                  = 0x401a0204;
memset                   = 0x401a0208;
memcmp                   = 0x401a020c;
SECTIONS {
  . = 0x40C00000;
  .text : { *(.text*) }
  .rodata : { *(.rodata*) }
  .data : { *(.data*) }
  .bss  : { *(.bss*) *(COMMON) }
  ASSERT(SIZEOF(.data) == 0 && SIZEOF(.bss) == 0, "Z8UI must have zero .data and zero .bss")
  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.ARM.attributes) }
}
LD
  KEEP_SYMS=(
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
  ld.lld --gc-sections --entry=z8ui_init "${KEEP_SYMS[@]}" -T "$work/z8ui_check.ld" "${FW_OBJS[@]}" -o "$work/z8ui_check.elf"
  llvm-size "$work/z8ui_check.elf"
  echo "[PASS] AArch64 EL1 linked with ld.lld --gc-sections: 0 B .data, 0 B .bss, 0 unresolved symbols"
else
  echo "=== [3/3] Skipping AArch64 cross-compile ($FW_CC not on PATH) ==="
fi
