# adapter/

LVGL 9 configuration page renderer and `z8-extended` `Z8UiPage` bridge:

- `z8ui_page_lvgl.[ch]`: Portable LVGL list page widget tree, incremental sync, focus/dial/touch/help controller.
- `z8ui_z8ext_bridge.[ch]`: UTF-16LE to UTF-8 bridge connecting `Z8UiPage`, `ExtSnapshot`, `z8ui_press()`, and `ZpEvent` to `z8ui_page_lvgl`.
