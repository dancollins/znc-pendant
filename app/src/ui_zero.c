#include <zephyr/sys/util.h>

#include "ui.h"
#include "ui_theme.h"

#define COLS 3
#define LEGEND_H 24
#define BTN_W ((UI_BODY_W - (COLS - 1) * UI_GAP) / COLS)
#define BTN_H ((UI_BODY_H - LEGEND_H - 2 * UI_GAP) / 2)

struct zero_action
{
    const char* text;
    struct cmd cmd;
    bool moves;
};

static const struct zero_action actions[] = {
    {"Zero\nX", {.type = CMD_ZERO_AXIS, .axis = AXIS_X}, false},
    {"Zero\nY", {.type = CMD_ZERO_AXIS, .axis = AXIS_Y}, false},
    {"Zero\nZ", {.type = CMD_ZERO_AXIS, .axis = AXIS_Z}, false},
    {"Zero\nall", {.type = CMD_ZERO_ALL}, false},
    {"Go\nX0 Y0", {.type = CMD_GOTO_XY0}, true},
    {"Safe\nZ", {.type = CMD_SAFE_Z}, true},
};

static void action_clicked(lv_event_t* e)
{
    const struct zero_action* a = lv_event_get_user_data(e);

    ui_send(&a->cmd);
}

lv_obj_t* ui_zero_create(lv_obj_t* parent)
{
    for (size_t i = 0; i < ARRAY_SIZE(actions); i++) {
        const int row = i / COLS;
        const int col = i % COLS;
        lv_obj_t* btn = ui_button(
            parent,
            col * (BTN_W + UI_GAP),
            row * (BTN_H + UI_GAP),
            BTN_W,
            BTN_H,
            action_clicked,
            (void*)&actions[i]);

        ui_style_outline(
            btn,
            actions[i].moves ? C_WARN : C_S4,
            actions[i].moves ? 2 : 1);
        lv_obj_t* label = ui_label(btn, &font_sans_20, C_TX, actions[i].text);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(label);
    }

    lv_obj_t* swatch = ui_box(parent, 2, UI_BODY_H - LEGEND_H + 6, 12, 12);
    lv_obj_set_style_radius(swatch, 3, 0);
    ui_style_outline(swatch, C_WARN, 2);
    lv_obj_t* legend =
        ui_label(parent, &font_sans_16, C_TX2, "Amber moves the machine");
    lv_obj_set_pos(legend, 22, UI_BODY_H - LEGEND_H + 1);

    return parent;
}

void ui_zero_update(const struct model* m)
{
    ARG_UNUSED(m);
}
