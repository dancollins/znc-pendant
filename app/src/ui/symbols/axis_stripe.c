#include "axis_stripe.h"

#include "ui/widgets.h"

lv_obj_t* axis_stripe_create(lv_obj_t* parent, int32_t x, int32_t y, int32_t h)
{
    lv_obj_t* stripe = ui_box(parent, x, y, AXIS_STRIPE_W, h);

    lv_obj_set_style_radius(stripe, 2, 0);
    return stripe;
}

void axis_stripe_set(lv_obj_t* stripe, lv_color_t color)
{
    ui_style_fill(stripe, color);
}
