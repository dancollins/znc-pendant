#ifndef ZNC_UI_WIDGETS_H_
#define ZNC_UI_WIDGETS_H_

#include <lvgl.h>

lv_obj_t* ui_box(lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h);
lv_obj_t* ui_label(
    lv_obj_t* parent,
    const lv_font_t* font,
    lv_color_t color,
    const char* text);
lv_obj_t* ui_button(
    lv_obj_t* parent,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    lv_event_cb_t cb,
    void* user_data);
void ui_style_outline(lv_obj_t* obj, lv_color_t border, int32_t width);
void ui_style_fill(lv_obj_t* obj, lv_color_t bg);

#endif
