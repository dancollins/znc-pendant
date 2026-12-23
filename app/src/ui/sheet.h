#ifndef ZNC_UI_SHEET_H_
#define ZNC_UI_SHEET_H_

#include <lvgl.h>
#include <stdbool.h>

#include "ui_internal.h"

void sheet_create(lv_obj_t* parent);
void sheet_show(bool shown);
bool sheet_shown(void);
void sheet_update(const struct ui_view* v);

#endif
