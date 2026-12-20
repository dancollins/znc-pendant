#ifndef ZNC_UI_SYMBOL_STATUS_RING_H_
#define ZNC_UI_SYMBOL_STATUS_RING_H_

#include <lvgl.h>

#define STATUS_RING_SIZE 18

lv_obj_t* status_ring_create(lv_obj_t* parent, int32_t x, int32_t y);
void status_ring_set(lv_obj_t* ring, bool filled, lv_color_t color);

#endif
