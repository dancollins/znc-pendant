#ifndef ZNC_UI_POPUP_H_
#define ZNC_UI_POPUP_H_

#include <lvgl.h>
#include <stdbool.h>

#include "ui_internal.h"

void popup_create(lv_obj_t* parent);
bool popup_update(const struct ui_view* v);
void popup_dismiss(void);

#endif
