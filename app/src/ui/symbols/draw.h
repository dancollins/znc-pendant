#ifndef ZNC_UI_SYMBOL_DRAW_H_
#define ZNC_UI_SYMBOL_DRAW_H_

#include <lvgl.h>

void draw_line(
    lv_layer_t* layer,
    lv_point_t a,
    lv_point_t b,
    lv_color_t color,
    int32_t width);
void draw_dashed(
    lv_layer_t* layer,
    lv_point_t a,
    lv_point_t b,
    lv_color_t color,
    int32_t width);
void draw_arrow(
    lv_layer_t* layer,
    lv_point_t a,
    lv_point_t b,
    lv_color_t color,
    int32_t width);
void draw_dot(
    lv_layer_t* layer,
    lv_point_t c,
    int32_t r,
    lv_color_t fill,
    lv_color_t border,
    int32_t border_w);
void draw_quad(
    lv_layer_t* layer, const lv_point_t* p, lv_color_t fill, lv_color_t edge);

#endif
