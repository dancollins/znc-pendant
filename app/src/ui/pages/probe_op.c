#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pages.h"
#include "ui/fonts/font_sans_14.h"
#include "ui/fonts/font_sans_16.h"
#include "ui/format.h"
#include "ui/symbols/key_arrow.h"
#include "ui/symbols/probe_plan.h"
#include "ui/symbols/probe_view.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#define ACTION_H 40
#define ACTION_Y (UI_BODY_H - ACTION_H)
#define LOAD_W 64
#define MODE_W ((UI_BODY_W - LOAD_W - 2 * UI_GAP) / 2)
#define KEY_H 22
#define AXIS_H 40
#define AXIS_W ((UI_BODY_W - UI_GAP) / 2)
#define AXIS_Y (ACTION_Y - UI_GAP - AXIS_H)
#define DRAW_H (ACTION_Y - UI_GAP)
#define KEY_ITEM_GAP 4
#define KEY_GROUP_GAP 12
#define TEXT_LEN 40
#define VALUE_LEN 16
#define UM_PER_CMM 10

enum key_slot
{
    KEY_XY,
    KEY_Z,
    KEY_TEXT,
    KEY_COUNT,
};

enum button
{
    BUTTON_MEASURE,
    BUTTON_ZERO,
    BUTTON_COUNT,
};

static const char* const kind_names[PROBE_KIND_COUNT] = {
    [PROBE_KIND_OUTSIDE] = "Outside",
    [PROBE_KIND_INSIDE] = "Inside",
    [PROBE_KIND_TOP] = "Top",
    [PROBE_KIND_BOSS] = "Boss",
    [PROBE_KIND_HOLE] = "Hole",
    [PROBE_KIND_ANGLE] = "Angle",
    [PROBE_KIND_WEB] = "Web",
    [PROBE_KIND_SLOT] = "Slot",
    [PROBE_KIND_CALIBRATE] = "Calib",
    [PROBE_KIND_RUNOUT] = "Runout",
};

static struct
{
    enum probe_kind kind;
    int grid[2];
    int face;
    int axis[2];
    struct probe_settings ini;
    bool probe_loaded;
    bool unload;
    lv_obj_t* load_label;
    lv_obj_t* view;
    lv_obj_t* plan;
    lv_obj_t* key;
    lv_obj_t* key_groups[KEY_COUNT];
    lv_obj_t* key_labels[KEY_COUNT];
    lv_obj_t* axis_buttons[2];
    lv_obj_t* axis_labels[2];
    lv_obj_t* buttons[BUTTON_COUNT];
    lv_obj_t* button_labels[BUTTON_COUNT];
    int32_t seen[SETUP_ROW_COUNT];
} op = {
    .grid = {PROBE_VIEW_NONE, PROBE_VIEW_NONE},
    .face = PROBE_PLAN_NONE,
};

const char* probe_kind_name(enum probe_kind kind)
{
    return kind < PROBE_KIND_COUNT ? kind_names[kind] : "";
}

static bool is_grid(void)
{
    return op.kind == PROBE_KIND_OUTSIDE || op.kind == PROBE_KIND_INSIDE;
}

static bool is_axis(void)
{
    return op.kind == PROBE_KIND_WEB || op.kind == PROBE_KIND_SLOT;
}

static bool is_calibration(void)
{
    return op.kind == PROBE_KIND_CALIBRATE || op.kind == PROBE_KIND_RUNOUT;
}

static int grid_target(void)
{
    if (op.kind == PROBE_KIND_TOP) {
        return PROBE_TOP;
    }
    return is_grid() ? op.grid[op.kind] : PROBE_VIEW_NONE;
}

static bool is_corner(int target)
{
    return target != PROBE_TOP && target % 3 != 1 && target / 3 != 1;
}

static int32_t value(enum setup_row row)
{
    return probe_setup_value(row);
}

static int32_t or_ini(enum setup_row row, uint16_t ini_cmm)
{
    const int32_t v = value(row);

    return v != 0 ? v : ini_cmm * UM_PER_CMM;
}

static int32_t width_um(void)
{
    const int32_t y = value(SETUP_SIZE_Y);

    if (op.axis[op.kind - PROBE_KIND_WEB] == AXIS_Y && y != 0) {
        return y;
    }
    return value(SETUP_SIZE_X);
}

