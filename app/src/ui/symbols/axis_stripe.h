#ifndef ZNC_UI_SYMBOL_AXIS_STRIPE_H_
#define ZNC_UI_SYMBOL_AXIS_STRIPE_H_

#include <lvgl.h>

#define AXIS_STRIPE_W 4

lv_obj_t* axis_stripe_create(lv_obj_t* parent, int32_t x, int32_t y, int32_t h);
void axis_stripe_set(lv_obj_t* stripe, lv_color_t color);

#endif
