#ifndef ZNC_UI_H_
#define ZNC_UI_H_

#include <lvgl.h>

#include "model.h"

enum ui_page
{
    UI_PAGE_JOG,
    UI_PAGE_PROBE,
    UI_PAGE_ZERO,
    UI_PAGE_SETUP,
    UI_PAGE_COUNT,
};

void ui_init(void);
void ui_update(void);
void ui_show_page(enum ui_page page);
enum ui_page ui_current_page(void);
void ui_toast(const char* text);
void ui_send(const struct cmd* cmd);

lv_obj_t* ui_jog_create(lv_obj_t* parent);
void ui_jog_update(const struct model* model);

lv_obj_t* ui_probe_create(lv_obj_t* parent);
void ui_probe_update(const struct model* model);
void ui_probe_select(int target);

lv_obj_t* ui_zero_create(lv_obj_t* parent);
void ui_zero_update(const struct model* model);

lv_obj_t* ui_setup_create(lv_obj_t* parent);
void ui_setup_update(const struct model* model);

#endif
