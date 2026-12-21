#include "ui.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/random/random.h>
#include <zephyr/smf.h>
#include <zephyr/sys/atomic.h>

#include "fonts/font_sans_16.h"
#include "input/input.h"
#include "pages/pages.h"
#include "panel.h"
#include "popup.h"
#include "strip.h"
#include "theme.h"
#include "top_bar.h"
#include "ui_internal.h"
#include "widgets.h"

LOG_MODULE_REGISTER(ui, LOG_LEVEL_INF);

#define LOOP_MS 5
#define BLOCKED_MESSAGE_MS 1000
#define REQUEST_PUB_TIMEOUT K_MSEC(5)
#define OBS_PRIORITY 3

static const char* const tab_names[UI_PAGE_COUNT] = {
    "Jog",
    "Probe",
    "Zero",
    "Setup",
};

static struct
{
    struct smf_ctx ctx;
    enum ui_page page;
    enum ui_page want;
    struct ui_view view;
    bool redraw;
    struct controls_msg controls;
    bool controls_dirty;
    uint16_t request_id;
    uint16_t seen_ack;
    enum request_result seen_result;
    int64_t blocked_message;
    int64_t limit_message;
    uint8_t seen_limits;
    int32_t last_detents;
    bool panel_shown;
    lv_obj_t* pages[UI_PAGE_COUNT];
    lv_obj_t* tabs[UI_PAGE_COUNT];
    lv_obj_t* tab_labels[UI_PAGE_COUNT];
} ui;

static atomic_t bus_changed = ATOMIC_INIT(1);

static void on_bus(const struct zbus_channel* chan)
{
    ARG_UNUSED(chan);
    atomic_set(&bus_changed, 1);
}

ZBUS_LISTENER_DEFINE(ui_bus_listener, on_bus);
ZBUS_CHAN_ADD_OBS(machine_chan, ui_bus_listener, OBS_PRIORITY);
ZBUS_CHAN_ADD_OBS(power_chan, ui_bus_listener, OBS_PRIORITY);

static const struct smf_state page_states[];

static void enter_page(enum ui_page page)
{
    ui.page = page;
    ui.want = page;
    for (int i = 0; i < UI_PAGE_COUNT; i++) {
        const bool active = i == (int)page;

        lv_obj_set_hidden(ui.pages[i], !active);
        ui_style_outline(ui.tabs[i], C_ACC, active ? 2 : 0);
        lv_obj_set_style_text_color(
            ui.tab_labels[i],
            active ? C_ACC : C_TX3,
            0);
    }
    ui.controls.jog_page = page == UI_PAGE_JOG && !ui.panel_shown;
    ui.controls_dirty = true;
    ui.redraw = true;
}

static void jog_entry(void* obj)
{
    ARG_UNUSED(obj);
    enter_page(UI_PAGE_JOG);
}

static void probe_entry(void* obj)
{
    ARG_UNUSED(obj);
    enter_page(UI_PAGE_PROBE);
}

static void zero_entry(void* obj)
{
    ARG_UNUSED(obj);
    enter_page(UI_PAGE_ZERO);
}

static void setup_entry(void* obj)
{
    ARG_UNUSED(obj);
    enter_page(UI_PAGE_SETUP);
}

static enum smf_state_result page_run(void* obj)
{
    ARG_UNUSED(obj);
    if (ui.want != ui.page) {
        smf_set_state(SMF_CTX(&ui), &page_states[ui.want]);
    }
    return SMF_EVENT_HANDLED;
}

static const struct smf_state page_states[] = {
    [UI_PAGE_JOG] = SMF_CREATE_STATE(jog_entry, page_run, NULL, NULL, NULL),
    [UI_PAGE_PROBE] = SMF_CREATE_STATE(probe_entry, page_run, NULL, NULL, NULL),
    [UI_PAGE_ZERO] = SMF_CREATE_STATE(zero_entry, page_run, NULL, NULL, NULL),
    [UI_PAGE_SETUP] = SMF_CREATE_STATE(setup_entry, page_run, NULL, NULL, NULL),
};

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

