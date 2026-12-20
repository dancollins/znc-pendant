#ifndef ZNC_UI_INTERNAL_H_
#define ZNC_UI_INTERNAL_H_

#include <lvgl.h>
#include <stdbool.h>

#include "bus/bus.h"

struct ui_view
{
    struct machine_msg machine;
    uint8_t battery_pct;
    bool deadman;
    enum axis axis;
    uint8_t step;
};

void ui_send(const struct request_msg* request);
void ui_toast(const char* text);

#endif
