#include "pages.h"
#include "ui/fonts/font_sans_16.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#define COLS 3
#define ROWS 4
#define TILE_W ((UI_BODY_W - (COLS - 1) * UI_GAP) / COLS)
#define TILE_H ((UI_TALL_H - (ROWS - 1) * UI_GAP) / ROWS)
#define NO_KIND PROBE_KIND_COUNT

struct tile
{
    const char* name;
    enum probe_kind kind;
    enum ui_page page;
};

static const struct tile tiles[COLS * ROWS] = {
    {"Outside", PROBE_KIND_OUTSIDE, UI_PAGE_PROBE_OP},
    {"Inside", PROBE_KIND_INSIDE, UI_PAGE_PROBE_OP},
    {"Top", PROBE_KIND_TOP, UI_PAGE_PROBE_OP},
    {"Boss", PROBE_KIND_BOSS, UI_PAGE_PROBE_OP},
    {"Hole", PROBE_KIND_HOLE, UI_PAGE_PROBE_OP},
    {"Angle", PROBE_KIND_ANGLE, UI_PAGE_PROBE_OP},
    {"Web", PROBE_KIND_WEB, UI_PAGE_PROBE_OP},
    {"Slot", PROBE_KIND_SLOT, UI_PAGE_PROBE_OP},
    {"Zero", NO_KIND, UI_PAGE_ZERO},
    {"Calibrate", PROBE_KIND_CALIBRATE, UI_PAGE_PROBE_OP},
    {"Runout", PROBE_KIND_RUNOUT, UI_PAGE_PROBE_OP},
    {"Setup", NO_KIND, UI_PAGE_PROBE_SETUP},
};

static void tile_clicked(lv_event_t* e)
{
    const struct tile* t = lv_event_get_user_data(e);

    if (t->kind != NO_KIND) {
        ui_open_probe(t->kind);
    } else {
        ui_show_page(t->page);
    }
}

lv_obj_t* probe_grid_page_create(lv_obj_t* parent)
{
    for (size_t i = 0; i < ARRAY_SIZE(tiles); i++) {
        lv_obj_t* btn = ui_button(
            parent,
            (i % COLS) * (TILE_W + UI_GAP),
            (i / COLS) * (TILE_H + UI_GAP),
            TILE_W,
            TILE_H,
            tile_clicked,
            (void*)&tiles[i]);

        ui_style_outline(btn, tiles[i].kind == NO_KIND ? C_EDGE : C_S4, 1);
        lv_obj_center(ui_label(btn, &font_sans_16, C_TX, tiles[i].name));
    }
    return parent;
}
