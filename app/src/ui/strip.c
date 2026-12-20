#include "strip.h"

#include "fonts/font_mono_14.h"
#include "fonts/font_sans_14.h"
#include "format.h"
#include "theme.h"
#include "widgets.h"

#define COL_W (UI_BODY_W / AXIS_COUNT)
#define COL_PAD 8
#define FILE_PAD 8
#define VALUE_LEN 12

static struct
{
    lv_obj_t* file;
    lv_obj_t* dro;
    lv_obj_t* values[AXIS_COUNT];
} strip;

void strip_create(lv_obj_t* parent)
{
    lv_obj_t* box =
        ui_box(parent, UI_BODY_X, UI_STRIP_Y, UI_BODY_W, UI_STRIP_H);
    const lv_color_t axis_colors[AXIS_COUNT] = {C_AX_X, C_AX_Y, C_AX_Z};

    lv_obj_set_style_radius(box, UI_RADIUS, 0);
    ui_style_fill(box, C_S1);
    ui_style_outline(box, C_S4, 1);

    strip.file = ui_label(box, &font_sans_14, C_TX2, "");
    lv_obj_set_width(strip.file, UI_BODY_W - 2 * FILE_PAD);
    lv_label_set_long_mode(strip.file, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(strip.file, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(strip.file);

    strip.dro = ui_box(box, 0, 0, UI_BODY_W, UI_STRIP_H);
    for (int i = 0; i < AXIS_COUNT; i++) {
        lv_obj_t* letter = ui_label(
            strip.dro,
            &font_mono_14,
            axis_colors[i],
            format_axis_name(i));

        lv_obj_align(letter, LV_ALIGN_LEFT_MID, i * COL_W + COL_PAD, 0);
        strip.values[i] = ui_label(strip.dro, &font_mono_14, C_TX, "");
        lv_obj_align(
            strip.values[i],
            LV_ALIGN_RIGHT_MID,
            -(AXIS_COUNT - 1 - i) * COL_W - COL_PAD,
            0);
    }
}

void strip_update(const struct ui_view* v, bool jog_page)
{
    lv_obj_set_hidden(strip.file, !jog_page);
    lv_obj_set_hidden(strip.dro, jog_page);
    if (jog_page) {
        const char* file = v->machine.file;

        lv_label_set_text(
            strip.file,
            file[0] != '\0' ? file : "No file loaded");
        lv_obj_set_style_text_color(
            strip.file,
            file[0] != '\0' ? C_TX2 : C_TX3,
            0);
        return;
    }
    for (int i = 0; i < AXIS_COUNT; i++) {
        char value[VALUE_LEN];

        format_um_short(v->machine.pos_um[i], value, sizeof(value));
        lv_label_set_text(strip.values[i], value);
    }
}
