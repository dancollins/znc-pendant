#ifndef ZNC_UI_INTERNAL_H_
#define ZNC_UI_INTERNAL_H_

#include <lvgl.h>
#include <stdbool.h>

#include "bus/bus.h"

enum ui_message_kind
{
    UI_MESSAGE_HOLD,
    UI_MESSAGE_WARN,
    UI_MESSAGE_ALARM,
};

struct ui_view
{
    struct machine_msg machine;
    uint8_t battery_pct;
    bool deadman;
    enum axis axis;
    uint8_t step;
    bool covered;
    bool spindle_editing;
    uint16_t spindle_rpm;
    uint16_t spindle_override;
    int setup_edit;
};

void ui_send(const struct request_msg* request);
void ui_send_any(const struct request_msg* request);
void ui_message(const char* text, enum ui_message_kind kind);
bool ui_program_running(const struct machine_msg* m);

#endif
