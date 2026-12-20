#include "ui.h"

#include <zephyr/kernel.h>

#include "input.h"
#include "ui_theme.h"
#include "wire.h"

#define RING 18
#define BARS 4
#define BAR_W 4
#define BAR_GAP 2
#define BATT_W 24
#define BATT_H 12
#define TOAST_H UI_STRIP_H
#define TOAST_MS 1500
#define BLOCKED_TOAST_MS 1000

static const char* const tab_names[UI_PAGE_COUNT] = {
    "Jog",
    "Probe",
    "Zero",
    "Setup",
};

static struct
{
    struct model model;
    uint32_t version;
    int64_t blocked_toast;
    uint16_t result_id;
    uint8_t result;
    lv_obj_t* batt;
    lv_obj_t* nub;
    enum ui_page page;
    lv_obj_t* ring;
    lv_obj_t* state;
    lv_obj_t* bars[BARS];
    lv_obj_t* batt_fill;
    lv_obj_t* pages[UI_PAGE_COUNT];
    lv_obj_t* tabs[UI_PAGE_COUNT];
    lv_obj_t* tab_labels[UI_PAGE_COUNT];
    lv_obj_t* toast;
    lv_obj_t* toast_label;
    uint32_t toast_until;
} ui;

static void check_result(const struct model* m);

