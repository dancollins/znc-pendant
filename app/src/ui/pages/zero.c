#include <zephyr/sys/util.h>

#include "pages.h"
#include "ui/fonts/font_sans_16.h"
#include "ui/fonts/font_sans_20.h"
#include "ui/symbols/swatch.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#define COLS 3
#define LEGEND_H 24
#define BTN_W ((UI_BODY_W - (COLS - 1) * UI_GAP) / COLS)
#define BTN_H ((UI_BODY_H - LEGEND_H - 2 * UI_GAP) / 2)

struct zero_action
{
    const char* text;
    struct request_msg request;
    bool moves;
};

static const struct zero_action actions[] = {
    {"Zero\nX", {.action = ACTION_ZERO_AXIS, .axis = AXIS_X}, false},
    {"Zero\nY", {.action = ACTION_ZERO_AXIS, .axis = AXIS_Y}, false},
    {"Zero\nZ", {.action = ACTION_ZERO_AXIS, .axis = AXIS_Z}, false},
    {"Zero\nall", {.action = ACTION_ZERO_ALL}, false},
    {"Go\nX0 Y0", {.action = ACTION_GOTO_XY0}, true},
    {"Safe\nZ", {.action = ACTION_SAFE_Z}, true},
};

static void action_clicked(lv_event_t* e)
{
    const struct zero_action* a = lv_event_get_user_data(e);

    ui_send(&a->request);
}

lv_obj_t* zero_page_create(lv_obj_t* parent)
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

    swatch_create(parent, 2, UI_BODY_H - LEGEND_H + 6, C_WARN);
    lv_obj_t* legend =
        ui_label(parent, &font_sans_16, C_TX2, "Amber moves the machine");
    lv_obj_set_pos(legend, 22, UI_BODY_H - LEGEND_H + 1);

    return parent;
}
