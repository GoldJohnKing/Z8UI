# OpenVG Entry Point and Trampoline Audit (Phase 0.3)

Baseline checked: `upstream/feat/ui-framework` at commit `14de8b5`.
Files audited:

- `core/display/include/z8_display_vg.h` (`FxNativeDisplayProfile`, 69 fields, `0x228` bytes)
- `core/display/display_profile.c` (Nikon Z8 C 3.11 ROM addresses)
- `core/display/native_display.c` (`paint_vg()` wrapper and VG state save/restore)
- `core/display/native_vg_call.S` (AAPCS64 float-argument trampoline)
- `core/pipeline/builder.py` (Stage 0 relocation offsets on `fx_native_display_profile`)

## 1. OpenVG Entries Already Available (25 Entries)

All 25 OpenVG fields in `FxNativeDisplayProfile` have non-zero Nikon Z8 C 3.11 ROM addresses in `core/display/display_profile.c`:

| Group | Function | Z8 C 3.11 Address | Scalar Float Regs | Trampoline Needed |
| --- | --- | --- | --- | --- |
| Path | `vgCreatePath` | `0x40252f0c` | `s0` (scale), `s1` (bias) | Yes (wrapped by `fx_native_vg_create_path`) |
| Path | `vgClearPath` | `0x40252fb0` | None | No |
| Path | `vgDestroyPath` | `0x4025301c` | None | No |
| Path | `vgAppendPathData` | `0x4025321c` | None (pointer) | No |
| Path | `vgDrawPath` | `0x402538fc` | None | No |
| Paint | `vgCreatePaint` | `0x40253998` | None | No |
| Paint | `vgDestroyPaint` | `0x40253a04` | None | No |
| Paint | `vgSetPaint` | `0x40253a74` | None | No |
| Paint | `vgGetPaint` | `0x40253b2c` | None | No |
| Paint | `vgSetParameteri` | `0x40251db8` | None | No |
| Paint | `vgSetParameterfv` | `0x40251f34` | None (pointer) | No |
| Image | `vgCreateImage` | `0x40253d10` | None | No |
| Image | `vgDestroyImage` | `0x40253e40` | None | No |
| Image | `vgImageSubData` | `0x40253f74` | None (pointer) | No |
| Image | `vgDrawImage` | `0x4025449c` | None | No |
| Image | `vgSetPixels` | `0x40254534` | None | No |
| Image | `vgGetPixels` | `0x40254730` | None | No |
| State | `vgGetError` | `0x402517fc` | None | No |
| State | `vgSeti` | `0x402518a8` | None | No |
| State | `vgGeti` | `0x40251a84` | None | No |
| State | `vgSetfv` | `0x40251908` | None (pointer) | No |
| State | `vgGetfv` | `0x40251ae8` | None (pointer) | No |
| State | `vgClear` | `0x40252e8c` | None | No |
| Matrix | `vgLoadMatrix` | `0x40252a68` | None (pointer) | No |
| Matrix | `vgGetMatrix` | `0x40252ac0` | None (pointer) | No |

Additional host helpers already available:

- `native_rgba_float_conversion` (`0x402e8444`): converts packed `0xRRGGBBAA` to four IEEE-754 floats without FP instructions.
- `Z8_VG_FINISH()` (`0x40251268`): `paint_vg()` calls this automatically after `disp->paint()` returns.

## 2. Missing OpenVG Entries Needed from Upstream

| Priority | Function | Why Needed | Scalar Float Regs | Phase 1 Workaround |
| --- | --- | --- | --- | --- |
| High | `vgSetiv` | Sets `VG_SCISSOR_RECTS` (`0x1106`) for LVGL clip areas (scroll containers, partial redraw, truncated text). `vgSeti` cannot set vector parameters. | None (pointer) | Software/geometry clamping for axis-aligned fills only; cannot clip rounded paths or glyphs cleanly. |
| High | `vgGetiv` | Saves and restores caller `VG_SCISSOR_RECTS` around `paint()`. | None (pointer) | Required alongside `vgSetiv`. |
| Medium | `vgChildImage` | Draws a sub-rectangle from a shared `VGImage` glyph or icon atlas without scissor churn. | None | Cache one small `VGImage` handle per glyph or icon in a fixed LRU table using existing `vgCreateImage`, `vgImageSubData`, and `vgDrawImage`. |
| Low | `vgGetVectorSize` | Queries prior `VG_SCISSOR_RECTS` count before saving. | None | Optional if Nikon GUI uses at most one scissor rect or leaves scissoring disabled. |

