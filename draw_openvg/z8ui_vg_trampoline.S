/* AAPCS64 trampoline into Nikon Z8 OpenVG vgCreatePath() from integer-only C.
 *
 * Signature:
 *   VGPath vgCreatePath(VGint pathFormat = 0, VGPathDatatype datatype = 3 (F),
 *                       VGfloat scale = 1.0f, VGfloat bias = 0.0f,
 *                       VGint segHint = 0, VGint coordHint = 0,
 *                       VGbitfield capabilities = 0xfff);
 */
#ifdef __aarch64__
    .text
    .global z8ui_vg_create_path_f32_tramp
    .type   z8ui_vg_create_path_f32_tramp, %function
z8ui_vg_create_path_f32_tramp:
    mov     x16, x0
    mov     w0, #0
    mov     w1, #3
    fmov    s0, #1.0
    fmov    s1, wzr
    mov     w2, #0
    mov     w3, #0
    mov     w4, #0xfff
    br      x16
    .size   z8ui_vg_create_path_f32_tramp, . - z8ui_vg_create_path_f32_tramp
#endif
