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

## Temporary Local ROM Bank

Before upstream Issue #14 (automatic ROM bank allocation) lands, `--ui-backend lvgl` allocates a temporary local RX ROM bank `z8ui_lvgl` at `0x40A80000..0x40AC0000` (256 KiB) and injects `z8ui_lvgl.bin` directly into `main.main` and `Z_8_0471.bin`:

1. `0x40A80000..0x40AC0000` is a contiguous zero cave in stock `Z_8_0311.bin`, strictly below Nikon's stock RX loader limit (`0x40B8A000`).
2. It does not overlap any `z8-extended` core or module bank, CJK font bank, `compat/spaf`, or `hs-rate`.
3. The read-only entry table `z8ui_entry_table` (`.z8ui.entry`, magic `"Z8UI"`) sits at `0x40A80000`.
4. Combining `--ui-backend lvgl` with `--with-nfp` is rejected until Issue #14 lands because `0x40A80000..0x40AF2C00` overlaps NFP `STRING_TABLES`.
