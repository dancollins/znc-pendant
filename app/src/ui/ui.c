#include "ui.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/random/random.h>
#include <zephyr/smf.h>
#include <zephyr/sys/atomic.h>

#include "fonts/font_sans_14.h"
#include "fonts/font_sans_16.h"
#include "input/input.h"
#include "pages/pages.h"
#include "panel.h"
#include "popup.h"
#include "sheet.h"
#include "sleep.h"
#include "strip.h"
#include "symbols/icons.h"
#include "theme.h"
#include "top_bar.h"
#include "ui_internal.h"
#include "widgets.h"

LOG_MODULE_REGISTER(ui, LOG_LEVEL_INF);

#define LOOP_MS 5
#define BLOCKED_MESSAGE_MS 1000
#define REQUEST_PUB_TIMEOUT K_MSEC(5)
#define OBS_PRIORITY 3
#define TAB_COUNT 3
#define TAB_MORE 2
#define TAB_NONE -1
#define RPM_STEP 100
#define DETENTS_PER_RPM_STEP 1
#define DEFAULT_OVERRIDE 100
#define TAB_PROBE 1
#define EDIT_WINDOW_MS 150
#define EDIT_FAST 5
#define EDIT_FASTER 12
#define EDIT_FASTEST 24
#define BACK_GAP 2

static const char* const tab_names[TAB_COUNT] = {"Jog", "Probe", ""};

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
    int32_t rpm_detents;
    bool sheet_wanted;
    lv_obj_t* pages[UI_PAGE_COUNT];
    lv_obj_t* tabs[TAB_COUNT];
    lv_obj_t* tab_labels[TAB_COUNT];
    lv_obj_t* more_icon;
    lv_obj_t* back_icon;
    enum ui_page last_probe;
    enum probe_kind probe_kind;
    int64_t edit_window;
    int32_t edit_count;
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

static int tab_for(enum ui_page page)
{
    switch (page) {
        case UI_PAGE_JOG:
            return 0;
        case UI_PAGE_PROBE_GRID:
        case UI_PAGE_PROBE_OP:
        case UI_PAGE_PROBE_SETUP:
        case UI_PAGE_ZERO:
            return TAB_PROBE;
        case UI_PAGE_MENU:
        case UI_PAGE_PROGRAM:
        case UI_PAGE_SPINDLE:
        case UI_PAGE_SETTINGS:
            return TAB_MORE;
        default:
            return TAB_NONE;
    }
}

static const char* more_name(enum ui_page page)
{
    switch (page) {
        case UI_PAGE_PROGRAM:
            return "Program";
        case UI_PAGE_SPINDLE:
            return "Spindle";
        case UI_PAGE_SETTINGS:
            return "Settings";
        default:
            return "";
    }
}

static bool probe_sub_page(enum ui_page page)
{
    switch (page) {
        case UI_PAGE_PROBE_OP:
        case UI_PAGE_PROBE_SETUP:
        case UI_PAGE_ZERO:
            return true;
        default:
            return false;
    }
}

static const char* probe_tab_name(void)
{
    switch (ui.page) {
        case UI_PAGE_PROBE_OP:
            return probe_kind_name(ui.probe_kind);
        case UI_PAGE_PROBE_SETUP:
            return "Setup";
        case UI_PAGE_ZERO:
            return "Zero";
        default:
            return "Probe";
    }
}

static void show_tabs(void)
{
    const int active = tab_for(ui.page);

    for (int i = 0; i < TAB_COUNT; i++) {
        const bool on = i == active;

        ui_style_outline(ui.tabs[i], C_ACC, on ? 2 : 0);
        lv_obj_set_style_text_color(ui.tab_labels[i], on ? C_ACC : C_TX3, 0);
    }
    const char* name = more_name(ui.page);
    const bool back = probe_sub_page(ui.page);

    lv_label_set_text(ui.tab_labels[TAB_PROBE], probe_tab_name());
    lv_obj_set_style_text_font(
        ui.tab_labels[TAB_PROBE],
        back ? &font_sans_14 : &font_sans_16,
        0);
    lv_obj_set_hidden(ui.back_icon, !back);
    icon_set_color(ui.back_icon, active == TAB_PROBE ? C_ACC : C_TX3);
    lv_obj_invalidate(ui.back_icon);

    lv_label_set_text(ui.tab_labels[TAB_MORE], name);
    lv_obj_set_style_text_font(
        ui.tab_labels[TAB_MORE],
        ui.page == UI_PAGE_PROGRAM ? &font_sans_14 : &font_sans_16,
        0);
    lv_obj_set_hidden(ui.more_icon, name[0] != '\0');
    icon_set_color(ui.more_icon, active == TAB_MORE ? C_ACC : C_TX3);
    lv_obj_invalidate(ui.more_icon);
}