static void mm_text(int32_t um, char* buf, size_t len)
{
    char v[VALUE_LEN];

    format_mm(um, v, sizeof(v));
    snprintf(buf, len, "%s mm", v);
}

static void set_key(enum key_slot slot, const char* text)
{
    lv_obj_set_hidden(op.key_groups[slot], text == NULL);
    if (text != NULL) {
        lv_label_set_text(op.key_labels[slot], text);
    }
}

static void size_text(char* buf, size_t len)
{
    char x[VALUE_LEN];
    char y[VALUE_LEN];
    const int32_t sx = value(SETUP_SIZE_X);
    const int32_t sy = value(SETUP_SIZE_Y);

    if (sx == 0) {
        snprintf(buf, len, "Size any");
        return;
    }
    format_mm(sx, x, sizeof(x));
    if (sy == 0) {
        snprintf(buf, len, "Dia %s", x);
        return;
    }
    format_mm(sy, y, sizeof(y));
    snprintf(buf, len, "%s x %s", x, y);
}

static void grid_key(char* xy, char* z, size_t len)
{
    const int t = grid_target();

    if (t == PROBE_VIEW_NONE) {
        set_key(KEY_XY, NULL);
        set_key(KEY_Z, NULL);
        return;
    }
    if (t == PROBE_TOP) {
        char v[VALUE_LEN];

        format_mm(op.ini.max_seek_cmm * UM_PER_CMM, v, sizeof(v));
        snprintf(z, len, "< %s mm", v);
        set_key(KEY_XY, NULL);
        set_key(KEY_Z, z);
        return;
    }
    if (is_corner(t)) {
        mm_text(or_ini(SETUP_ALONG, op.ini.along_cmm), xy, len);
    } else {
        mm_text(or_ini(SETUP_STEP_OUT, op.ini.step_out_cmm), xy, len);
    }
    set_key(KEY_XY, xy);
    set_key(KEY_Z, z);
}

static void rotation_text(char* buf, size_t len)
{
    const int32_t mdeg = op.ini.rotation_mdeg;
    const uint32_t mag = (uint32_t)abs(mdeg);

    snprintf(
        buf,
        len,
        "R %s%u.%03u",
        mdeg < 0 ? "-" : "",
        mag / 1000U,
        mag % 1000U);
}

static void angle_text(char* buf, size_t len)
{
    char v[VALUE_LEN];
    char r[VALUE_LEN];

    format_mm(value(SETUP_SPACING), v, sizeof(v));
    rotation_text(r, sizeof(r));
    snprintf(
        buf,
        len,
        "%s%s x%d  %s",
        value(SETUP_SPACING) > 0 ? "+" : "",
        v,
        value(SETUP_POINTS),
        r);
}

static void other_key(char* text, size_t len)
{
    char v[VALUE_LEN];

    switch (op.kind) {
        case PROBE_KIND_BOSS:
        case PROBE_KIND_HOLE:
            size_text(text, len);
            break;
        case PROBE_KIND_WEB:
        case PROBE_KIND_SLOT:
            if (width_um() == 0) {
                snprintf(text, len, "Width any");
            } else {
                format_mm(width_um(), v, sizeof(v));
                snprintf(text, len, "Width %s", v);
            }
            break;
        case PROBE_KIND_ANGLE:
            angle_text(text, len);
            break;
        default:
            format_mm(value(SETUP_PIN), v, sizeof(v));
            if (op.kind == PROBE_KIND_RUNOUT) {
                snprintf(
                    text,
                    len,
                    "Pin %s, %d angles",
                    v,
                    value(SETUP_RUNOUT));
            } else {
                snprintf(text, len, "Pin %s", v);
            }
            break;
    }
}

static void refresh_key(void)
{
    static char xy[TEXT_LEN];
    static char z[TEXT_LEN];
    static char text[TEXT_LEN];

    mm_text(or_ini(SETUP_DEPTH, op.ini.depth_cmm), z, sizeof(z));
    if (is_grid() || op.kind == PROBE_KIND_TOP) {
        grid_key(xy, z, sizeof(xy));
        set_key(KEY_TEXT, NULL);
        return;
    }
    set_key(KEY_XY, NULL);
    other_key(text, sizeof(text));
    set_key(KEY_TEXT, text);
    set_key(KEY_Z, z);
}

