#ifndef ZNC_UI_SYMBOL_PROBE_PLAN_H_
#define ZNC_UI_SYMBOL_PROBE_PLAN_H_

#include <lvgl.h>

enum probe_plan_kind
{
    PROBE_PLAN_BOSS,
    PROBE_PLAN_HOLE,
    PROBE_PLAN_WEB,
    PROBE_PLAN_SLOT,
    PROBE_PLAN_ANGLE,
    PROBE_PLAN_PIN,
};

enum probe_plan_face
{
    PROBE_FACE_FRONT,
    PROBE_FACE_LEFT,
    PROBE_FACE_BACK,
    PROBE_FACE_RIGHT,
    PROBE_FACE_COUNT,
};

#define PROBE_PLAN_NONE (-1)

typedef void (*probe_plan_pick_cb)(int face);

lv_obj_t* probe_plan_create(
    lv_obj_t* parent,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    probe_plan_pick_cb pick);
void probe_plan_set(
    lv_obj_t* plan, enum probe_plan_kind kind, int sel, bool reverse);

#endif