static void set_spindle_editing(bool editing)
{
    ui.view.spindle_editing = editing;
    ui.controls.spindle_edit = editing;
    ui.controls_dirty = true;
    ui.redraw = true;
}

static void page_entry(void* obj)
{
    ARG_UNUSED(obj);
    ui.page = ui.want;
    for (int i = 0; i < UI_PAGE_COUNT; i++) {
        lv_obj_set_hidden(ui.pages[i], i != (int)ui.page);
    }
    if (ui.page != UI_PAGE_SPINDLE && ui.view.spindle_editing) {
        set_spindle_editing(false);
    }
    if (ui.page != UI_PAGE_PROBE_SETUP) {
        ui.view.setup_edit = SETUP_NONE;
    }
    if (tab_for(ui.page) == TAB_PROBE) {
        ui.last_probe = ui.page;
    }
    show_tabs();
    ui.redraw = true;
}

static enum smf_state_result page_run(void* obj)
{
    if (ui.want != ui.page) {
        page_entry(obj);
    }
    return SMF_EVENT_HANDLED;
}

static const struct smf_state page_state =
    SMF_CREATE_STATE(page_entry, page_run, NULL, NULL, NULL);

static void tab_clicked(lv_event_t* e)
{
    const uintptr_t tab = (uintptr_t)lv_event_get_user_data(e);

    if (tab == 0) {
        ui_show_page(UI_PAGE_JOG);
    } else if (tab == TAB_MORE) {
        ui_show_page(UI_PAGE_MENU);
    } else if (tab_for(ui.page) == TAB_PROBE) {
        ui_show_page(UI_PAGE_PROBE_GRID);
    } else {
        ui_show_page(ui.last_probe);
    }
}

static void state_clicked(lv_event_t* e)
{
    ARG_UNUSED(e);
    ui_toggle_sheet();
}

