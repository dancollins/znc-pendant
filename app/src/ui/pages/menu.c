#include "pages.h"
#include "ui/fonts/font_sans_16.h"
#include "ui/theme.h"
#include "ui/ui.h"
#include "ui/widgets.h"

#define COLS 2
#define ROWS 3
#define TILE_W ((UI_BODY_W - (COLS - 1) * UI_GAP) / COLS)
#define TILE_H ((UI_BODY_H - (ROWS - 1) * UI_GAP) / ROWS)

struct tile
{
    const char* name;
    enum ui_page page;
};

static const struct tile tiles[] = {
    {"Program", UI_PAGE_PROGRAM},
    {"Spindle", UI_PAGE_SPINDLE},
    {"Settings", UI_PAGE_SETTINGS},
};

static void tile_clicked(lv_event_t* e)
{
    const struct tile* t = lv_event_get_user_data(e);

    ui_show_page(t->page);
}

lv_obj_t* menu_page_create(lv_obj_t* parent)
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

        ui_style_outline(btn, C_S4, 1);
        lv_obj_center(ui_label(btn, &font_sans_16, C_TX, tiles[i].name));
    }
    return parent;
}
