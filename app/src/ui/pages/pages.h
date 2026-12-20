#ifndef ZNC_UI_PAGES_H_
#define ZNC_UI_PAGES_H_

#include <lvgl.h>

#include "ui/ui_internal.h"

lv_obj_t* jog_page_create(lv_obj_t* parent);
void jog_page_update(const struct ui_view* v);

lv_obj_t* probe_page_create(lv_obj_t* parent);
void probe_page_update(const struct ui_view* v);
void probe_page_select(int target);

lv_obj_t* zero_page_create(lv_obj_t* parent);

lv_obj_t* setup_page_create(lv_obj_t* parent);
void setup_page_update(const struct ui_view* v);

#endif
