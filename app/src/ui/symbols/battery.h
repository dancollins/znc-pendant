#ifndef ZNC_UI_SYMBOL_BATTERY_H_
#define ZNC_UI_SYMBOL_BATTERY_H_

#include <lvgl.h>

struct battery_symbol
{
    lv_obj_t* body;
    lv_obj_t* nub;
    lv_obj_t* fill;
};

#define BATTERY_SYMBOL_W 27
#define BATTERY_SYMBOL_H 12

void battery_create(
    struct battery_symbol* b, lv_obj_t* parent, int32_t x, int32_t y);
void battery_set(struct battery_symbol* b, uint8_t pct);

#endif
