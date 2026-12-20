#include "key_arrow.h"

#include "draw.h"
#include "ui/theme.h"
#include "ui/widgets.h"

static lv_point_t at(const lv_area_t* a, int32_t x, int32_t y)
{
    return (lv_point_t){a->x1 + x, a->y1 + y};
}

static void draw_cb(lv_event_t* e)
{
    lv_obj_t* obj = lv_event_get_target_obj(e);
    lv_layer_t* layer = lv_event_get_layer(e);
    const enum key_arrow_kind kind =
        (enum key_arrow_kind)(uintptr_t)lv_event_get_user_data(e);
    lv_area_t a;

    lv_obj_get_coords(obj, &a);
    if (kind == KEY_ARROW_XY) {
        draw_arrow(layer, at(&a, 2, 15), at(&a, 18, 15), C_AX_X, 2);
        draw_arrow(layer, at(&a, 2, 15), at(&a, 10, 3), C_AX_Y, 2);
    } else {
        draw_arrow(layer, at(&a, 6, 2), at(&a, 6, 18), C_AX_Z, 2);
    }
}

lv_obj_t* key_arrow_create(lv_obj_t* parent, enum key_arrow_kind kind)
{
    lv_obj_t* obj = ui_box(parent, 0, 0, KEY_ARROW_W, KEY_ARROW_H);

    if (kind == KEY_ARROW_Z_DOWN) {
        lv_obj_set_width(obj, KEY_ARROW_W / 2 + 2);
    }
    lv_obj_add_event_cb(
        obj,
        draw_cb,
        LV_EVENT_DRAW_MAIN,
        (void*)(uintptr_t)kind);
    return obj;
}
