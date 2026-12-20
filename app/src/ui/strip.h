#ifndef ZNC_UI_STRIP_H_
#define ZNC_UI_STRIP_H_

#include <lvgl.h>
#include <stdbool.h>

#include "ui_internal.h"

void strip_create(lv_obj_t* parent);
void strip_update(const struct ui_view* v, bool jog_page);

#endif
