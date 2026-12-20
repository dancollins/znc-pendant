#ifndef ZNC_UI_SYMBOL_TARGET_MARK_H_
#define ZNC_UI_SYMBOL_TARGET_MARK_H_

#include <lvgl.h>

#define TARGET_MARK_SIZE 26

lv_obj_t* target_mark_create(lv_obj_t* parent, int32_t cx, int32_t cy);
void target_mark_set(lv_obj_t* mark, bool selected);

#endif
