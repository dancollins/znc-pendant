#include <git_version.h>

#include "pages.h"
#include "ui/fonts/font_sans_16.h"
#include "ui/theme.h"
#include "ui/widgets.h"

enum setup_row
{
    ROW_LINK,
    ROW_DEADMAN,
    ROW_UNITS,
    ROW_FIRMWARE,
    ROW_COUNT,
};

#define ROW_H ((UI_BODY_H - (ROW_COUNT - 1) * UI_GAP) / ROW_COUNT)

static const char* const titles[ROW_COUNT] = {
    "Link",
    "Dead-man",
    "Units",
    "Firmware",
};

static lv_obj_t* values[ROW_COUNT];

lv_obj_t* setup_page_create(lv_obj_t* parent)
{
    for (int i = 0; i < ROW_COUNT; i++) {
        lv_obj_t* row =
            ui_box(parent, 0, i * (ROW_H + UI_GAP), UI_BODY_W, ROW_H);

        lv_obj_set_style_radius(row, UI_RADIUS, 0);
        ui_style_fill(row, C_S2);
        ui_style_outline(row, C_S4, 1);

        lv_obj_t* title = ui_label(row, &font_sans_16, C_TX2, titles[i]);
        lv_obj_align(title, LV_ALIGN_LEFT_MID, 12, 0);
        values[i] = ui_label(row, &font_sans_16, C_TX, "");
        lv_obj_align(values[i], LV_ALIGN_RIGHT_MID, -12, 0);
    }

    lv_label_set_text(values[ROW_UNITS], "mm");
    lv_label_set_text(values[ROW_FIRMWARE], APP_GIT_VERSION);
    return parent;
}

void setup_page_update(const struct ui_view* v)
{
    const bool link = v->machine.link;

    lv_label_set_text(values[ROW_LINK], link ? "Connected" : "Not connected");
    lv_obj_set_style_text_color(values[ROW_LINK], link ? C_OK : C_TX3, 0);

    lv_label_set_text(
        values[ROW_DEADMAN],
        v->deadman ? "Held: live" : "Released: safe");
    lv_obj_set_style_text_color(
        values[ROW_DEADMAN],
        v->deadman ? C_ACC : C_TX3,
        0);
}