static void refresh_drawing(void)
{
    static const enum probe_plan_kind plans[PROBE_KIND_COUNT] = {
        [PROBE_KIND_BOSS] = PROBE_PLAN_BOSS,
        [PROBE_KIND_HOLE] = PROBE_PLAN_HOLE,
        [PROBE_KIND_ANGLE] = PROBE_PLAN_ANGLE,
        [PROBE_KIND_WEB] = PROBE_PLAN_WEB,
        [PROBE_KIND_SLOT] = PROBE_PLAN_SLOT,
        [PROBE_KIND_CALIBRATE] = PROBE_PLAN_PIN,
        [PROBE_KIND_RUNOUT] = PROBE_PLAN_PIN,
    };
    const bool view = is_grid() || op.kind == PROBE_KIND_TOP;

    lv_obj_set_hidden(op.view, !view);
    lv_obj_set_hidden(op.plan, view);
    if (view) {
        enum probe_view_kind kind = PROBE_VIEW_OUTSIDE;

        if (op.kind == PROBE_KIND_INSIDE) {
            kind = PROBE_VIEW_INSIDE;
        } else if (op.kind == PROBE_KIND_TOP) {
            kind = PROBE_VIEW_TOP;
        }
        probe_view_set(op.view, kind, grid_target());
        return;
    }
    lv_obj_set_height(op.plan, (is_axis() ? AXIS_Y : DRAW_H) - KEY_H);
    if (op.kind == PROBE_KIND_ANGLE) {
        probe_plan_set(
            op.plan,
            PROBE_PLAN_ANGLE,
            op.face,
            value(SETUP_SPACING) < 0);
    } else if (is_axis()) {
        probe_plan_set(
            op.plan,
            plans[op.kind],
            op.axis[op.kind - PROBE_KIND_WEB],
            false);
    } else {
        probe_plan_set(op.plan, plans[op.kind], PROBE_PLAN_NONE, false);
    }
}

static void refresh_buttons(void)
{
    const bool ready =
        (!is_grid() || grid_target() != PROBE_VIEW_NONE) &&
        (op.kind != PROBE_KIND_ANGLE || op.face != PROBE_PLAN_NONE);
    const char* zero = "Zero";

    if (op.kind == PROBE_KIND_ANGLE) {
        zero = "Rotate";
    } else if (is_calibration()) {
        zero = "Run";
    }
    lv_label_set_text(op.button_labels[BUTTON_ZERO], zero);
    lv_obj_set_hidden(op.buttons[BUTTON_MEASURE], is_calibration());
    lv_obj_set_x(
        op.buttons[BUTTON_ZERO],
        LOAD_W + UI_GAP + (is_calibration() ? 0 : MODE_W + UI_GAP));
    lv_obj_set_width(
        op.buttons[BUTTON_ZERO],
        is_calibration() ? 2 * MODE_W + UI_GAP : MODE_W);
    for (int i = 0; i < BUTTON_COUNT; i++) {
        lv_obj_set_style_text_color(
            op.button_labels[i],
            ready ? C_TX : C_TX3,
            0);
    }
    for (int i = 0; i < 2; i++) {
        const bool on = is_axis() && op.axis[op.kind - PROBE_KIND_WEB] == i;

        lv_obj_set_hidden(op.axis_buttons[i], !is_axis());
        ui_style_fill(op.axis_buttons[i], on ? C_ACC_BG : C_S2);
        ui_style_outline(op.axis_buttons[i], on ? C_ACC : C_S4, on ? 2 : 1);
        lv_obj_set_style_text_color(op.axis_labels[i], on ? C_ACC : C_TX2, 0);
    }
}

static void refresh(void)
{
    refresh_drawing();
    refresh_key();
    refresh_buttons();
}

static void picked(int target)
{
    probe_op_page_select(target);
}

static void load_clicked(lv_event_t* e)
{
    ARG_UNUSED(e);
    ui_send(&(struct request_msg){
        .action = op.unload ? ACTION_UNLOAD_PROBE : ACTION_LOAD_PROBE});
}

