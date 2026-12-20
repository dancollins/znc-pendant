#ifndef ZNC_UI_PANEL_H_
#define ZNC_UI_PANEL_H_

#include <lvgl.h>
#include <stdbool.h>

#include "ui_internal.h"

void panel_create(lv_obj_t* parent);
bool panel_update(const struct ui_view* v, bool shown_on_page);

#endif
