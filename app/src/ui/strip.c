#include "strip.h"

#include "fonts/font_mono_14.h"
#include "format.h"
#include "theme.h"
#include "widgets.h"

#define COL_W (UI_BODY_W / AXIS_COUNT)
#define COL_PAD 8
#define VALUE_LEN 12

static struct
{
    lv_obj_t* box;
    lv_obj_t* values[AXIS_COUNT];
} strip;

void strip_create(lv_obj_t* parent)
{
    const lv_color_t axis_colors[AXIS_COUNT] = {C_AX_X, C_AX_Y, C_AX_Z};

    strip.box = ui_box(parent, UI_BODY_X, UI_STRIP_Y, UI_BODY_W, UI_STRIP_H);
    lv_obj_set_style_radius(strip.box, UI_RADIUS, 0);
    ui_style_fill(strip.box, C_S1);
    ui_style_outline(strip.box, C_S4, 1);

    for (int i = 0; i < AXIS_COUNT; i++) {
        lv_obj_t* letter = ui_label(
            strip.box,
            &font_mono_14,
            axis_colors[i],
            format_axis_name(i));

        lv_obj_align(letter, LV_ALIGN_LEFT_MID, i * COL_W + COL_PAD, 0);
        strip.values[i] = ui_label(strip.box, &font_mono_14, C_TX, "");
        lv_obj_align(
            strip.values[i],
            LV_ALIGN_RIGHT_MID,
            -(AXIS_COUNT - 1 - i) * COL_W - COL_PAD,
            0);
    }
}

void strip_update(const struct ui_view* v, bool shown)
{
    lv_obj_set_hidden(strip.box, !shown);
    if (!shown) {
        return;
    }
    for (int i = 0; i < AXIS_COUNT; i++) {
        char value[VALUE_LEN];

        format_um_short(v->machine.pos_um[i], value, sizeof(value));
        lv_label_set_text(strip.values[i], value);
    }
}
