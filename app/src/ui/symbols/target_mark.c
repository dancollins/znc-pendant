#include "target_mark.h"

#include "ui/theme.h"
#include "ui/widgets.h"

lv_obj_t* target_mark_create(lv_obj_t* parent, int32_t cx, int32_t cy)
{
    lv_obj_t* mark = ui_box(
        parent,
        cx - TARGET_MARK_SIZE / 2,
        cy - TARGET_MARK_SIZE / 2,
        TARGET_MARK_SIZE,
        TARGET_MARK_SIZE);

    lv_obj_set_style_radius(mark, LV_RADIUS_CIRCLE, 0);
    target_mark_set(mark, false);
    return mark;
}

void target_mark_set(lv_obj_t* mark, bool selected)
{
    ui_style_fill(mark, selected ? C_ACC_FILL : C_S2);
    ui_style_outline(mark, selected ? C_WHITE : C_EDGE, 2);
}
