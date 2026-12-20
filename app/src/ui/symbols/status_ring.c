#include "status_ring.h"

#include "ui/widgets.h"

lv_obj_t* status_ring_create(lv_obj_t* parent, int32_t x, int32_t y)
{
    lv_obj_t* ring = ui_box(parent, x, y, STATUS_RING_SIZE, STATUS_RING_SIZE);

    lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
    return ring;
}

void status_ring_set(lv_obj_t* ring, bool filled, lv_color_t color)
{
    if (filled) {
        ui_style_fill(ring, color);
    } else {
        lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, 0);
    }
    ui_style_outline(ring, color, 2);
}
