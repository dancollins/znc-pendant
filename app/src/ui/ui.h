#ifndef ZNC_UI_H_
#define ZNC_UI_H_

#include <stdbool.h>
#include <stdint.h>

#include "bus/bus.h"

enum ui_page
{
    UI_PAGE_JOG,
    UI_PAGE_PROBE,
    UI_PAGE_ZERO,
    UI_PAGE_SETUP,
    UI_PAGE_COUNT,
};

void ui_init(void);
void ui_step(void);
void ui_run(void);

void ui_show_page(enum ui_page page);
void ui_select_axis(enum axis axis);
void ui_select_step(uint8_t step);
void ui_probe_select(int target);
void ui_tap_popup(void);

#endif
