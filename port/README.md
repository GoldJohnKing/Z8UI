# port/

Freestanding LVGL 9.6.1 port for Nikon Z8 EL1:

- `lv_conf.h` with `LV_ENABLE_GLOBAL_CUSTOM` and `LV_MEM_POOL_ALLOC` (zero `.data` and zero `.bss`).
- Integer-only C runtime shims and monotonic clock binding (`zp_clock_ms`).
- `ZpBackend` bridge (`update` and `paint`) and font adapter.
