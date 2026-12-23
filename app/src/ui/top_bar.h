#ifndef ZNC_UI_TOP_BAR_H_
#define ZNC_UI_TOP_BAR_H_

#include <lvgl.h>

#include "ui_internal.h"

void top_bar_create(lv_obj_t* parent, lv_event_cb_t on_state);
void top_bar_update(const struct ui_view* v);
void top_bar_message(const char* text, enum ui_message_kind kind);
void top_bar_step(void);

#endif