static lv_color_t state_color(enum machine_state state)
{
    switch (state) {
        case MACHINE_IDLE:
            return C_TX;
        case MACHINE_JOG:
            return C_ACC;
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

static void create_bar(lv_obj_t* scr)
{
    lv_obj_t* bar = ui_box(scr, 0, 0, UI_W, UI_BAR_H);

    ui_style_fill(bar, C_S1);
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM, 0);
    ui_style_outline(bar, C_S4, 1);

    ui.ring = ui_box(bar, 8, (UI_BAR_H - RING) / 2, RING, RING);
    lv_obj_set_style_radius(ui.ring, LV_RADIUS_CIRCLE, 0);

    ui.state = ui_label(bar, &font_sans_20, C_TX, "");
    lv_obj_align(ui.state, LV_ALIGN_LEFT_MID, 8 + RING + 6, 0);

    const int32_t batt_x = UI_W - 8 - BATT_W - 3;
    const int32_t batt_y = (UI_BAR_H - BATT_H) / 2;
    lv_obj_t* batt = ui_box(bar, batt_x, batt_y, BATT_W, BATT_H);
    ui.batt = batt;
    lv_obj_set_style_radius(batt, 3, 0);
    ui_style_outline(batt, C_TX2, 2);
    lv_obj_t* nub = ui_box(bar, batt_x + BATT_W, batt_y + 3, 3, BATT_H - 6);
    lv_obj_set_style_radius(nub, 1, 0);
    ui_style_fill(nub, C_TX2);
    ui.nub = nub;
    ui.batt_fill = ui_box(batt, 1, 1, BATT_W - 6, BATT_H - 6);
    lv_obj_set_style_radius(ui.batt_fill, 1, 0);

    const int32_t bars_x = batt_x - 12 - BARS * (BAR_W + BAR_GAP);
    for (int i = 0; i < BARS; i++) {
        const int32_t h = 6 + i * 4;
        ui.bars[i] =
            ui_box(bar, bars_x + i * (BAR_W + BAR_GAP), 25 - h, BAR_W, h);
        lv_obj_set_style_radius(ui.bars[i], 1, 0);
    }
}

static void tab_clicked(lv_event_t* e)
{
    ui_show_page((enum ui_page)(uintptr_t)lv_event_get_user_data(e));
}

static void create_tabs(lv_obj_t* scr)
{
    const int32_t w =
        (UI_BODY_W - (UI_PAGE_COUNT - 1) * UI_GAP) / UI_PAGE_COUNT;

    for (int i = 0; i < UI_PAGE_COUNT; i++) {
        ui.tabs[i] = ui_button(
            scr,
            UI_BODY_X + i * (w + UI_GAP),
            UI_TAB_Y,
            w,
            UI_TAB_H,
            tab_clicked,
            (void*)(uintptr_t)i);
        ui.tab_labels[i] =
            ui_label(ui.tabs[i], &font_sans_16, C_TX3, tab_names[i]);
        lv_obj_center(ui.tab_labels[i]);
    }
}

static void toast_tick(lv_timer_t* timer)
{
    ARG_UNUSED(timer);
    if (ui.toast_until != 0 && lv_tick_elaps(ui.toast_until) < UINT32_MAX / 2) {
        ui.toast_until = 0;
        lv_obj_set_hidden(ui.toast, true);
    }
}

static void create_toast(lv_obj_t* scr)
{
    ui.toast = ui_box(scr, UI_BODY_X, UI_STRIP_Y, UI_BODY_W, TOAST_H);
    lv_obj_set_style_radius(ui.toast, UI_RADIUS, 0);
    ui_style_fill(ui.toast, C_WARN_BG);
    ui_style_outline(ui.toast, C_WARN, 1);
    ui.toast_label = ui_label(ui.toast, &font_sans_16, C_WARN, "");
    lv_obj_center(ui.toast_label);
    lv_obj_set_hidden(ui.toast, true);

    lv_timer_create(toast_tick, 100, NULL);
}

static void update_bar(const struct model* m)
{
    const lv_color_t color = state_color(m->state);

    lv_label_set_text(ui.state, model_state_name(m->state));
    lv_obj_set_style_text_color(ui.state, color, 0);

    if (m->deadman) {
        ui_style_fill(ui.ring, C_ACC);
        ui_style_outline(ui.ring, C_ACC, 2);
    } else {
        lv_obj_set_style_bg_opa(ui.ring, LV_OPA_TRANSP, 0);
        ui_style_outline(ui.ring, color, 2);
    }

    for (int i = 0; i < BARS; i++) {
        const bool on = m->link && i < m->signal_bars;

        ui_style_fill(ui.bars[i], on ? C_TX : C_S4);
    }

    const bool has_battery = m->battery_pct != MODEL_BATTERY_NONE;

    lv_obj_set_hidden(ui.batt, !has_battery);
    lv_obj_set_hidden(ui.nub, !has_battery);
    if (!has_battery) {
        return;
    }

    const int32_t full = BATT_W - 6;
    const int32_t w = full * m->battery_pct / 100;

    lv_obj_set_width(ui.batt_fill, w > 0 ? w : 1);
    ui_style_fill(ui.batt_fill, m->battery_pct > 20 ? C_OK : C_ALARM);
}

static void update_tabs(void)
{
    for (int i = 0; i < UI_PAGE_COUNT; i++) {
        const bool active = i == (int)ui.page;

        ui_style_outline(ui.tabs[i], C_ACC, active ? 2 : 0);
        lv_obj_set_style_text_color(
            ui.tab_labels[i],
            active ? C_ACC : C_TX3,
            0);
        if (active) {
            lv_obj_set_hidden(ui.pages[i], false);
        } else {
            lv_obj_set_hidden(ui.pages[i], true);
        }
    }
}

static lv_obj_t* page_box(lv_obj_t* scr)
{
    return ui_box(scr, UI_BODY_X, UI_BODY_Y, UI_BODY_W, UI_BODY_H);
}

void ui_init(void)
{
    lv_obj_t* scr = lv_screen_active();

    ui.version = model_version() - 1;
    ui.blocked_toast = -BLOCKED_TOAST_MS;
    lv_obj_set_scrollable(scr, false);
    ui_style_fill(scr, C_BG);

    create_bar(scr);
    ui.pages[UI_PAGE_JOG] = ui_jog_create(page_box(scr));
    ui.pages[UI_PAGE_PROBE] = ui_probe_create(page_box(scr));
    ui.pages[UI_PAGE_ZERO] = ui_zero_create(page_box(scr));
    ui.pages[UI_PAGE_SETUP] = ui_setup_create(page_box(scr));
    create_tabs(scr);
    create_toast(scr);

    ui_show_page(UI_PAGE_JOG);
    ui_update();
}

static void check_blocked(void)
{
    if (!input_take_blocked() || ui.page != UI_PAGE_JOG) {
        return;
    }
    if (k_uptime_get() - ui.blocked_toast > BLOCKED_TOAST_MS) {
        ui.blocked_toast = k_uptime_get();
        ui_toast("Hold dead-man to jog");
    }
}

void ui_update(void)
{
    const struct model* m = &ui.model;

    check_blocked();
    if (model_version() == ui.version) {
        return;
    }
    model_snapshot(&ui.model);
    ui.version = m->version;

    update_bar(m);
    check_result(m);
    ui_jog_update(m);
    ui_probe_update(m);
    ui_zero_update(m);
    ui_setup_update(m);
}

void ui_show_page(enum ui_page page)
{
    ui.page = page;
    model_set_jog_enabled(page == UI_PAGE_JOG);
    update_tabs();
}

enum ui_page ui_current_page(void)
{
    return ui.page;
}

void ui_toast(const char* text)
{
    lv_label_set_text(ui.toast_label, text);
    lv_obj_set_hidden(ui.toast, false);
    ui.toast_until = lv_tick_get() + TOAST_MS;
    if (ui.toast_until == 0) {
        ui.toast_until = 1;
    }
}

void ui_send(const struct cmd* cmd)
{
    if (!input_deadman_held()) {
        ui_toast("Hold dead-man to send");
        return;
    }
    model_request(cmd);
}

static void check_result(const struct model* m)
{
    if (m->result_id == ui.result_id && m->result == ui.result) {
        return;
    }
    ui.result_id = m->result_id;
    ui.result = m->result;
    if (m->result == WIRE_RESULT_REJECTED) {
        ui_toast("Host rejected the command");
    } else if (m->result == WIRE_RESULT_FAILED) {
        ui_toast("Command failed");
    }
}
