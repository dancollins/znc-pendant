#include "panel.h"

#include <stdio.h>

#include "fonts/font_sans_14.h"
#include "fonts/font_sans_16.h"
#include "fonts/font_sans_20.h"
#include "theme.h"
#include "widgets.h"

#define PAD 12
#define TITLE_Y 40
#define DETAIL_Y 76
#define BTN_H 56
#define INNER_W (UI_BODY_W - 2 * PAD)
#define STEP_COUNT 2
#define UPDATE_LEN 96
#define STEP_W ((UI_BODY_W - UI_GAP) / STEP_COUNT)

enum panel_kind
{
    PANEL_NONE,
    PANEL_UPDATE,
    PANEL_POWER,
    PANEL_NOT_HOMED,
    PANEL_HOMING,
    PANEL_PAUSED,
};

static struct
{
    lv_obj_t* box;
    lv_obj_t* title;
    lv_obj_t* detail;
    lv_obj_t* button;
    lv_obj_t* button_text;
    lv_obj_t* steps;
    lv_obj_t* step_boxes[STEP_COUNT];
    lv_obj_t* step_labels[STEP_COUNT];
    struct request_msg request;
} panel;

static void button_clicked(lv_event_t* e)
{
    ARG_UNUSED(e);
    ui_send(&panel.request);
}

static void create_steps(lv_obj_t* parent)
{
    static const char* const names[STEP_COUNT] = {"1  Power on", "2  Home all"};

    panel.steps = ui_box(parent, UI_BODY_X, UI_TAB_Y, UI_BODY_W, UI_TAB_H);
    lv_obj_set_clickable(panel.steps, true);
    ui_style_fill(panel.steps, C_BG);
    for (int i = 0; i < STEP_COUNT; i++) {
        lv_obj_t* step =
            ui_box(panel.steps, i * (STEP_W + UI_GAP), 0, STEP_W, UI_TAB_H);

        lv_obj_set_style_radius(step, UI_RADIUS, 0);
        ui_style_fill(step, C_S2);
        panel.step_boxes[i] = step;
        panel.step_labels[i] = ui_label(step, &font_sans_16, C_TX3, names[i]);
        lv_obj_center(panel.step_labels[i]);
    }
    lv_obj_set_hidden(panel.steps, true);
}

