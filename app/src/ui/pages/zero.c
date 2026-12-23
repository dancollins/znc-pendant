#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pages.h"
#include "ui/fonts/font_sans_14.h"
#include "ui/fonts/font_sans_16.h"
#include "ui/fonts/font_sans_20.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#define NOTE_H 24
#define ROT_H 44
#define ROT_Y (UI_BODY_H - ROT_H)
#define CLEAR_W 80
#define BTN_W ((UI_BODY_W - UI_GAP) / 2)
#define BTN_H ((ROT_Y - NOTE_H - 2 * UI_GAP) / 2)
#define ZERO_COUNT 4
#define NOTE_LEN (BUS_TEXT_LEN + 32)
#define ROT_LEN 32

struct zero_action
{
    const char* text;
    struct request_msg request;
};

static const struct zero_action zero_actions[ZERO_COUNT] = {
    {"Zero X", {.action = ACTION_ZERO_AXIS, .axis = AXIS_X}},
    {"Zero Y", {.action = ACTION_ZERO_AXIS, .axis = AXIS_Y}},
    {"Zero Z", {.action = ACTION_ZERO_AXIS, .axis = AXIS_Z}},
    {"Zero all", {.action = ACTION_ZERO_ALL}},
};

static struct
{
    lv_obj_t* note;
    lv_obj_t* rotation;
    int32_t mdeg;
    char offset[BUS_TEXT_LEN];
    bool shown;
} zero;

static void zero_clicked(lv_event_t* e)
{
    const struct zero_action* a = lv_event_get_user_data(e);

    ui_send(&a->request);
}

static void clear_clicked(lv_event_t* e)
{
    ARG_UNUSED(e);
    ui_send(&(struct request_msg){.action = ACTION_CLEAR_ROTATION});
}

lv_obj_t* zero_page_create(lv_obj_t* parent)
{
    zero.note = ui_label(parent, &font_sans_14, C_TX2, "");
    lv_obj_align(zero.note, LV_ALIGN_TOP_MID, 0, 2);

    for (int i = 0; i < ZERO_COUNT; i++) {
        lv_obj_t* btn = ui_button(
            parent,
            (i % 2) * (BTN_W + UI_GAP),
            NOTE_H + (i / 2) * (BTN_H + UI_GAP),
            BTN_W,
            BTN_H,
            zero_clicked,
            (void*)&zero_actions[i]);

        ui_style_outline(btn, C_S4, 1);
        lv_obj_center(ui_label(btn, &font_sans_20, C_TX, zero_actions[i].text));
    }

    lv_obj_t* row = ui_box(parent, 0, ROT_Y, UI_BODY_W, ROT_H);

    lv_obj_set_style_radius(row, UI_RADIUS, 0);
    ui_style_fill(row, C_S1);
    zero.rotation = ui_label(row, &font_sans_16, C_TX, "");
    lv_obj_align(zero.rotation, LV_ALIGN_LEFT_MID, 10, 0);

    lv_obj_t* clear = ui_button(
        row,
        UI_BODY_W - CLEAR_W,
        0,
        CLEAR_W,
        ROT_H,
        clear_clicked,
        NULL);

    ui_style_outline(clear, C_S4, 1);
    lv_obj_center(ui_label(clear, &font_sans_16, C_ACC, "Clear"));
    return parent;
}

void zero_page_update(const struct ui_view* v)
{
    const int32_t mdeg = v->machine.probe.rotation_mdeg;
    const uint32_t mag = (uint32_t)abs(mdeg);
    char note[NOTE_LEN];
    char rot[ROT_LEN];

    if (zero.shown && mdeg == zero.mdeg &&
        strcmp(zero.offset, v->machine.work_offset) == 0) {
        return;
    }
    zero.shown = true;
    zero.mdeg = mdeg;
    strncpy(zero.offset, v->machine.work_offset, sizeof(zero.offset) - 1);
    snprintf(
        note,
        sizeof(note),
        "%s at the current position",
        v->machine.work_offset[0] != '\0' ? v->machine.work_offset : "Zero");
    lv_label_set_text(zero.note, note);
    snprintf(
        rot,
        sizeof(rot),
        "Rot  %s%u.%03u deg",
        mdeg < 0 ? "-" : "",
        mag / 1000U,
        mag % 1000U);
    lv_label_set_text(zero.rotation, rot);
    lv_obj_set_style_text_color(zero.rotation, mdeg != 0 ? C_WARN : C_TX2, 0);
}
