# draw_openvg/

LVGL 9 custom Draw Unit targeting Nikon Z8 C 3.11 OpenVG 1.1:

- Direct OpenVG path, paint, stroke, scissor, and persistent `VGImage` cache implementation.
- AArch64 assembly trampolines for OpenVG calls that take scalar `VGfloat` register arguments under `-mgeneral-regs-only`.
