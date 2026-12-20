#include <zephyr/sys/util.h>

#include "pages.h"
#include "ui/fonts/font_sans_20.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#define COLS 3
#define BTN_W ((UI_BODY_W - (COLS - 1) * UI_GAP) / COLS)
#define BTN_H ((UI_BODY_H - UI_GAP) / 2)

struct zero_action
{
    const char* text;
    struct request_msg request;
};

static const struct zero_action actions[] = {
    {"Zero\nX", {.action = ACTION_ZERO_AXIS, .axis = AXIS_X}},
    {"Zero\nY", {.action = ACTION_ZERO_AXIS, .axis = AXIS_Y}},
    {"Zero\nZ", {.action = ACTION_ZERO_AXIS, .axis = AXIS_Z}},
    {"Zero\nall", {.action = ACTION_ZERO_ALL}},
    {"Go\nX0 Y0", {.action = ACTION_GOTO_XY0}},
    {"Safe\nZ", {.action = ACTION_SAFE_Z}},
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

        ui_style_outline(btn, C_S4, 1);
        lv_obj_t* label = ui_label(btn, &font_sans_20, C_TX, actions[i].text);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(label);
    }

    return parent;
}