static bool grid_request(struct request_msg* r)
{
    const int t = grid_target();

    if (t == PROBE_VIEW_NONE) {
        ui_message("PICK A TARGET", UI_MESSAGE_WARN);
        return false;
    }
    r->target = (enum probe_target)(
        t + (op.kind == PROBE_KIND_INSIDE ? PROBE_IN_BACK_LEFT : 0));
    if (t != PROBE_TOP) {
        r->params[0] = value(is_corner(t) ? SETUP_ALONG : SETUP_STEP_OUT);
        r->params[1] = value(SETUP_DEPTH);
    }
    return true;
}

static bool feature_request(struct request_msg* r)
{
    if (op.kind == PROBE_KIND_BOSS || op.kind == PROBE_KIND_HOLE) {
        if (op.kind == PROBE_KIND_BOSS && value(SETUP_SIZE_X) == 0) {
            ui_message("SET SIZE", UI_MESSAGE_WARN);
            return false;
        }
        r->target = op.kind == PROBE_KIND_BOSS ? PROBE_BOSS : PROBE_HOLE;
        r->params[0] = value(SETUP_SIZE_X);
        r->params[1] = value(SETUP_SIZE_Y);
        r->params[2] = value(SETUP_DEPTH);
        return true;
    }
    if (op.kind == PROBE_KIND_WEB && width_um() == 0) {
        ui_message("SET SIZE", UI_MESSAGE_WARN);
        return false;
    }
    r->target = (enum probe_target)(
        (op.kind == PROBE_KIND_WEB ? PROBE_WEB_X : PROBE_SLOT_X) +
        op.axis[op.kind - PROBE_KIND_WEB]);
    r->params[0] = width_um();
    r->params[1] = value(SETUP_DEPTH);
    return true;
}

static bool angle_request(struct request_msg* r)
{
    if (op.face == PROBE_PLAN_NONE) {
        ui_message("PICK A FACE", UI_MESSAGE_WARN);
        return false;
    }
    if (value(SETUP_SPACING) == 0) {
        ui_message("SET SPACING", UI_MESSAGE_WARN);
        return false;
    }
    r->target = (enum probe_target)(PROBE_ANGLE_FRONT + op.face);
    r->params[0] = value(SETUP_STEP_OUT);
    r->params[1] = value(SETUP_DEPTH);
    r->params[2] = value(SETUP_SPACING);
    r->params[3] = value(SETUP_POINTS);
    return true;
}

static bool calibration_request(struct request_msg* r)
{
    if (value(SETUP_PIN) == 0) {
        ui_message("SET PIN", UI_MESSAGE_WARN);
        return false;
    }
    r->params[0] = value(SETUP_PIN);
    if (op.kind == PROBE_KIND_CALIBRATE) {
        r->target = PROBE_CALIBRATE;
        r->params[1] = value(SETUP_DEPTH);
        r->params[2] = value(SETUP_CAL_TOUCHES);
    } else {
        r->target = PROBE_RUNOUT;
        r->params[1] = value(SETUP_RUNOUT);
        r->params[2] = value(SETUP_DEPTH);
        r->params[3] = value(SETUP_CAL_TOUCHES);
    }
    return true;
}

static void run_clicked(lv_event_t* e)
{
    struct request_msg r = {
        .action = ACTION_PROBE,
        .mode = (enum probe_mode)(uintptr_t)lv_event_get_user_data(e),
    };
    bool ok;

    if (is_grid() || op.kind == PROBE_KIND_TOP) {
        ok = grid_request(&r);
    } else if (op.kind == PROBE_KIND_ANGLE) {
        ok = angle_request(&r);
    } else if (is_calibration()) {
        ok = calibration_request(&r);
    } else {
        ok = feature_request(&r);
    }
    if (!ok) {
        return;
    }
    if (!op.probe_loaded) {
        ui_message("LOAD PROBE", UI_MESSAGE_WARN);
        return;
    }
    ui_send(&r);
}

static void axis_clicked(lv_event_t* e)
{
    probe_op_page_select((int)(uintptr_t)lv_event_get_user_data(e));
}

