#ifndef ZNC_UI_H_
#define ZNC_UI_H_

#include <stdbool.h>
#include <stdint.h>

#include "bus/bus.h"

enum ui_page
{
    UI_PAGE_JOG,
    UI_PAGE_PROBE_GRID,
    UI_PAGE_PROBE_OP,
    UI_PAGE_PROBE_SETUP,
    UI_PAGE_ZERO,
    UI_PAGE_MENU,
    UI_PAGE_PROGRAM,
    UI_PAGE_SPINDLE,
    UI_PAGE_SETTINGS,
    UI_PAGE_COUNT,
};

enum probe_kind
{
    PROBE_KIND_OUTSIDE,
    PROBE_KIND_INSIDE,
    PROBE_KIND_TOP,
    PROBE_KIND_BOSS,
    PROBE_KIND_HOLE,
    PROBE_KIND_ANGLE,
    PROBE_KIND_WEB,
    PROBE_KIND_SLOT,
    PROBE_KIND_CALIBRATE,
    PROBE_KIND_RUNOUT,
    PROBE_KIND_COUNT,
};

enum setup_row
{
    SETUP_DEPTH,
    SETUP_ALONG,
    SETUP_STEP_OUT,
    SETUP_SIZE_X,
    SETUP_SIZE_Y,
    SETUP_SPACING,
    SETUP_POINTS,
    SETUP_PIN,
    SETUP_RUNOUT,
    SETUP_CAL_TOUCHES,
    SETUP_ROW_COUNT,
};

#define SETUP_NONE (-1)
#define SETUP_ROWS_PER_SCREEN 5
#define SETUP_SCREENS 2

void ui_init(void);
void ui_step(void);
void ui_run(void);

void ui_show_page(enum ui_page page);
void ui_select_axis(enum axis axis);
void ui_select_step(uint8_t step);
void ui_open_probe(enum probe_kind kind);
void ui_probe_select(int target);
void ui_setup_edit(int row);
void ui_setup_screen(int screen);
void ui_tap_popup(void);
void ui_toggle_sheet(void);
void ui_spindle_edit(bool editing);

#endif
