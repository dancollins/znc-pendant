#include "top_bar.h"

#include <stdio.h>
#include <zephyr/kernel.h>
#include <zephyr/smf.h>

#include "fonts/font_sans_14.h"
#include "fonts/font_sans_16.h"
#include "fonts/font_sans_20.h"
#include "format.h"
#include "symbols/battery.h"
#include "theme.h"
#include "widgets.h"

#define MARGIN 6
#define BADGE_H 18
#define BADGE_PAD 6
#define TEXT_GAP 4
#define MESSAGE_MS 1500

enum bar_state
{
    BAR_NORMAL,
    BAR_MESSAGE,
};

static struct
{
    struct smf_ctx ctx;
    lv_obj_t* box;
    lv_obj_t* text;
    lv_obj_t* badge;
    lv_obj_t* badge_text;
    struct battery_symbol battery;
    struct ui_view view;
    const char* pending;
    enum ui_message_kind pending_kind;
    enum ui_message_kind kind;
    int64_t until;
} bar;

static const struct smf_state bar_states[];

static lv_color_t state_color(enum machine_state state)
{
    switch (state) {
        case MACHINE_IDLE:
            return C_TX;
        case MACHINE_JOG:
        case MACHINE_RUN:
            return C_OK;
        case MACHINE_HOLD:
        case MACHINE_PROBE:
        case MACHINE_MDI:
            return C_WARN;
        case MACHINE_ALARM:
            return C_ALARM;
        default:
            return C_TX3;
    }
}

static lv_color_t held_fill(enum machine_state state)
{
    switch (state) {
        case MACHINE_IDLE:
            return C_ACC_FILL;
        case MACHINE_OFFLINE:
            return C_S4;
        default:
            return state_color(state);
    }
}

static lv_color_t held_text(enum machine_state state)
{
    switch (state) {
        case MACHINE_IDLE:
            return C_WHITE;
        case MACHINE_OFFLINE:
            return C_TX3;
        default:
            return C_BG;
    }
}

static void set_text(const char* text, lv_color_t color)
{
    const int32_t badge_w =
        lv_obj_is_hidden(bar.badge) ? 0 : lv_obj_get_width(bar.badge) + MARGIN;
    const int32_t room = UI_W - 2 * (MARGIN + badge_w + TEXT_GAP);

    lv_label_set_text(bar.text, text);
    lv_obj_set_style_text_color(bar.text, color, 0);
    lv_obj_set_style_text_font(bar.text, &font_sans_20, 0);
    lv_obj_update_layout(bar.text);
    if (lv_obj_get_width(bar.text) > room) {
        lv_obj_set_style_text_font(bar.text, &font_sans_16, 0);
    }
    lv_obj_center(bar.text);
}

static void set_background(lv_color_t bg, bool rule)
{
    ui_style_fill(bar.box, bg);
    ui_style_outline(bar.box, C_S4, rule ? 1 : 0);
}

static void set_badge(uint16_t tool, bool on_colour)
{
    char text[8];

    lv_obj_set_hidden(bar.badge, tool == 0);
    if (tool == 0) {
        return;
    }
    snprintf(text, sizeof(text), "T%u", tool);
    lv_label_set_text(bar.badge_text, text);
    lv_obj_update_layout(bar.badge_text);
    lv_obj_set_width(
        bar.badge,
        lv_obj_get_width(bar.badge_text) + 2 * BADGE_PAD);
    lv_obj_align(bar.badge, LV_ALIGN_RIGHT_MID, -MARGIN, 0);
    lv_obj_center(bar.badge_text);
    ui_style_fill(bar.badge, on_colour ? C_BG : C_WARN_BG);
}

static void show_normal(void)
{
    const struct ui_view* v = &bar.view;

    set_badge(v->machine.tool, v->deadman);
    if (v->deadman) {
        set_background(held_fill(v->machine.state), false);
        set_text(
            format_state_name(v->machine.state),
            held_text(v->machine.state));
    } else {
        set_background(C_S1, true);
        set_text(
            format_state_name(v->machine.state),
            state_color(v->machine.state));
    }
    battery_set(&bar.battery, v->battery_pct);
}

static void normal_entry(void* obj)
{
    ARG_UNUSED(obj);
    show_normal();
}

static enum smf_state_result normal_run(void* obj)
{
    ARG_UNUSED(obj);
    if (bar.pending != NULL) {
        smf_set_state(SMF_CTX(&bar), &bar_states[BAR_MESSAGE]);
    }
    return SMF_EVENT_HANDLED;
}

static void message_entry(void* obj)
{
    const bool alarm = bar.pending_kind == UI_MESSAGE_ALARM;

    ARG_UNUSED(obj);
    set_badge(bar.view.machine.tool, true);
    set_background(alarm ? C_ALARM : C_WARN, false);
    set_text(bar.pending, C_BG);
    bar.kind = bar.pending_kind;
    bar.pending = NULL;
    bar.until = k_uptime_get() + MESSAGE_MS;
}

static enum smf_state_result message_run(void* obj)
{
    if (bar.pending != NULL) {
        message_entry(obj);
    } else if (
        k_uptime_get() >= bar.until ||
        (bar.kind == UI_MESSAGE_HOLD && bar.view.deadman)) {
        smf_set_state(SMF_CTX(&bar), &bar_states[BAR_NORMAL]);
    }
    return SMF_EVENT_HANDLED;
}

static const struct smf_state bar_states[] = {
    [BAR_NORMAL] = SMF_CREATE_STATE(normal_entry, normal_run, NULL, NULL, NULL),
    [BAR_MESSAGE] =
        SMF_CREATE_STATE(message_entry, message_run, NULL, NULL, NULL),
};

void top_bar_create(lv_obj_t* parent)
{
    bar.box = ui_box(parent, 0, 0, UI_W, UI_BAR_H);
    lv_obj_set_style_border_side(bar.box, LV_BORDER_SIDE_BOTTOM, 0);

    battery_create(
        &bar.battery,
        bar.box,
        MARGIN,
        (UI_BAR_H - BATTERY_SYMBOL_H) / 2);

    bar.badge = ui_box(bar.box, 0, 0, BADGE_H, BADGE_H);
    lv_obj_set_style_radius(bar.badge, 5, 0);
    bar.badge_text = ui_label(bar.badge, &font_sans_14, C_WARN, "");

    bar.text = ui_label(bar.box, &font_sans_20, C_TX, "");
    bar.view.battery_pct = BATTERY_NONE;
    smf_set_initial(SMF_CTX(&bar), &bar_states[BAR_NORMAL]);
}

void top_bar_update(const struct ui_view* v)
{
    bar.view = *v;
    if (smf_get_current_leaf_state(SMF_CTX(&bar)) == &bar_states[BAR_NORMAL]) {
        show_normal();
    } else {
        set_badge(v->machine.tool, true);
    }
}

void top_bar_message(const char* text, enum ui_message_kind kind)
{
    bar.pending = text;
    bar.pending_kind = kind;
}

void top_bar_step(void)
{
    smf_run_state(SMF_CTX(&bar));
}
