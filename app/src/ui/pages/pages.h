#ifndef ZNC_UI_PAGES_H_
#define ZNC_UI_PAGES_H_

#include <lvgl.h>
#include <stddef.h>

#include "ui/ui.h"
#include "ui/ui_internal.h"

lv_obj_t* jog_page_create(lv_obj_t* parent);
void jog_page_update(const struct ui_view* v);

lv_obj_t* probe_grid_page_create(lv_obj_t* parent);

lv_obj_t* probe_op_page_create(lv_obj_t* parent);
void probe_op_page_update(const struct ui_view* v);
void probe_op_page_open(enum probe_kind kind);
void probe_op_page_select(int target);
const char* probe_kind_name(enum probe_kind kind);

lv_obj_t* probe_setup_page_create(lv_obj_t* parent);
void probe_setup_page_update(const struct ui_view* v);
void probe_setup_page_screen(int screen);
void probe_setup_turn(int row, int32_t detents, int tier);
int32_t probe_setup_value(enum setup_row row);
void probe_setup_format(
    enum setup_row row,
    const struct probe_settings* ini,
    char* buf,
    size_t len);

lv_obj_t* zero_page_create(lv_obj_t* parent);
void zero_page_update(const struct ui_view* v);

lv_obj_t* menu_page_create(lv_obj_t* parent);

lv_obj_t* program_page_create(lv_obj_t* parent);
void program_page_update(const struct ui_view* v);

lv_obj_t* spindle_page_create(lv_obj_t* parent);
void spindle_page_update(const struct ui_view* v);

lv_obj_t* settings_page_create(lv_obj_t* parent);
void settings_page_update(const struct ui_view* v);

#endif