### Important `FxNativeDisplayProfile` Layout Constraint

`core/pipeline/builder.py` patches fixed offsets inside `fx_native_display_profile`:

- `+0xC0`: `pb_output_target_enabled`
- `+0xC8`: `pb_output_target_enable`
- `+0xD8`: `pb_output_backing_rectangle`
- `+0x100`: `native_menu_compositor_submit` (`live_ui_evf_submit`)
- `+0x228`: end of `FxNativeDisplayProfile` (`69 * 8 = 552` bytes), where the Stage 0 call relocation scan starts.

Any new entries added to `FxNativeDisplayProfile` must append after `vgSetPixels`, and `builder.py` must update the `+0x228` scan start offset to match the new struct size.

## 3. Functions Not Needed (Avoids Extra Entries and Float Trampolines)

- `vgSetf` and `vgGetf`: not needed. OpenVG 1.1 accepts `vgSetfv(param, 1, &bits)` and `vgGetfv(param, 1, &bits)` for scalar float state such as `VG_STROKE_LINE_WIDTH` and `VG_STROKE_MITER_LIMIT`. Both pass pointers in integer registers.
- `vgSetParameterf`: not needed. `vgSetParameterfv(paint, param, 1, &bits)` handles scalar float paint parameters via pointer.
- `vgLoadIdentity`, `vgTranslate`, `vgScale`, `vgRotate`, `vgMultMatrix`: not needed. The Draw Unit constructs 3x3 IEEE-754 matrices in `uint32_t[9]` and uploads them with `vgLoadMatrix`.
- `vgSetColor`: not needed. `vgSetParameterfv(paint, VG_PAINT_COLOR, 4, rgba_f32)` sets exact RGBA color.

## 4. `-mgeneral-regs-only` Trampoline Assessment

Only `vgCreatePath` takes scalar `VGfloat` register arguments (`s0` and `s1`).

- Existing `fx_native_vg_create_path(uintptr_t fn)` in `core/display/native_vg_call.S` fixes `datatype = VG_PATH_DATATYPE_F (3)`, `scale = 1.0f`, `bias = 0.0f`, `caps = 0xfff`. This is sufficient for Phase 1.
- Optional enhancement in `z8ui/draw_openvg/`: a generic trampoline `z8ui_vg_create_path(fn, format, datatype, scale_f32_bits, bias_f32_bits, seg_hint, coord_hint, caps)` if Phase 1 wants `VG_PATH_DATATYPE_S_16` or `S_32` integer coordinates.
- No other float-argument trampolines are needed.

## 5. VG State Ownership Inside `paint()`

`paint_vg()` in `core/display/native_display.c` saves and restores:

- `VG_MATRIX_MODE`, `VG_MATRIX_PATH_USER_TO_SURFACE`, `VG_MATRIX_IMAGE_USER_TO_SURFACE`
- `VG_FILL_PATH` paint
- `VG_CLEAR_COLOR`
- `VG_IMAGE_QUALITY`, `VG_BLEND_MODE`, `VG_IMAGE_MODE`, `VG_MASKING`, `VG_COLOR_TRANSFORM`, `VG_SCISSORING`

The OpenVG Draw Unit must save and restore any other state it modifies before returning from `paint()`:

- `VG_STROKE_PATH` paint (using existing `vgGetPaint` and `vgSetPaint`)
- `VG_STROKE_LINE_WIDTH`, `VG_STROKE_MITER_LIMIT` (using existing `vgGetfv` and `vgSetfv`)
- `VG_STROKE_CAP_STYLE`, `VG_STROKE_JOIN_STYLE`, `VG_FILL_RULE` (using existing `vgGeti` and `vgSeti`)
- `VG_SCISSOR_RECTS` (once `vgGetiv` and `vgSetiv` are available in `FxNativeDisplayProfile`)
