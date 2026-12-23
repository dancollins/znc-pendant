#ifndef ZNC_UI_SYMBOL_PROBE_VIEW_H_
#define ZNC_UI_SYMBOL_PROBE_VIEW_H_

#include <lvgl.h>

#define PROBE_VIEW_NONE (-1)

enum probe_view_kind
{
    PROBE_VIEW_OUTSIDE,
    PROBE_VIEW_INSIDE,
    PROBE_VIEW_TOP,
};

typedef void (*probe_view_pick_cb)(int target);

lv_obj_t* probe_view_create(
    lv_obj_t* parent,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    probe_view_pick_cb pick);
void probe_view_set(lv_obj_t* view, enum probe_view_kind kind, int target);

#endif