static void create_key(lv_obj_t* parent)
{
    op.key = ui_box(parent, 0, 0, UI_BODY_W, KEY_H);
    lv_obj_set_flex_flow(op.key, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(
        op.key,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(op.key, KEY_GROUP_GAP, 0);

    for (int i = 0; i < KEY_COUNT; i++) {
        lv_obj_t* group = ui_box(op.key, 0, 0, LV_SIZE_CONTENT, KEY_H);

        lv_obj_set_flex_flow(group, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(
            group,
            LV_FLEX_ALIGN_START,
            LV_FLEX_ALIGN_CENTER,
            LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(group, KEY_ITEM_GAP, 0);
        if (i == KEY_XY) {
            key_arrow_create(group, KEY_ARROW_XY);
        } else if (i == KEY_Z) {
            key_arrow_create(group, KEY_ARROW_Z_DOWN);
        }
        op.key_groups[i] = group;
        op.key_labels[i] = ui_label(group, &font_sans_16, C_TX, "");
    }
}

static void create_actions(lv_obj_t* parent)
{
    static const char* const names[BUTTON_COUNT] = {"Measure", "Zero"};
    lv_obj_t* load =
        ui_button(parent, 0, ACTION_Y, LOAD_W, ACTION_H, load_clicked, NULL);
    lv_obj_t* load_label = ui_label(load, &font_sans_14, C_TX, "Load\nprobe");

    op.load_label = load_label;
    ui_style_outline(load, C_S4, 1);
    lv_obj_set_style_text_align(load_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(load_label, -2, 0);
    lv_obj_center(load_label);

    for (int i = 0; i < BUTTON_COUNT; i++) {
        op.buttons[i] = ui_button(
            parent,
            LOAD_W + UI_GAP + i * (MODE_W + UI_GAP),
            ACTION_Y,
            MODE_W,
            ACTION_H,
            run_clicked,
            (void*)(uintptr_t)(i == BUTTON_ZERO ? PROBE_ZERO : PROBE_MEASURE));
        ui_style_outline(op.buttons[i], C_S4, 1);
        op.button_labels[i] =
            ui_label(op.buttons[i], &font_sans_16, C_TX3, names[i]);
        lv_obj_center(op.button_labels[i]);
    }
}

static void create_axis(lv_obj_t* parent)
{
    static const char* const names[2] = {"Centre X", "Centre Y"};

    for (int i = 0; i < 2; i++) {
        op.axis_buttons[i] = ui_button(
            parent,
            i * (AXIS_W + UI_GAP),
            AXIS_Y,
            AXIS_W,
            AXIS_H,
            axis_clicked,
            (void*)(uintptr_t)i);
        op.axis_labels[i] =
            ui_label(op.axis_buttons[i], &font_sans_16, C_TX2, names[i]);
        lv_obj_center(op.axis_labels[i]);
    }
}

lv_obj_t* probe_op_page_create(lv_obj_t* parent)
{
    op.view = probe_view_create(parent, 0, 0, UI_BODY_W, DRAW_H, picked);
    op.plan =
        probe_plan_create(parent, 0, KEY_H, UI_BODY_W, DRAW_H - KEY_H, picked);
    create_key(parent);
    create_axis(parent);
    create_actions(parent);
    refresh();
    return parent;
}

void probe_op_page_open(enum probe_kind kind)
{
    if (kind < PROBE_KIND_COUNT) {
        op.kind = kind;
        refresh();
    }
}

void probe_op_page_select(int target)
{
    if (is_grid()) {
        op.grid[op.kind] =
            target == op.grid[op.kind] ? PROBE_VIEW_NONE : target;
    } else if (op.kind == PROBE_KIND_ANGLE) {
        op.face = target == op.face ? PROBE_PLAN_NONE : target;
    } else if (is_axis() && (target == AXIS_X || target == AXIS_Y)) {
        op.axis[op.kind - PROBE_KIND_WEB] = target;
    }
    refresh();
}

void probe_op_page_update(const struct ui_view* v)
{
    const bool unload = v->machine.link && v->machine.tool == WIRE_PROBE_TOOL;
    bool changed = memcmp(&op.ini, &v->machine.probe, sizeof(op.ini)) != 0;

    op.probe_loaded = !v->machine.link || v->machine.tool == WIRE_PROBE_TOOL;
    op.ini = v->machine.probe;
    if (unload != op.unload) {
        op.unload = unload;
        lv_label_set_text(
            op.load_label,
            unload ? "Unload\nprobe" : "Load\nprobe");
    }
    for (int i = 0; i < SETUP_ROW_COUNT; i++) {
        const int32_t now = probe_setup_value((enum setup_row)i);

        changed = changed || now != op.seen[i];
        op.seen[i] = now;
    }
    if (changed) {
        refresh();
    }
}
