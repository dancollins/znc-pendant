#include "top_bar.h"

#include "fonts/font_sans_20.h"
#include "format.h"
#include "symbols/battery.h"
#include "symbols/status_ring.h"
#include "theme.h"
#include "widgets.h"

#define MARGIN 8
#define LABEL_GAP 6

static struct
{
    lv_obj_t* ring;
    lv_obj_t* state;
    struct battery_symbol battery;
} bar;

static lv_color_t state_color(enum machine_state state)
{
    switch (state) {
        case MACHINE_IDLE:
            return C_TX;
        case MACHINE_JOG:
            return C_ACC;
        case MACHINE_RUN:
            return C_OK;
        case MACHINE_HOLD:
        case MACHINE_PROBE:
        case MACHINE_MDI:
            return C_WARN;
        case MACHINE_ALARM:
            return C_ALARM;
        default:
            return C_TX3;
    }
}

void top_bar_create(lv_obj_t* parent)
{
    lv_obj_t* box = ui_box(parent, 0, 0, UI_W, UI_BAR_H);

    ui_style_fill(box, C_S1);
    lv_obj_set_style_border_side(box, LV_BORDER_SIDE_BOTTOM, 0);
    ui_style_outline(box, C_S4, 1);

    bar.ring =
        status_ring_create(box, MARGIN, (UI_BAR_H - STATUS_RING_SIZE) / 2);
    bar.state = ui_label(box, &font_sans_20, C_TX, "");
    lv_obj_align(
        bar.state,
        LV_ALIGN_LEFT_MID,
        MARGIN + STATUS_RING_SIZE + LABEL_GAP,
        0);
    battery_create(
        &bar.battery,
        box,
        UI_W - MARGIN - BATTERY_SYMBOL_W,
        (UI_BAR_H - BATTERY_SYMBOL_H) / 2);
}

void top_bar_update(const struct ui_view* v)
{
    const lv_color_t color = state_color(v->machine.state);

    lv_label_set_text(bar.state, format_state_name(v->machine.state));
    lv_obj_set_style_text_color(bar.state, color, 0);
    status_ring_set(bar.ring, v->deadman, v->deadman ? C_ACC : color);
    battery_set(&bar.battery, v->battery_pct);
}
