#include "pages.h"
#include "ui/fonts/font_mono_28.h"
#include "ui/fonts/font_sans_14.h"
#include "ui/fonts/font_sans_16.h"
#include "ui/fonts/font_sans_20.h"
#include "ui/format.h"
#include "ui/symbols/axis_stripe.h"
#include "ui/symbols/icons.h"
#include "ui/theme.h"
#include "ui/ui.h"
#include "ui/widgets.h"

#define STEP_W 50
#define DRO_W (UI_BODY_W - UI_GAP - STEP_W)
#define DRO_H 52
#define GO_Y (AXIS_COUNT * (DRO_H + UI_GAP))
#define GO_H (UI_TALL_H - GO_Y)
#define STRIPE_INSET 14
#define CHIP_COUNT 2
#define SAFE_Z_ICON_Y 6

static const uint8_t chip_steps[CHIP_COUNT] = {2, 1};

static struct
{
    lv_obj_t* rows[AXIS_COUNT];
    lv_obj_t* stripes[AXIS_COUNT];
    lv_obj_t* letters[AXIS_COUNT];
    lv_obj_t* values[AXIS_COUNT];
    lv_obj_t* chips[CHIP_COUNT];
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

static void command_clicked(lv_event_t* e)
{
    const struct request_msg request = {
        .action = (enum action)(uintptr_t)lv_event_get_user_data(e),
    };

    ui_send(&request);
}

static void create_safe_z(lv_obj_t* parent)
{
    lv_obj_t* btn = ui_button(
        parent,
        DRO_W + UI_GAP,
        CHIP_COUNT * (DRO_H + UI_GAP),
        STEP_W,
        DRO_H,
        command_clicked,
        (void*)(uintptr_t)ACTION_SAFE_Z);
    lv_obj_t* icon = icon_create(btn, ICON_ARROW_UP);
    lv_obj_t* label = ui_label(btn, &font_sans_14, C_TX, "Safe Z");

    ui_style_fill(btn, C_S1);
    ui_style_outline(btn, C_S4, 1);
    icon_set_color(icon, C_TX2);
    lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, SAFE_Z_ICON_Y);
    lv_obj_align(label, LV_ALIGN_BOTTOM_MID, 0, -SAFE_Z_ICON_Y);
}

static void create_go(lv_obj_t* parent)
{
    lv_obj_t* go = ui_button(
        parent,
        0,
        GO_Y,
        UI_BODY_W,
        GO_H,
        command_clicked,
        (void*)(uintptr_t)ACTION_GOTO_XY0);
    ui_style_fill(go, C_S1);
    ui_style_outline(go, C_S4, 1);
    lv_obj_center(ui_label(go, &font_sans_20, C_TX, "Go X0 Y0"));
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

    for (int i = 0; i < CHIP_COUNT; i++) {
        char text[8];
        lv_obj_t* chip = ui_button(
            parent,
            DRO_W + UI_GAP,
            i * (DRO_H + UI_GAP),
            STEP_W,
            DRO_H,
            step_clicked,
            (void*)(uintptr_t)chip_steps[i]);

        format_step(chip_steps[i], text, sizeof(text));
        jog.chips[i] = chip;
        lv_obj_center(ui_label(chip, &font_sans_16, C_TX, text));
    }

    create_safe_z(parent);
    create_go(parent);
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
        ui_style_fill(jog.rows[i], selected ? C_ACC_BG : C_S2);
        ui_style_outline(
            jog.rows[i],
            selected ? C_ACC : C_S4,
            selected ? 2 : 1);
        axis_stripe_set(jog.stripes[i], axis_color(i));
    }

    for (int i = 0; i < CHIP_COUNT; i++) {
        const bool selected = chip_steps[i] == v->step;

        ui_style_fill(jog.chips[i], selected ? C_ACC_FILL : C_S2);
        ui_style_outline(jog.chips[i], selected ? C_ACC_FILL : C_S4, 1);
    }
}