static lv_obj_t* page_box(lv_obj_t* scr)
{
    return ui_box(scr, UI_BODY_X, UI_BODY_Y, UI_BODY_W, UI_BODY_H);
}

static bool offline(void)
{
    return !ui.view.machine.link || ui.view.machine.state == MACHINE_OFFLINE;
}

static void check_limit(int32_t detents)
{
    static const char* const names[AXIS_COUNT][2] = {
        {"X- LIMIT", "X+ LIMIT"},
        {"Y- LIMIT", "Y+ LIMIT"},
        {"Z- LIMIT", "Z+ LIMIT"},
    };
    const enum axis axis = ui.view.axis;
    const bool up = detents > 0;
    const uint8_t bit = up ? BUS_LIMIT_MAX(axis) : BUS_LIMIT_MIN(axis);
    const bool reached = (bit & ~ui.seen_limits) != 0;

    if ((ui.view.machine.limits & bit) == 0 ||
        (!reached && k_uptime_get() - ui.limit_message < BLOCKED_MESSAGE_MS)) {
        return;
    }
    ui.limit_message = k_uptime_get();
    ui_message(names[axis][up], UI_MESSAGE_WARN);
}

static void check_result(void)
{
    const struct machine_msg* m = &ui.view.machine;

    if (m->ack_id == ui.seen_ack && m->result == ui.seen_result) {
        return;
    }
    ui.seen_ack = m->ack_id;
    ui.seen_result = m->result;
    if (m->ack_id == 0 || m->ack_id != ui.request_id) {
        return;
    }
    if (m->result == RESULT_REJECTED) {
        ui_message("REJECTED", UI_MESSAGE_ALARM);
    } else if (m->result == RESULT_FAILED) {
        ui_message("FAILED", UI_MESSAGE_ALARM);
    }
}

static void read_bus(void)
{
    struct power_msg power;

    if (atomic_set(&bus_changed, 0) == 0) {
        return;
    }
    zbus_chan_read(&machine_chan, &ui.view.machine, K_FOREVER);
    zbus_chan_read(&power_chan, &power, K_FOREVER);
    ui.view.battery_pct = power.battery_pct;
    check_result();
    if (ui.page == UI_PAGE_JOG && ui.view.deadman && ui.last_detents != 0) {
        check_limit(ui.last_detents);
    }
    ui.seen_limits = ui.view.machine.limits;
    ui.redraw = true;
}

static void read_input(void)
{
    const bool deadman = input_deadman_held();
    const int32_t detents = input_take_wheel();

    if (deadman != ui.view.deadman) {
        ui.view.deadman = deadman;
        ui.controls.deadman = deadman;
        ui.controls_dirty = true;
        ui.redraw = true;
    }
    if (detents != 0 && ui.page == UI_PAGE_JOG && !ui.panel_shown) {
        ui.controls.jog_count =
            (int32_t)((uint32_t)ui.controls.jog_count + (uint32_t)detents);
        ui.controls_dirty = true;
        ui.last_detents = detents;
        check_limit(detents);
    }
    if (input_take_blocked() && ui.page == UI_PAGE_JOG && !offline() &&
        !ui.panel_shown &&
        k_uptime_get() - ui.blocked_message > BLOCKED_MESSAGE_MS) {
        ui.blocked_message = k_uptime_get();
        ui_message("HOLD BUTTON", UI_MESSAGE_HOLD);
    }
}

static void publish_controls(void)
{
    if (ui.controls_dirty &&
        zbus_chan_pub(&controls_chan, &ui.controls, K_NO_WAIT) == 0) {
        ui.controls_dirty = false;
    }
}

