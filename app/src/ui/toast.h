#ifndef ZNC_UI_TOAST_H_
#define ZNC_UI_TOAST_H_

#include <lvgl.h>

void toast_create(lv_obj_t* parent);
void toast_show(const char* text);
void toast_step(void);

#endif
