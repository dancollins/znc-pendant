#ifndef ZNC_UI_SYMBOL_KEY_ARROW_H_
#define ZNC_UI_SYMBOL_KEY_ARROW_H_

#include <lvgl.h>

enum key_arrow_kind
{
    KEY_ARROW_XY,
    KEY_ARROW_Z_DOWN,
};

#define KEY_ARROW_W 20
#define KEY_ARROW_H 20

lv_obj_t* key_arrow_create(lv_obj_t* parent, enum key_arrow_kind kind);

#endif
