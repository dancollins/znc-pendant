#include "panel.h"

#include "fonts/font_sans_14.h"
#include "fonts/font_sans_20.h"
#include "theme.h"
#include "widgets.h"

#define PAD 12
#define TITLE_Y 28
#define DETAIL_Y 64
#define BTN_H 56
#define INNER_W (UI_BODY_W - 2 * PAD)

enum panel_kind
{
    PANEL_NONE,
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
    struct request_msg request;
} panel;

static void button_clicked(lv_event_t* e)
{
    ARG_UNUSED(e);
    ui_send(&panel.request);
}

void panel_create(lv_obj_t* parent)
{
    panel.box = ui_box(parent, UI_BODY_X, UI_BODY_Y, UI_BODY_W, UI_BODY_H);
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
        UI_BODY_H - PAD - BTN_H,
        INNER_W,
        BTN_H,
        button_clicked,
        NULL);
    panel.button_text = ui_label(panel.button, &font_sans_20, C_WHITE, "");
    lv_obj_center(panel.button_text);

    lv_obj_set_hidden(panel.box, true);
}

static enum panel_kind kind_for(const struct machine_msg* m)
{
    if (!m->link || m->state == MACHINE_OFFLINE) {
        return PANEL_NONE;
    }
    if (m->state == MACHINE_HOLD) {
        return PANEL_PAUSED;
    }
    if (m->state == MACHINE_HOMING) {
        return PANEL_HOMING;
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

static const char* not_homed_detail(enum machine_state state)
{
    if (state == MACHINE_ALARM) {
        return "Turn the machine on first";
    }
    return "Hold the button to home";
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

bool panel_update(const struct ui_view* v, bool shown_on_page)
{
    const struct machine_msg* m = &v->machine;
    const enum panel_kind kind = shown_on_page ? kind_for(m) : PANEL_NONE;

    lv_obj_set_hidden(panel.box, kind == PANEL_NONE);
    switch (kind) {
        case PANEL_NOT_HOMED:
            lv_label_set_text(panel.title, "NOT HOMED");
            lv_label_set_text(panel.detail, not_homed_detail(m->state));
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
