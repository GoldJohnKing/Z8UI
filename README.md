# Z8UI

Z8UI is an optional LVGL 9 UI backend with a native OpenVG Draw Unit for `YCX81/z8-extended` on Nikon Z8 (C 3.11).

It connects to `z8-extended` as an external checkout through `--ui-backend lvgl --with-z8ui <path>`. When disabled (`--ui-backend scene`, the default), `z8-extended` links zero files from this repository.

## Directory Layout

- `lvgl/`: Upstream LVGL git submodule pinned to tag `v9.6.1` (`a57f5f6880774798fed780267f0c7f7ed28e4973`).
- `port/`: Freestanding `lv_conf.h`, caller-owned memory pool and clock hooks, font bridge, and `ZpBackend` adapter.
- `draw_openvg/`: LVGL 9 OpenVG Draw Unit and AArch64 `-mgeneral-regs-only` float-argument trampolines.
- `tests/`: Host mock-VG unit tests compiled with Clang ASan and UBSan.
- `docs/`: Integration notes and the OpenVG entry audit (`docs/openvg-entry-audit.md`).

## Checkout Setup

Clone this repository with submodules:

```bash
git clone --recurse-submodules https://github.com/GoldJohnKing/Z8UI.git
```

To run the host ASan/UBSan tests and the AArch64 EL1 freestanding check:

```bash
bash tests/run_tests.sh
```

To validate the checkout from `z8-extended` (`feat/ui-framework` direct-paint branch):

```bash
python3 build.py --ui-backend lvgl --with-z8ui /path/to/Z8UI --check-paths
```

## Integration Contract

Z8UI follows the `z8-extended` direct-paint contract (`docs/ui-backend.md` in `z8-extended`):

1. `update(ctx, view, now_ms, &next_ms)` runs outside the GUI lock and calls `lv_timer_handler()`.
2. `paint(ctx, target)` runs synchronously inside Nikon's GUI traversal with GUI, graphics, and VG RPC locks held, and calls `lv_display_refr_timer(NULL)`.
3. Every compilation unit that shares `FxNativeDisplay` or `ZpNative` must compile with the same `-DZ8_UI_DIRECT_PAINT=1` definition.
