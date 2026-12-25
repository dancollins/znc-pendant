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
#define BADGE_GAP 4
#define MESSAGE_MS 1500
#define WCS_LEN (BUS_TEXT_LEN + 1)

enum bar_state
{
    BAR_NORMAL,
    BAR_MESSAGE,
};

struct badge
{
    lv_obj_t* box;
    lv_obj_t* text;
};

static struct
{
    struct smf_ctx ctx;
    lv_obj_t* box;
    lv_obj_t* text;
    struct badge tool;
    struct badge wcs;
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
        case MACHINE_HOMING:
        case MACHINE_OFF:
            return C_WARN;
        case MACHINE_ALARM:
        case MACHINE_ESTOP:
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

static int32_t right_width(void)
{
    int32_t w = 0;

    if (!lv_obj_is_hidden(bar.tool.box)) {
        w += lv_obj_get_width(bar.tool.box) + BADGE_GAP;
    }
    if (!lv_obj_is_hidden(bar.wcs.box)) {
        w += lv_obj_get_width(bar.wcs.box) + BADGE_GAP;
    }
    return w;
}

static int32_t left_width(void)
{
    return lv_obj_is_hidden(bar.battery.body) ? 0 : BATTERY_SYMBOL_W;
}

static bool try_font(const lv_font_t* font, int32_t room)
{
    lv_obj_set_style_text_font(bar.text, font, 0);
    lv_obj_update_layout(bar.text);
    return lv_obj_get_width(bar.text) <= room;
}

static void set_text(const char* text, lv_color_t color)
{
    static const lv_font_t* const fonts[] = {
        &font_sans_20,
        &font_sans_16,
        &font_sans_14,
    };
    const int32_t left = MARGIN + left_width() + TEXT_GAP;
    const int32_t right = MARGIN + right_width() + TEXT_GAP;

    lv_label_set_text(bar.text, text);
    lv_obj_set_style_text_color(bar.text, color, 0);
    for (size_t i = 0; i < ARRAY_SIZE(fonts); i++) {
        if (try_font(fonts[i], UI_W - left - right)) {
            break;
        }
    }
    lv_obj_align(
        bar.text,
        LV_ALIGN_LEFT_MID,
        left + (UI_W - left - right - lv_obj_get_width(bar.text)) / 2,
        0);
}

static void set_background(lv_color_t bg, bool rule)
{
    ui_style_fill(bar.box, bg);
    ui_style_outline(bar.box, C_S4, rule ? 1 : 0);
}

static void set_badge(
    struct badge* b,
    const char* text,
    int32_t right,
    lv_color_t fill,
    lv_color_t ink)
{
    lv_obj_set_hidden(b->box, text[0] == '\0');
    if (text[0] == '\0') {
        return;
    }
    lv_label_set_text(b->text, text);
    lv_obj_set_style_text_color(b->text, ink, 0);
    lv_obj_update_layout(b->text);
    lv_obj_set_width(b->box, lv_obj_get_width(b->text) + 2 * BADGE_PAD);
    lv_obj_align(b->box, LV_ALIGN_RIGHT_MID, -right, 0);
    lv_obj_center(b->text);
    ui_style_fill(b->box, fill);
}

static void set_wcs_badge(int32_t right, bool on_colour)
{
    const struct machine_msg* m = &bar.view.machine;
    const bool rotated = m->probe.rotation_mdeg != 0;
    char text[WCS_LEN] = "";

    if (m->work_offset[0] != '\0') {
        snprintf(
            text,
            sizeof(text),
            "%s%s",
            m->work_offset,
            rotated ? "R" : "");
    }
    set_badge(
        &bar.wcs,
        text,
        right,
        on_colour ? C_BG : C_S4,
        rotated ? C_WARN : C_TX);
}

static void set_badges(bool on_colour, bool show_wcs)
{
    const struct machine_msg* m = &bar.view.machine;
    char tool[8] = "";
    int32_t right = MARGIN;

    if (m->tool != 0) {
        snprintf(tool, sizeof(tool), "T%u", m->tool);
    }
    set_badge(&bar.tool, tool, right, on_colour ? C_BG : C_WARN_BG, C_WARN);
    if (!lv_obj_is_hidden(bar.tool.box)) {
        right += lv_obj_get_width(bar.tool.box) + BADGE_GAP;
    }
    if (show_wcs) {
        set_wcs_badge(right, on_colour);
    } else {
        lv_obj_set_hidden(bar.wcs.box, true);
    }
}

static void show_normal(void)
{
    const struct ui_view* v = &bar.view;

    battery_set(&bar.battery, v->battery_pct);
    set_badges(v->deadman, true);
    if (v->machine.spindle_wait) {
        set_background(v->deadman ? C_WARN : C_S1, !v->deadman);
        set_text("WAIT SPINDLE", v->deadman ? C_BG : C_WARN);
    } else if (v->deadman) {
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
    set_badges(true, false);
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

static void create_badge(struct badge* b)
{
    b->box = ui_box(bar.box, 0, 0, BADGE_H, BADGE_H);
    lv_obj_set_style_radius(b->box, 5, 0);
    b->text = ui_label(b->box, &font_sans_14, C_TX, "");
    lv_obj_set_hidden(b->box, true);
}

void top_bar_create(lv_obj_t* parent, lv_event_cb_t on_state)
{
    bar.box = ui_box(parent, 0, 0, UI_W, UI_BAR_H);
    lv_obj_set_style_border_side(bar.box, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_clickable(bar.box, true);
    lv_obj_add_event_cb(bar.box, on_state, LV_EVENT_CLICKED, NULL);

    battery_create(
        &bar.battery,
        bar.box,
        MARGIN,
        (UI_BAR_H - BATTERY_SYMBOL_H) / 2);

    create_badge(&bar.wcs);
    create_badge(&bar.tool);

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
        set_badges(true, false);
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
