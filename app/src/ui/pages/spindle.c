#include <stdio.h>

#include "pages.h"
#include "ui/fonts/font_mono_28.h"
#include "ui/fonts/font_sans_14.h"
#include "ui/fonts/font_sans_16.h"
#include "ui/theme.h"
#include "ui/ui.h"
#include "ui/widgets.h"

#define SPEED_H 92
#define RANGE_Y (SPEED_H + UI_GAP)
#define RANGE_H 20
#define DIR_Y (RANGE_Y + RANGE_H + UI_GAP)
#define DIR_H (UI_BODY_H - DIR_Y)
#define DIR_W ((UI_BODY_W - 2 * UI_GAP) / 3)
#define VALUE_Y -10
#define HINT_Y -10
#define TEXT_LEN 24

static const enum spindle_dir dirs[3] = {SPINDLE_CCW, SPINDLE_OFF, SPINDLE_CW};
static const char* const dir_names[3] = {"CCW", "Off", "CW"};

static struct
{
    lv_obj_t* speed;
    lv_obj_t* value;
    lv_obj_t* hint;
    lv_obj_t* range[3];
    lv_obj_t* buttons[3];
    lv_obj_t* labels[3];
    bool program;
    uint16_t tool;
} spindle;

static void speed_clicked(lv_event_t* e)
{
    ARG_UNUSED(e);
    ui_spindle_edit(true);
}

static void away_clicked(lv_event_t* e)
{
    ARG_UNUSED(e);
    ui_spindle_edit(false);
}

static void dir_clicked(lv_event_t* e)
{
    const enum spindle_dir dir =
        (enum spindle_dir)(uintptr_t)lv_event_get_user_data(e);

    ui_spindle_edit(false);
    if (spindle.program) {
        ui_message("PROGRAM RUNNING", UI_MESSAGE_WARN);
        return;
    }
    if (dir != SPINDLE_OFF && spindle.tool == WIRE_PROBE_TOOL) {
        ui_message("PROBE LOADED", UI_MESSAGE_WARN);
        return;
    }
    ui_send(&(struct request_msg){.action = ACTION_SPINDLE, .dir = dir});
}

static void format_rpm(uint16_t rpm, char* buf, size_t len)
{
    if (rpm >= 1000) {
        snprintf(buf, len, "%u,%03u", rpm / 1000U, rpm % 1000U);
    } else {
        snprintf(buf, len, "%u", rpm);
    }
}

lv_obj_t* spindle_page_create(lv_obj_t* parent)
{
    static const lv_align_t aligns[3] = {
        LV_ALIGN_LEFT_MID,
        LV_ALIGN_CENTER,
        LV_ALIGN_RIGHT_MID,
    };
    lv_obj_t* range = ui_box(parent, 0, RANGE_Y, UI_BODY_W, RANGE_H);

    lv_obj_set_clickable(parent, true);
    lv_obj_add_event_cb(parent, away_clicked, LV_EVENT_CLICKED, NULL);

    spindle.speed =
        ui_button(parent, 0, 0, UI_BODY_W, SPEED_H, speed_clicked, NULL);
    spindle.value = ui_label(spindle.speed, &font_mono_28, C_TX, "");
    lv_obj_align(spindle.value, LV_ALIGN_CENTER, 0, VALUE_Y);
    spindle.hint = ui_label(spindle.speed, &font_sans_14, C_TX2, "");
    lv_obj_align(spindle.hint, LV_ALIGN_BOTTOM_MID, 0, HINT_Y);

    for (int i = 0; i < 3; i++) {
        spindle.range[i] = ui_label(range, &font_sans_14, C_TX3, "");
        lv_obj_align(
            spindle.range[i],
            aligns[i],
            i == 0 ? 2 : (i == 2 ? -2 : 0),
            0);

        spindle.buttons[i] = ui_button(
            parent,
            i * (DIR_W + UI_GAP),
            DIR_Y,
            DIR_W,
            DIR_H,
            dir_clicked,
            (void*)(uintptr_t)dirs[i]);
        spindle.labels[i] =
            ui_label(spindle.buttons[i], &font_sans_16, C_TX, dir_names[i]);
        lv_obj_center(spindle.labels[i]);
    }
    return parent;
}

static const char* hint_for(const struct ui_view* v, bool live)
{
    const struct machine_msg* m = &v->machine;

    if (v->spindle_editing) {
        if (!live) {
            return "Turn the wheel, tap away to set";
        }
        if (!v->deadman) {
            return "Hold the button to change";
        }
        return "Changes apply as you turn";
    }
    if (spindle.program) {
        return "Override: tap to change";
    }
    if (m->spindle_dir == SPINDLE_CW) {
        return "Running CW";
    }
    if (m->spindle_dir == SPINDLE_CCW) {
        return "Running CCW";
    }
    return "Tap to set the speed";
}

static void show_range(const struct ui_view* v)
{
    const struct spindle_settings* s = &v->machine.spindle;
    char lo[TEXT_LEN];
    char hi[TEXT_LEN];

    if (spindle.program) {
        snprintf(lo, sizeof(lo), "%u%%", s->min_override);
        snprintf(hi, sizeof(hi), "%u%%", s->max_override);
        lv_label_set_text(spindle.range[1], "1% per click");
    } else {
        format_rpm(s->min_rpm, lo, sizeof(lo));
        format_rpm(s->max_rpm, hi, sizeof(hi));
        lv_label_set_text(spindle.range[1], "100 per click");
    }
    lv_label_set_text(spindle.range[0], lo);
    lv_label_set_text(spindle.range[2], hi);
}

static void show_value(const struct ui_view* v, bool running)
{
    const struct machine_msg* m = &v->machine;
    char text[TEXT_LEN];

    if (spindle.program) {
        snprintf(
            text,
            sizeof(text),
            "%u%%",
            v->spindle_editing ? v->spindle_override : m->spindle_override);
    } else {
        format_rpm(
            running && !v->spindle_editing ? m->spindle_rpm : v->spindle_rpm,
            text,
            sizeof(text));
    }
    lv_label_set_text(spindle.value, text);
    lv_obj_set_style_text_color(spindle.value, running ? C_OK : C_TX, 0);
}

void spindle_page_update(const struct ui_view* v)
{
    const struct machine_msg* m = &v->machine;
    const bool running = m->spindle_dir != SPINDLE_OFF;

    spindle.program = ui_program_running(m);
    spindle.tool = m->tool;
    show_value(v, running);
    show_range(v);
    lv_label_set_text(spindle.hint, hint_for(v, spindle.program || running));
    ui_style_fill(spindle.speed, v->spindle_editing ? C_ACC_BG : C_S2);
    ui_style_outline(
        spindle.speed,
        v->spindle_editing ? C_ACC : C_S4,
        v->spindle_editing ? 2 : 1);

    for (int i = 0; i < 3; i++) {
        const bool on = running && dirs[i] == m->spindle_dir;
        lv_color_t ink = on ? C_OK : C_TX;

        if (spindle.program) {
            ink = C_TX3;
        }
        ui_style_fill(spindle.buttons[i], on ? C_OK_BG : C_S2);
        ui_style_outline(spindle.buttons[i], on ? C_OK : C_S4, 1);
        lv_obj_set_style_text_color(spindle.labels[i], ink, 0);
    }
}
