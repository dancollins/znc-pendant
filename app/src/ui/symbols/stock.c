#include "stock.h"

#include "ui/theme.h"
#include "ui/widgets.h"

lv_obj_t* stock_create(
    lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h)
{
    lv_obj_t* stock = ui_box(parent, x, y, w, h);

    lv_obj_set_style_radius(stock, 4, 0);
    ui_style_fill(stock, C_S3);
    ui_style_outline(stock, C_TX3, 2);
    return stock;
}
