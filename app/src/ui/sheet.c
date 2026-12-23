#include "sheet.h"

#include <stdio.h>

#include "fonts/font_sans_16.h"
#include "fonts/font_sans_20.h"
#include "format.h"
#include "theme.h"
#include "widgets.h"

#define PAD 12
#define ROW_Y 10
#define ROW_H 24
#define BTN_H 48
#define INNER_W (UI_BODY_W - 2 * PAD)
#define HALF_W ((INNER_W - UI_GAP) / 2)
#define ROT_LEN 20

enum sheet_row
{
    ROW_POWER,
    ROW_HOMED,
    ROW_LINK,
    ROW_ROTATION,
    ROW_COUNT,
};

static struct
{
    lv_obj_t* box;
    lv_obj_t* values[ROW_COUNT];
    lv_obj_t* power;
    lv_obj_t* power_text;
    lv_obj_t* home;
    lv_obj_t* home_text;
    lv_obj_t* clear;
    lv_obj_t* clear_text;
    bool rotated;
    struct request_msg power_request;
} sheet;

static void power_clicked(lv_event_t* e)
{
    ARG_UNUSED(e);
    ui_send(&sheet.power_request);
}

static void home_clicked(lv_event_t* e)
{
    ARG_UNUSED(e);
    ui_send(&(struct request_msg){.action = ACTION_HOME_ALL});
}

static void clear_clicked(lv_event_t* e)
{
    ARG_UNUSED(e);
    if (sheet.rotated) {
        ui_send(&(struct request_msg){.action = ACTION_CLEAR_ROTATION});
    }
}

static lv_obj_t* add_button(lv_event_cb_t cb, int32_t y, lv_obj_t** text)
{
    lv_obj_t* btn = ui_button(sheet.box, PAD, y, INNER_W, BTN_H, cb, NULL);

    *text = ui_label(btn, &font_sans_20, C_TX, "");
    lv_obj_center(*text);
    return btn;
}

void sheet_create(lv_obj_t* parent)
{
    static const char* const titles[ROW_COUNT] = {
        "Power",
        "Homed",
        "Link",
        "Rotation",
    };

    sheet.box = ui_box(parent, UI_BODY_X, UI_BODY_Y, UI_BODY_W, UI_TALL_H);
    lv_obj_set_clickable(sheet.box, true);
    lv_obj_set_style_radius(sheet.box, UI_RADIUS, 0);
    ui_style_fill(sheet.box, C_S1);
    ui_style_outline(sheet.box, C_ACC, 2);

    for (int i = 0; i < ROW_COUNT; i++) {
        lv_obj_t* name = ui_label(sheet.box, &font_sans_16, C_TX, titles[i]);

        lv_obj_set_pos(name, PAD, ROW_Y + i * ROW_H);
        sheet.values[i] = ui_label(sheet.box, &font_sans_16, C_TX2, "");
        lv_obj_align(
            sheet.values[i],
            LV_ALIGN_TOP_RIGHT,
            -PAD,
            ROW_Y + i * ROW_H);
    }

    sheet.home =
        add_button(home_clicked, UI_TALL_H - PAD - BTN_H, &sheet.home_text);
    sheet.power = add_button(
        power_clicked,
        UI_TALL_H - PAD - 2 * BTN_H - UI_GAP,
        &sheet.power_text);
    lv_label_set_text(sheet.home_text, "Home all");
    lv_obj_set_width(sheet.home, HALF_W);
    lv_obj_set_style_text_font(sheet.home_text, &font_sans_16, 0);

    sheet.clear =
        add_button(clear_clicked, UI_TALL_H - PAD - BTN_H, &sheet.clear_text);
    lv_obj_set_width(sheet.clear, HALF_W);
    lv_obj_set_x(sheet.clear, PAD + HALF_W + UI_GAP);
    lv_obj_set_style_text_font(sheet.clear_text, &font_sans_16, 0);
    lv_obj_set_style_text_align(sheet.clear_text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(sheet.clear_text, -2, 0);
    lv_label_set_text(sheet.clear_text, "Clear\nrotation");

    lv_obj_set_hidden(sheet.box, true);
}

void sheet_show(bool shown)
{
    lv_obj_set_hidden(sheet.box, !shown);
}

bool sheet_shown(void)
{
    return !lv_obj_is_hidden(sheet.box);
}

static bool powered(enum machine_state state)
{
    switch (state) {
        case MACHINE_ESTOP:
        case MACHINE_OFF:
        case MACHINE_ALARM:
        case MACHINE_OFFLINE:
            return false;
        default:
            return true;
    }
}

static void set_value(enum sheet_row row, const char* text, lv_color_t color)
{
    lv_label_set_text(sheet.values[row], text);
    lv_obj_set_style_text_color(sheet.values[row], color, 0);
}

static const char* power_text(enum machine_state state)
{
    if (state == MACHINE_OFFLINE) {
        return "Unknown";
    }
    if (state == MACHINE_ESTOP || state == MACHINE_ALARM) {
        return "E-stop";
    }
    return state == MACHINE_OFF ? "Off" : "On";
}

static void update_rotation(int32_t mdeg, bool on)
{
    char angle[ROT_LEN];
    char text[ROT_LEN + 4];

    sheet.rotated = mdeg != 0;
    format_um(mdeg, angle, sizeof(angle));
    snprintf(text, sizeof(text), "%s deg", angle);
    set_value(
        ROW_ROTATION,
        sheet.rotated ? text : "None",
        sheet.rotated ? C_WARN : C_TX2);

    const bool ready = sheet.rotated && on;

    ui_style_fill(sheet.clear, ready ? C_WARN_BG : C_S2);
    lv_obj_set_style_text_color(sheet.clear_text, ready ? C_WARN : C_TX3, 0);
}

void sheet_update(const struct ui_view* v)
{
    const struct machine_msg* m = &v->machine;
    const bool on = powered(m->state);

    set_value(ROW_POWER, power_text(m->state), on ? C_OK : C_WARN);
    set_value(ROW_HOMED, m->homed ? "Yes" : "No", m->homed ? C_OK : C_WARN);
    set_value(
        ROW_LINK,
        m->link ? "Connected" : "Not connected",
        m->link ? C_OK : C_TX3);

    update_rotation(m->probe.rotation_mdeg, on);

    if (on) {
        sheet.power_request = (struct request_msg){.action = ACTION_POWER_OFF};
        lv_label_set_text(sheet.power_text, "Power off");
        ui_style_fill(sheet.power, C_ALARM_BG);
        lv_obj_set_style_text_color(sheet.power_text, C_ALARM, 0);
    } else {
        sheet.power_request = (struct request_msg){.action = ACTION_POWER_ON};
        lv_label_set_text(sheet.power_text, "Power on");
        ui_style_fill(sheet.power, C_OK);
        lv_obj_set_style_text_color(sheet.power_text, C_BG, 0);
    }
    ui_style_fill(sheet.home, on ? C_ACC_FILL : C_S2);
    lv_obj_set_style_text_color(sheet.home_text, on ? C_WHITE : C_TX3, 0);
}
