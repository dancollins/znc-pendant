#include "battery.h"

#include "bus/bus.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#define BODY_W 24
#define NUB_W (BATTERY_SYMBOL_W - BODY_W)
#define FILL_FULL (BODY_W - 6)
#define LOW_PCT 20

void battery_create(
    struct battery_symbol* b, lv_obj_t* parent, int32_t x, int32_t y)
{
    b->body = ui_box(parent, x, y, BODY_W, BATTERY_SYMBOL_H);
    lv_obj_set_style_radius(b->body, 3, 0);
    ui_style_outline(b->body, C_TX2, 2);

    b->nub = ui_box(parent, x + BODY_W, y + 3, NUB_W, BATTERY_SYMBOL_H - 6);
    lv_obj_set_style_radius(b->nub, 1, 0);
    ui_style_fill(b->nub, C_TX2);

    b->fill = ui_box(b->body, 1, 1, FILL_FULL, BATTERY_SYMBOL_H - 6);
    lv_obj_set_style_radius(b->fill, 1, 0);
}

void battery_set(struct battery_symbol* b, uint8_t pct)
{
    const bool present = pct != BATTERY_NONE;

    lv_obj_set_hidden(b->body, !present);
    lv_obj_set_hidden(b->nub, !present);
    if (!present) {
        return;
    }

    const int32_t w = FILL_FULL * pct / 100;

    lv_obj_set_width(b->fill, w > 0 ? w : 1);
    ui_style_fill(b->fill, pct > LOW_PCT ? C_OK : C_ALARM);
}