static void update_panel(void)
{
    const bool panel = panel_update(&ui.view, ui.page != UI_PAGE_SETUP);
    const bool popup = popup_update(&ui.view);
    const bool shown = panel || popup;
    const bool jog_page = ui.page == UI_PAGE_JOG && !shown;

    ui.panel_shown = shown;
    if (ui.controls.jog_page != jog_page) {
        ui.controls.jog_page = jog_page;
        ui.controls_dirty = true;
    }
}

static void redraw(void)
{
    if (!ui.redraw) {
        return;
    }
    ui.redraw = false;
    top_bar_update(&ui.view);
    update_panel();
    strip_update(&ui.view, ui.page == UI_PAGE_JOG);
    jog_page_update(&ui.view);
    probe_page_update(&ui.view);
    setup_page_update(&ui.view);
}

void ui_init(void)
{
    lv_obj_t* scr = lv_screen_active();

    ui.view = (struct ui_view){
        .machine = {.state = MACHINE_OFFLINE},
        .battery_pct = BATTERY_NONE,
        .axis = AXIS_X,
        .step = 1,
    };
    ui.controls = (struct controls_msg){
        .axis = ui.view.axis,
        .step = ui.view.step,
    };
    ui.blocked_message = -BLOCKED_MESSAGE_MS;
    ui.limit_message = -BLOCKED_MESSAGE_MS;
    ui.redraw = true;

    lv_obj_set_scrollable(scr, false);
    ui_style_fill(scr, C_BG);
    top_bar_create(scr);
    ui.pages[UI_PAGE_JOG] = jog_page_create(page_box(scr));
    ui.pages[UI_PAGE_PROBE] = probe_page_create(page_box(scr));
    ui.pages[UI_PAGE_ZERO] = zero_page_create(page_box(scr));
    ui.pages[UI_PAGE_SETUP] = setup_page_create(page_box(scr));
    panel_create(scr);
    strip_create(scr);
    create_tabs(scr);
    popup_create(scr);

    smf_set_initial(SMF_CTX(&ui), &page_states[UI_PAGE_JOG]);
    ui_step();
}

void ui_step(void)
{
    read_input();
    smf_run_state(SMF_CTX(&ui));
    read_bus();
    publish_controls();
    redraw();
    top_bar_step();
}

void ui_run(void)
{
    while (true) {
        ui_step();
        lv_timer_handler();
        k_msleep(LOOP_MS);
    }
}

void ui_show_page(enum ui_page page)
{
    if (page < UI_PAGE_COUNT) {
        ui.want = page;
    }
}

void ui_select_axis(enum axis axis)
{
    if (axis >= AXIS_COUNT || axis == ui.view.axis) {
        return;
    }
    ui.view.axis = axis;
    ui.controls.axis = axis;
    ui.controls_dirty = true;
    ui.redraw = true;
}

void ui_select_step(uint8_t step)
{
    if (step >= JOG_STEP_COUNT || step == ui.view.step) {
        return;
    }
    ui.view.step = step;
    ui.controls.step = step;
    ui.controls_dirty = true;
    ui.redraw = true;
}

void ui_probe_select(int target)
{
    probe_page_select(target);
}

void ui_tap_popup(void)
{
    popup_dismiss();
    ui.redraw = true;
}

void ui_send(const struct request_msg* request)
{
    struct request_msg r = *request;

    if (offline()) {
        return;
    }
    if (!input_deadman_held()) {
        ui_message("HOLD BUTTON", UI_MESSAGE_HOLD);
        return;
    }
    if (ui.request_id == 0) {
        ui.request_id = sys_rand16_get();
    }
    ui.request_id = ui.request_id == UINT16_MAX ? 1 : ui.request_id + 1;
    r.id = ui.request_id;
    if (zbus_chan_pub(&request_chan, &r, REQUEST_PUB_TIMEOUT) != 0) {
        LOG_WRN("request %u not published", r.id);
        ui_message("BUSY", UI_MESSAGE_WARN);
    }
}

void ui_message(const char* text, enum ui_message_kind kind)
{
    top_bar_message(text, kind);
}