static void create_tabs(lv_obj_t* scr)
{
    const int32_t w = (UI_BODY_W - (TAB_COUNT - 1) * UI_GAP) / TAB_COUNT;

    for (int i = 0; i < TAB_COUNT; i++) {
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
    ui.more_icon = icon_create(ui.tabs[TAB_MORE], ICON_GRID);
    lv_obj_center(ui.more_icon);

    lv_obj_t* probe = ui.tabs[TAB_PROBE];

    lv_obj_set_flex_flow(probe, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(
        probe,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(probe, BACK_GAP, 0);
    ui.back_icon = icon_create(probe, ICON_CHEVRON_LEFT);
    lv_obj_set_width(ui.back_icon, ICON_SIZE / 2 + 2);
    lv_obj_move_to_index(ui.back_icon, 0);
}

static lv_obj_t* page_box(lv_obj_t* scr, int32_t h)
{
    return ui_box(scr, UI_BODY_X, UI_BODY_Y, UI_BODY_W, h);
}

static bool offline(void)
{
    return !ui.view.machine.link || ui.view.machine.state == MACHINE_OFFLINE;
}

bool ui_program_running(const struct machine_msg* m)
{
    return m->state == MACHINE_RUN;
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
    } else if (m->result == RESULT_BUSY) {
        ui_message("BUSY", UI_MESSAGE_WARN);
    }
}

static void set_spindle_values(uint16_t rpm, uint16_t override)
{
    if (rpm == ui.view.spindle_rpm && override == ui.view.spindle_override) {
        return;
    }
    ui.view.spindle_rpm = rpm;
    ui.view.spindle_override = override;
    ui.controls.spindle_rpm = rpm;
    ui.controls.spindle_override = override;
    ui.controls_dirty = true;
    ui.redraw = true;
}

static void follow_spindle(void)
{
    const struct machine_msg* m = &ui.view.machine;
    uint16_t rpm = ui.view.spindle_rpm;

    if (ui.view.spindle_editing) {
        return;
    }
    if (m->spindle_dir != SPINDLE_OFF && m->spindle_rpm != 0) {
        rpm = m->spindle_rpm;
    } else if (rpm == 0) {
        rpm = m->spindle.default_rpm;
    }
    if (rpm == 0) {
        rpm = m->spindle.min_rpm;
    }
    set_spindle_values(rpm, m->spindle_override);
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
    follow_spindle();
    ui.redraw = true;
}

static void hold_button(void)
{
    if (offline() ||
        k_uptime_get() - ui.blocked_message <= BLOCKED_MESSAGE_MS) {
        return;
    }
    ui.blocked_message = k_uptime_get();
    ui_message("HOLD BUTTON", UI_MESSAGE_HOLD);
}

static uint16_t clamp_u16(int32_t value, uint16_t lo, uint16_t hi)
{
    if (hi == 0) {
        hi = UINT16_MAX;
    }
    return (uint16_t)CLAMP(value, (int32_t)lo, (int32_t)hi);
}

static void edit_spindle(int32_t all, int32_t held)
{
    const struct machine_msg* m = &ui.view.machine;
    const struct spindle_settings* s = &m->spindle;
    const bool program = ui_program_running(m);
    const bool live = program || m->spindle_dir != SPINDLE_OFF;
    const int32_t detents = live ? held : all;
    int32_t steps;

    if (live && held != all) {
        hold_button();
    }
    if (detents == 0) {
        return;
    }
    if (program) {
        set_spindle_values(
            ui.view.spindle_rpm,
            clamp_u16(
                ui.view.spindle_override + detents,
                s->min_override,
                s->max_override));
        return;
    }
    ui.rpm_detents += detents;
    steps = ui.rpm_detents / DETENTS_PER_RPM_STEP;
    ui.rpm_detents -= steps * DETENTS_PER_RPM_STEP;
    set_spindle_values(
        clamp_u16(
            ui.view.spindle_rpm + steps * RPM_STEP,
            s->min_rpm,
            s->max_rpm),
        ui.view.spindle_override);
}

static int edit_tier(int32_t detents)
{
    const int64_t now = k_uptime_get();

    if (now - ui.edit_window > EDIT_WINDOW_MS) {
        ui.edit_window = now;
        ui.edit_count = 0;
    }
    ui.edit_count += detents < 0 ? -detents : detents;
    if (ui.edit_count >= EDIT_FASTEST) {
        return 3;
    }
    if (ui.edit_count >= EDIT_FASTER) {
        return 2;
    }
    return ui.edit_count >= EDIT_FAST ? 1 : 0;
}

static void edit_setup(int32_t detents)
{
    probe_setup_turn(ui.view.setup_edit, detents, edit_tier(detents));
    ui.redraw = true;
}

static void jog(int32_t detents, bool blocked)
{
    if (blocked) {
        hold_button();
    }
    if (detents == 0) {
        return;
    }
    ui.controls.jog_count =
        (int32_t)((uint32_t)ui.controls.jog_count + (uint32_t)detents);
    ui.controls_dirty = true;
    ui.last_detents = detents;
    check_limit(detents);
}

static void read_input(void)
{
    const bool deadman = input_deadman_held();
    int32_t held;
    const int32_t detents = input_take_wheel(&held);

    if (deadman != ui.view.deadman) {
        ui.view.deadman = deadman;
        ui.controls.deadman = deadman;
        ui.controls_dirty = true;
        ui.redraw = true;
    }
    if (detents == 0 || ui.view.covered) {
        return;
    }
    if (ui.page == UI_PAGE_JOG) {
        jog(held, held != detents);
    } else if (ui.page == UI_PAGE_SPINDLE && ui.view.spindle_editing) {
        edit_spindle(detents, held);
    } else if (
        ui.page == UI_PAGE_PROBE_SETUP && ui.view.setup_edit != SETUP_NONE) {
        edit_setup(detents);
    }
}

static void publish_controls(void)
{
    if (ui.controls_dirty &&
        zbus_chan_pub(&controls_chan, &ui.controls, K_NO_WAIT) == 0) {
        ui.controls_dirty = false;
    }
}

static void update_cover(void)
{
    const bool panel = panel_update(&ui.view, ui.page);
    const bool popup = popup_update(&ui.view);
    const bool sheet = ui.sheet_wanted && !popup;
    const bool covered = panel || popup || sheet;
    const bool jog_page = ui.page == UI_PAGE_JOG && !covered;

    sheet_show(sheet);
    if (sheet) {
        sheet_update(&ui.view);
    }
    ui.view.covered = covered;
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
    update_cover();
    strip_update(
        &ui.view,
        ui.page != UI_PAGE_JOG && ui.page != UI_PAGE_PROBE_GRID &&
            ui.page != UI_PAGE_PROBE_SETUP);
    jog_page_update(&ui.view);
    probe_op_page_update(&ui.view);
    probe_setup_page_update(&ui.view);
    zero_page_update(&ui.view);
    program_page_update(&ui.view);
    spindle_page_update(&ui.view);
    settings_page_update(&ui.view);
}

void ui_init(void)
{
    lv_obj_t* scr = lv_screen_active();

    ui.view = (struct ui_view){
        .machine = {.state = MACHINE_OFFLINE},
        .battery_pct = BATTERY_NONE,
        .axis = AXIS_X,
        .step = 1,
        .spindle_override = DEFAULT_OVERRIDE,
        .setup_edit = SETUP_NONE,
    };
    ui.controls = (struct controls_msg){
        .axis = ui.view.axis,
        .step = ui.view.step,
        .spindle_override = DEFAULT_OVERRIDE,
    };
    ui.blocked_message = -BLOCKED_MESSAGE_MS;
    ui.limit_message = -BLOCKED_MESSAGE_MS;
    ui.want = UI_PAGE_JOG;
    ui.last_probe = UI_PAGE_PROBE_GRID;
    ui.redraw = true;

    lv_obj_set_scrollable(scr, false);
    ui_style_fill(scr, C_BG);
    top_bar_create(scr, state_clicked);
    ui.pages[UI_PAGE_JOG] = jog_page_create(page_box(scr, UI_TALL_H));
    ui.pages[UI_PAGE_PROBE_GRID] =
        probe_grid_page_create(page_box(scr, UI_TALL_H));
    ui.pages[UI_PAGE_PROBE_OP] = probe_op_page_create(page_box(scr, UI_BODY_H));
    ui.pages[UI_PAGE_PROBE_SETUP] =
        probe_setup_page_create(page_box(scr, UI_TALL_H));
    ui.pages[UI_PAGE_ZERO] = zero_page_create(page_box(scr, UI_BODY_H));
    ui.pages[UI_PAGE_MENU] = menu_page_create(page_box(scr, UI_BODY_H));
    ui.pages[UI_PAGE_PROGRAM] = program_page_create(page_box(scr, UI_BODY_H));
    ui.pages[UI_PAGE_SPINDLE] = spindle_page_create(page_box(scr, UI_BODY_H));
    ui.pages[UI_PAGE_SETTINGS] = settings_page_create(page_box(scr, UI_BODY_H));
    strip_create(scr);
    create_tabs(scr);
    panel_create(scr);
    sheet_create(scr);
    popup_create(scr);

    smf_set_initial(SMF_CTX(&ui), &page_state);
    sleep_init();
    ui_step();
}

void ui_step(void)
{
    sleep_step(&ui.view);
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
        ui.sheet_wanted = false;
        ui.redraw = true;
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

void ui_open_probe(enum probe_kind kind)
{
    if (kind >= PROBE_KIND_COUNT) {
        return;
    }
    ui.probe_kind = kind;
    probe_op_page_open(kind);
    ui_show_page(UI_PAGE_PROBE_OP);
    show_tabs();
}

void ui_probe_select(int target)
{
    probe_op_page_select(target);
}

void ui_setup_edit(int row)
{
    ui.view.setup_edit = row >= 0 && row < SETUP_ROW_COUNT ? row : SETUP_NONE;
    ui.edit_window = 0;
    ui.edit_count = 0;
    ui.redraw = true;
}

void ui_setup_screen(int screen)
{
    ui.view.setup_edit = SETUP_NONE;
    probe_setup_page_screen(screen);
    ui.redraw = true;
}

void ui_tap_popup(void)
{
    popup_dismiss();
    ui.redraw = true;
}

void ui_toggle_sheet(void)
{
    ui.sheet_wanted = !ui.sheet_wanted;
    if (ui.sheet_wanted && ui.view.spindle_editing) {
        set_spindle_editing(false);
    }
    ui.redraw = true;
}

void ui_spindle_edit(bool editing)
{
    if (editing == ui.view.spindle_editing) {
        return;
    }
    if (editing) {
        ui.rpm_detents = 0;
        follow_spindle();
    }
    set_spindle_editing(editing);
}

void ui_send(const struct request_msg* request)
{
    if (!offline() && !input_deadman_held()) {
        ui_message("HOLD BUTTON", UI_MESSAGE_HOLD);
        return;
    }
    ui_send_any(request);
}

void ui_send_any(const struct request_msg* request)
{
    struct request_msg r = *request;

    if (offline()) {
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
