#include "pages.h"
#include "ui/fonts/font_mono_28.h"
#include "ui/fonts/font_sans_16.h"
#include "ui/format.h"
#include "ui/symbols/axis_stripe.h"
#include "ui/theme.h"
#include "ui/ui.h"
#include "ui/widgets.h"

#define STEP_W 50
#define DRO_W (UI_BODY_W - UI_GAP - STEP_W)
#define DRO_H ((UI_BODY_H - (AXIS_COUNT - 1) * UI_GAP) / AXIS_COUNT)
#define STEP_H ((UI_BODY_H - (JOG_STEP_COUNT - 1) * UI_GAP) / JOG_STEP_COUNT)
#define STRIPE_INSET 14

static struct
{
    lv_obj_t* rows[AXIS_COUNT];
    lv_obj_t* stripes[AXIS_COUNT];
    lv_obj_t* letters[AXIS_COUNT];
    lv_obj_t* values[AXIS_COUNT];
    lv_obj_t* steps[JOG_STEP_COUNT];
} jog;

static lv_color_t axis_color(enum axis axis)
{
    static const uint32_t colors[AXIS_COUNT] = {0xff6b6b, 0x4cd28a, 0x6aa8ff};

    return lv_color_hex(colors[axis]);
}

static void axis_clicked(lv_event_t* e)
{
    ui_select_axis((enum axis)(uintptr_t)lv_event_get_user_data(e));
}

static void step_clicked(lv_event_t* e)
{
    ui_select_step((uint8_t)(uintptr_t)lv_event_get_user_data(e));
}

lv_obj_t* jog_page_create(lv_obj_t* parent)
{
    for (int i = 0; i < AXIS_COUNT; i++) {
        lv_obj_t* row = ui_button(
            parent,
            0,
            i * (DRO_H + UI_GAP),
            DRO_W,
            DRO_H,
            axis_clicked,
            (void*)(uintptr_t)i);

        jog.rows[i] = row;
        jog.stripes[i] =
            axis_stripe_create(row, 0, STRIPE_INSET, DRO_H - 2 * STRIPE_INSET);
        jog.letters[i] =
            ui_label(row, &font_mono_28, C_TX, format_axis_name(i));
        lv_obj_align(jog.letters[i], LV_ALIGN_LEFT_MID, 12, 0);
        jog.values[i] = ui_label(row, &font_mono_28, C_TX, "");
        lv_obj_align(jog.values[i], LV_ALIGN_RIGHT_MID, -10, 0);
    }

    for (int i = 0; i < JOG_STEP_COUNT; i++) {
        char text[8];
        lv_obj_t* chip = ui_button(
            parent,
            DRO_W + UI_GAP,
            i * (STEP_H + UI_GAP),
            STEP_W,
            STEP_H,
            step_clicked,
            (void*)(uintptr_t)i);

        format_step(i, text, sizeof(text));
        jog.steps[i] = chip;
        lv_obj_center(ui_label(chip, &font_sans_16, C_TX, text));
    }

    return parent;
}

void jog_page_update(const struct ui_view* v)
{
    for (int i = 0; i < AXIS_COUNT; i++) {
        const bool selected = i == (int)v->axis;
        const lv_color_t text = selected ? C_WHITE : C_TX;
        char value[16];

        format_um(v->machine.pos_um[i], value, sizeof(value));
        lv_label_set_text(jog.values[i], value);
        lv_obj_set_style_text_color(jog.letters[i], text, 0);
        lv_obj_set_style_text_color(jog.values[i], text, 0);

        if (selected && v->deadman) {
            ui_style_fill(jog.rows[i], C_ACC_FILL);
            ui_style_outline(jog.rows[i], C_ACC_FILL, 2);
            axis_stripe_set(jog.stripes[i], C_WHITE);
        } else if (selected) {
            ui_style_fill(jog.rows[i], C_ACC_BG);
            ui_style_outline(jog.rows[i], C_ACC, 2);
            axis_stripe_set(jog.stripes[i], axis_color(i));
        } else {
            ui_style_fill(jog.rows[i], C_S2);
            ui_style_outline(jog.rows[i], C_S4, 1);
            axis_stripe_set(jog.stripes[i], axis_color(i));
        }
    }

    for (int i = 0; i < JOG_STEP_COUNT; i++) {
        const bool selected = i == (int)v->step;

        ui_style_fill(jog.steps[i], selected ? C_ACC_FILL : C_S2);
        ui_style_outline(jog.steps[i], selected ? C_ACC_FILL : C_S4, 1);
    }
}
