#ifndef ZNC_UI_SYMBOL_SWATCH_H_
#define ZNC_UI_SYMBOL_SWATCH_H_

#include <lvgl.h>

#define SWATCH_SIZE 12

lv_obj_t* swatch_create(
    lv_obj_t* parent, int32_t x, int32_t y, lv_color_t color);

#endif
