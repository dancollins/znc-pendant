#include <stdio.h>

#include "pages.h"
#include "ui/fonts/font_sans_14.h"
#include "ui/fonts/font_sans_16.h"
#include "ui/fonts/font_sans_20.h"
#include "ui/theme.h"
#include "ui/ui.h"
#include "ui/widgets.h"

#define INFO_H 64
#define INFO_PAD 10
#define ROW_Y (INFO_H + UI_GAP)
#define ROW_H ((UI_BODY_H - ROW_Y - UI_GAP) / 2)
#define STOP_Y (ROW_Y + ROW_H + UI_GAP)
#define HALF_W ((UI_BODY_W - UI_GAP) / 2)
#define TEXT_LEN 48

static struct
{
    lv_obj_t* file;
    lv_obj_t* detail;
    lv_obj_t* start;
    lv_obj_t* start_text;
    lv_obj_t* hold;
    lv_obj_t* hold_text;
    lv_obj_t* stop;
    lv_obj_t* stop_text;
    enum machine_state state;
    bool loaded;
} program;

static void start_clicked(lv_event_t* e)
{
    ARG_UNUSED(e);
    if (program.state == MACHINE_HOLD) {
        ui_send(&(struct request_msg){.action = ACTION_RESUME});
    } else if (program.state == MACHINE_RUN) {
        ui_message("PROGRAM RUNNING", UI_MESSAGE_WARN);
    } else if (!program.loaded) {
        ui_message("NO PROGRAM", UI_MESSAGE_WARN);
    } else {
        ui_send(&(struct request_msg){.action = ACTION_START});
    }
}

static void hold_clicked(lv_event_t* e)
{
    ARG_UNUSED(e);
    ui_send_any(&(struct request_msg){.action = ACTION_HOLD});
}

static void stop_clicked(lv_event_t* e)
{
    ARG_UNUSED(e);
    ui_send_any(&(struct request_msg){.action = ACTION_STOP});
}

static lv_obj_t* add_button(
    lv_obj_t* parent,
    int32_t x,
    int32_t y,
    int32_t w,
    lv_event_cb_t cb,
    const char* name,
    lv_obj_t** text)
{
    lv_obj_t* btn = ui_button(parent, x, y, w, ROW_H, cb, NULL);

    *text = ui_label(btn, &font_sans_20, C_TX, name);
    lv_obj_center(*text);
    return btn;
}

static lv_obj_t* add_line(
    lv_obj_t* parent, const lv_font_t* font, lv_color_t color, lv_align_t align)
{
    lv_obj_t* line = ui_label(parent, font, color, "");

    lv_obj_set_width(line, UI_BODY_W - 2 * INFO_PAD);
    lv_label_set_long_mode(line, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(
        line,
        align,
        INFO_PAD,
        align == LV_ALIGN_TOP_LEFT ? INFO_PAD : -INFO_PAD);
    return line;
}

lv_obj_t* program_page_create(lv_obj_t* parent)
{
    lv_obj_t* info = ui_box(parent, 0, 0, UI_BODY_W, INFO_H);

    lv_obj_set_style_radius(info, UI_RADIUS, 0);
    ui_style_fill(info, C_S1);
    ui_style_outline(info, C_S4, 1);
    program.file = add_line(info, &font_sans_16, C_TX, LV_ALIGN_TOP_LEFT);
    program.detail = add_line(info, &font_sans_14, C_TX2, LV_ALIGN_BOTTOM_LEFT);

    program.start = add_button(
        parent,
        0,
        ROW_Y,
        HALF_W,
        start_clicked,
        "Start",
        &program.start_text);
    program.hold = add_button(
        parent,
        HALF_W + UI_GAP,
        ROW_Y,
        HALF_W,
        hold_clicked,
        "Hold",
        &program.hold_text);
    program.stop = add_button(
        parent,
        0,
        STOP_Y,
        UI_BODY_W,
        stop_clicked,
        "Stop",
        &program.stop_text);
    return parent;
}

static void show_detail(const struct machine_msg* m)
{
    char text[TEXT_LEN];

    if (m->spindle_wait) {
        snprintf(text, sizeof(text), "Press Stop to cancel");
    } else if (m->state == MACHINE_HOLD && m->prompt[0] != '\0') {
        snprintf(text, sizeof(text), "%s", m->prompt);
    } else if (m->line != 0) {
        snprintf(text, sizeof(text), "Line %u of %u", m->line, m->lines);
    } else if (program.loaded) {
        snprintf(text, sizeof(text), "%u lines", m->lines);
    } else {
        text[0] = '\0';
    }
    lv_label_set_text(program.detail, text);
    lv_obj_set_style_text_color(
        program.detail,
        m->spindle_wait ? C_WARN : C_TX2,
        0);
}

static void style(
    lv_obj_t* btn, lv_obj_t* text, bool ready, lv_color_t fill, lv_color_t ink)
{
    ui_style_fill(btn, ready ? fill : C_S2);
    lv_obj_set_style_text_color(text, ready ? ink : C_TX3, 0);
}

void program_page_update(const struct ui_view* v)
{
    const struct machine_msg* m = &v->machine;
    const bool held = m->state == MACHINE_HOLD;
    const bool moving = m->state == MACHINE_RUN || m->state == MACHINE_MDI ||
                        m->state == MACHINE_PROBE;
    const bool ready = m->state == MACHINE_IDLE && m->file[0] != '\0';

    program.state = m->state;
    program.loaded = m->file[0] != '\0';
    lv_label_set_text(
        program.file,
        program.loaded ? m->file : "No program loaded");
    show_detail(m);
    lv_label_set_text(program.start_text, held ? "Resume" : "Start");
    style(program.start, program.start_text, ready || held, C_OK, C_BG);
    style(program.hold, program.hold_text, moving, C_WARN_BG, C_WARN);
    style(program.stop, program.stop_text, true, C_ALARM_BG, C_ALARM);
}