void panel_create(lv_obj_t* parent)
{
    panel.box = ui_box(parent, UI_BODY_X, UI_BODY_Y, UI_BODY_W, UI_TALL_H);
    lv_obj_set_clickable(panel.box, true);
    lv_obj_set_style_radius(panel.box, UI_RADIUS, 0);
    ui_style_fill(panel.box, C_S1);
    ui_style_outline(panel.box, C_S4, 1);

    panel.title = ui_label(panel.box, &font_sans_20, C_WARN, "");
    lv_obj_align(panel.title, LV_ALIGN_TOP_MID, 0, TITLE_Y);

    panel.detail = ui_label(panel.box, &font_sans_14, C_TX2, "");
    lv_obj_set_width(panel.detail, INNER_W);
    lv_label_set_long_mode(panel.detail, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(panel.detail, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(panel.detail, LV_ALIGN_TOP_MID, 0, DETAIL_Y);

    panel.button = ui_button(
        panel.box,
        PAD,
        UI_TALL_H - PAD - BTN_H,
        INNER_W,
        BTN_H,
        button_clicked,
        NULL);
    panel.button_text = ui_label(panel.button, &font_sans_20, C_WHITE, "");
    lv_obj_center(panel.button_text);

    lv_obj_set_hidden(panel.box, true);
    create_steps(parent);
}

static bool powered_off(enum machine_state state)
{
    switch (state) {
        case MACHINE_ESTOP:
        case MACHINE_OFF:
        case MACHINE_ALARM:
            return true;
        default:
            return false;
    }
}

static enum panel_kind kind_for(const struct machine_msg* m)
{
    if (m->mismatch) {
        return PANEL_UPDATE;
    }
    if (!m->link || m->state == MACHINE_OFFLINE) {
        return PANEL_NONE;
    }
    if (m->state == MACHINE_HOLD) {
        return PANEL_PAUSED;
    }
    if (m->state == MACHINE_HOMING) {
        return PANEL_HOMING;
    }
    if (powered_off(m->state)) {
        return PANEL_POWER;
    }
    return m->homed ? PANEL_NONE : PANEL_NOT_HOMED;
}

static void show_button(const char* text, lv_color_t fill, lv_color_t color)
{
    lv_obj_set_hidden(panel.button, false);
    ui_style_fill(panel.button, fill);
    lv_label_set_text(panel.button_text, text);
    lv_obj_set_style_text_color(panel.button_text, color, 0);
}

static const char* paused_detail(const struct machine_msg* m)
{
    if (m->prompt[0] != '\0') {
        return m->prompt;
    }
    if (m->line_text[0] != '\0') {
        return m->line_text;
    }
    return "Resume when ready";
}

static void format_protocol(uint16_t protocol, char* out, size_t len)
{
    if (protocol == 0) {
        snprintf(out, len, "unknown");
    } else {
        snprintf(out, len, "%u", protocol);
    }
}

static const char* update_advice(uint16_t host)
{
    const uint16_t ours = PROTOCOL_VERSION;

    if (ours == 0 && host == 0) {
        return "Neither version is known";
    }
    if (ours == 0) {
        return "The pendant's version is unknown";
    }
    if (host == 0) {
        return "The host's version is unknown";
    }
    return ours < host ? "The pendant is older" : "The host is older";
}

static void show_update(uint16_t host_protocol)
{
    char ours[8];
    char host[8];
    char text[UPDATE_LEN];

    format_protocol(PROTOCOL_VERSION, ours, sizeof(ours));
    format_protocol(host_protocol, host, sizeof(host));
    snprintf(
        text,
        sizeof(text),
        "Pendant protocol: %s\nHost protocol: %s\n\n%s",
        ours,
        host,
        update_advice(host_protocol));
    lv_label_set_text(panel.title, "UPDATE NEEDED");
    lv_label_set_text(panel.detail, text);
    lv_obj_set_hidden(panel.button, true);
}

static void show_steps(enum panel_kind kind)
{
    const int current = kind == PANEL_POWER ? 0 : 1;

    lv_obj_set_hidden(
        panel.steps,
        kind == PANEL_PAUSED || kind == PANEL_UPDATE || kind == PANEL_NONE);
    for (int i = 0; i < STEP_COUNT; i++) {
        const bool now = i == current;
        const bool done = i < current;

        ui_style_outline(panel.step_boxes[i], C_ACC, now ? 2 : 0);
        lv_obj_set_style_text_color(
            panel.step_labels[i],
            done ? C_OK : (now ? C_TX : C_TX3),
            0);
    }
}

static bool shown_on(enum ui_page page, enum panel_kind kind)
{
    if (page == UI_PAGE_SETTINGS) {
        return false;
    }
    return page != UI_PAGE_PROGRAM || kind != PANEL_PAUSED;
}

bool panel_update(const struct ui_view* v, enum ui_page page)
{
    const struct machine_msg* m = &v->machine;
    enum panel_kind kind = kind_for(m);

    if (!shown_on(page, kind)) {
        kind = PANEL_NONE;
    }

    lv_obj_set_hidden(panel.box, kind == PANEL_NONE);
    show_steps(kind);
    switch (kind) {
        case PANEL_UPDATE:
            show_update(m->host_protocol);
            break;
        case PANEL_POWER:
            lv_label_set_text(
                panel.title,
                m->state == MACHINE_OFF ? "MACHINE OFF" : "E-STOP");
            lv_label_set_text(panel.detail, "Hold the button to power on");
            panel.request = (struct request_msg){.action = ACTION_POWER_ON};
            show_button("Power on", C_OK, C_BG);
            break;
        case PANEL_NOT_HOMED:
            lv_label_set_text(panel.title, "NOT HOMED");
            lv_label_set_text(panel.detail, "Hold the button to home");
            panel.request = (struct request_msg){.action = ACTION_HOME_ALL};
            show_button("Home all", C_ACC_FILL, C_WHITE);
            break;
        case PANEL_HOMING:
            lv_label_set_text(panel.title, "HOMING");
            lv_label_set_text(panel.detail, "Wait for every axis to home");
            lv_obj_set_hidden(panel.button, true);
            break;
        case PANEL_PAUSED:
            lv_label_set_text(panel.title, "PAUSED");
            lv_label_set_text(panel.detail, paused_detail(m));
            panel.request = (struct request_msg){.action = ACTION_RESUME};
            show_button("Resume", C_OK, C_BG);
            break;
        default:
            break;
    }
    return kind != PANEL_NONE;
}
