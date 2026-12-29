# Switching UI Backends in z8-extended

`z8-extended` supports two UI backend modes through `build.py`:

1. `--ui-backend scene` (default): builds the stock scene UI with zero Z8UI files linked and zero ROM or RAM change.
2. `--ui-backend lvgl --with-z8ui /path/to/Z8UI`: validates the Z8UI checkout (LVGL `v9.6.1`), enables `-DZ8_UI_DIRECT_PAINT=1` uniformly across all shared display units, and cross-compiles and links the freestanding AArch64 EL1 Z8UI payload (`z8ui_lvgl.elf` / `z8ui_lvgl.bin`) against Stage 1's exported symbols.

## Commands

Validate paths for both modes without a firmware image:

```bash
python3 build.py --check-paths
python3 build.py --ui-backend lvgl --with-z8ui /path/to/Z8UI --check-paths
```

Build with the default scene backend:

```bash
python3 build.py --stock Z_8_0311.bin --output-dir out-scene --main-only --skip-fontzh
```

Build with the LVGL direct-paint backend:

```bash
python3 build.py --stock Z_8_0311.bin --output-dir out-lvgl --ui-backend lvgl --with-z8ui /path/to/Z8UI --main-only --skip-fontzh
```

## ROM Bank Placement Status

Final ROM bank placement of `z8ui_lvgl.bin` inside `Z_8_NNNN.bin` waits on upstream automatic bank allocation (Issue #14). Until Issue #14 lands, `--ui-backend lvgl` produces the direct-paint `main.main` firmware plus the Stage-1-linked `z8ui_lvgl.elf` and `z8ui_lvgl.bin` artifacts in the output directory, and records their sizes and SHA-256 digests in the build receipt.
