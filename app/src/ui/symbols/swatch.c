#include "swatch.h"

#include "ui/widgets.h"

lv_obj_t* swatch_create(
    lv_obj_t* parent, int32_t x, int32_t y, lv_color_t color)
{
    lv_obj_t* swatch = ui_box(parent, x, y, SWATCH_SIZE, SWATCH_SIZE);

    lv_obj_set_style_radius(swatch, 3, 0);
    ui_style_outline(swatch, color, 2);
    return swatch;
}
