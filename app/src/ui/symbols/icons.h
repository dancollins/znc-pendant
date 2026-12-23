#ifndef ZNC_UI_SYMBOL_ICONS_H_
#define ZNC_UI_SYMBOL_ICONS_H_

#include <lvgl.h>

enum icon_kind
{
    ICON_GRID,
    ICON_ARROW_UP,
    ICON_CHEVRON_LEFT,
    ICON_CHEVRON_RIGHT,
};

#define ICON_SIZE 20

lv_obj_t* icon_create(lv_obj_t* parent, enum icon_kind kind);
void icon_set_color(lv_obj_t* icon, lv_color_t color);

#endif
