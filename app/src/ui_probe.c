#include "ui.h"
#include "ui_theme.h"

#define PICK_H 112
#define CAPTION_H 24
#define ACTION_H 44
#define ACTION_Y (UI_BODY_H - ACTION_H)
#define LOAD_W 64
#define MODE_W ((UI_BODY_W - LOAD_W - 2 * UI_GAP) / 2)
#define CELL_W (UI_BODY_W / 3)
#define MARK 26
#define STOCK_X0 40
#define STOCK_X1 188
#define STOCK_Y0 16
#define STOCK_Y1 96

static struct
{
    int target;
    lv_obj_t* marks[PROBE_TARGET_COUNT];
    lv_obj_t* caption;
    lv_obj_t* mode_btns[2];
    lv_obj_t* mode_labels[2];
} probe = {.target = -1};

static void refresh(void)
{
    for (int i = 0; i < PROBE_TARGET_COUNT; i++) {
        const bool selected = i == probe.target;

        ui_style_fill(probe.marks[i], selected ? C_ACC_FILL : C_S2);
        ui_style_outline(probe.marks[i], selected ? C_WHITE : C_EDGE, 2);
    }

    if (probe.target < 0) {
        lv_label_set_text(probe.caption, "Pick where to probe");
        lv_obj_set_style_text_color(probe.caption, C_TX3, 0);
    } else {
        lv_label_set_text(probe.caption, model_probe_name(probe.target));
        lv_obj_set_style_text_color(probe.caption, C_TX, 0);
    }

    for (int i = 0; i < 2; i++) {
        const bool ready = probe.target >= 0;

        ui_style_outline(
            probe.mode_btns[i],
            ready ? C_WARN : C_S4,
            ready ? 2 : 1);
        lv_obj_set_style_text_color(
            probe.mode_labels[i],
            ready ? C_TX : C_TX3,
            0);
    }
}

static void target_clicked(lv_event_t* e)
{
    ui_probe_select((int)(uintptr_t)lv_event_get_user_data(e));
}

static void load_clicked(lv_event_t* e)
{
    const struct cmd cmd = {.type = CMD_LOAD_PROBE};

    ARG_UNUSED(e);
    ui_send(&cmd);
}

static void probe_clicked(lv_event_t* e)
{
    if (probe.target < 0) {
        ui_toast("Pick where to probe first");
        return;
    }

    const struct cmd cmd = {
        .type = CMD_PROBE,
        .target = probe.target,
        .mode = (enum probe_mode)(uintptr_t)lv_event_get_user_data(e),
    };

    ui_send(&cmd);
}

static int32_t row_y(int row)
{
    static const int32_t y[3] = {0, 36, 76};

    return y[row];
}

static int32_t row_h(int row)
{
    static const int32_t h[3] = {36, 40, 36};

    return h[row];
}

static void create_picker(lv_obj_t* parent)
{
    static const int32_t mark_x[3] = {
        STOCK_X0,
        (STOCK_X0 + STOCK_X1) / 2,
        STOCK_X1};
    static const int32_t mark_y[3] = {
        STOCK_Y0,
        (STOCK_Y0 + STOCK_Y1) / 2,
        STOCK_Y1};
    lv_obj_t* stock = ui_box(
        parent,
        STOCK_X0,
        STOCK_Y0,
        STOCK_X1 - STOCK_X0,
        STOCK_Y1 - STOCK_Y0);

    lv_obj_set_style_radius(stock, 4, 0);
    ui_style_fill(stock, C_S3);
    ui_style_outline(stock, C_TX3, 2);

    for (int i = 0; i < PROBE_TARGET_COUNT; i++) {
        const int row = i / 3;
        const int col = i % 3;
        lv_obj_t* cell = ui_button(
            parent,
            col * CELL_W,
            row_y(row),
            CELL_W,
            row_h(row),
            target_clicked,
            (void*)(uintptr_t)i);

        lv_obj_set_style_bg_opa(cell, LV_OPA_TRANSP, 0);
        probe.marks[i] = ui_box(
            cell,
            mark_x[col] - col * CELL_W - MARK / 2,
            mark_y[row] - row_y(row) - MARK / 2,
            MARK,
            MARK);
        lv_obj_set_style_radius(probe.marks[i], LV_RADIUS_CIRCLE, 0);
    }
}

lv_obj_t* ui_probe_create(lv_obj_t* parent)
{
    create_picker(parent);

    probe.caption = ui_label(parent, &font_sans_16, C_TX3, "");
    lv_obj_set_width(probe.caption, UI_BODY_W);
    lv_obj_set_style_text_align(probe.caption, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(probe.caption, 0, PICK_H + 2);

    lv_obj_t* load =
        ui_button(parent, 0, ACTION_Y, LOAD_W, ACTION_H, load_clicked, NULL);
    ui_style_outline(load, C_WARN, 2);
    lv_obj_t* load_label = ui_label(load, &font_sans_16, C_TX, "Load\nprobe");
    lv_obj_set_style_text_align(load_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(load_label);

    static const char* const mode_names[2] = {
        [PROBE_MEASURE] = "Measure",
        [PROBE_ZERO] = "Zero",
    };

    for (int i = 0; i < 2; i++) {
        probe.mode_btns[i] = ui_button(
            parent,
            LOAD_W + UI_GAP + i * (MODE_W + UI_GAP),
            ACTION_Y,
            MODE_W,
            ACTION_H,
            probe_clicked,
            (void*)(uintptr_t)i);
        probe.mode_labels[i] =
            ui_label(probe.mode_btns[i], &font_sans_16, C_TX3, mode_names[i]);
        lv_obj_center(probe.mode_labels[i]);
    }

    refresh();
    return parent;
}

void ui_probe_update(const struct model* m)
{
    ARG_UNUSED(m);
}

void ui_probe_select(int target)
{
    probe.target = target == probe.target ? -1 : target;
    refresh();
}
