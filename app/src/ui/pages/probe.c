#include <stdio.h>
#include <string.h>

#include "pages.h"
#include "ui/fonts/font_sans_14.h"
#include "ui/fonts/font_sans_16.h"
#include "ui/format.h"
#include "ui/symbols/key_arrow.h"
#include "ui/symbols/probe_view.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#define ACTION_H 40
#define ACTION_Y (UI_BODY_H - ACTION_H)
#define LOAD_W 64
#define MODE_W ((UI_BODY_W - LOAD_W - 2 * UI_GAP) / 2)
#define KEY_Y 4
#define KEY_H 22
#define KEY_ITEM_GAP 4
#define KEY_GROUP_GAP 12
#define KEY_TEXT_LEN 16

enum key_slot
{
    KEY_XY,
    KEY_Z,
    KEY_COUNT,
};

static struct
{
    int target;
    struct probe_settings settings;
    bool probe_loaded;
    lv_obj_t* view;
    lv_obj_t* key;
    lv_obj_t* key_groups[KEY_COUNT];
    lv_obj_t* key_labels[KEY_COUNT];
    lv_obj_t* mode_labels[2];
} probe = {.target = PROBE_VIEW_NONE};

static bool is_corner(int target)
{
    return target != PROBE_TOP && target % 3 != 1 && target / 3 != 1;
}

static void set_key(
    enum key_slot slot, bool shown, const char* prefix, uint16_t cmm)
{
    char value[KEY_TEXT_LEN - 2];
    char text[KEY_TEXT_LEN];

    lv_obj_set_hidden(probe.key_groups[slot], !shown);
    if (!shown) {
        return;
    }
    if (cmm == 0) {
        snprintf(value, sizeof(value), "-- mm");
    } else {
        format_cmm(cmm, value, sizeof(value));
    }
    snprintf(text, sizeof(text), "%s%s", prefix, value);
    lv_label_set_text(probe.key_labels[slot], text);
}

static void refresh(void)
{
    const int t = probe.target;
    const struct probe_settings* s = &probe.settings;
    const bool ready = t != PROBE_VIEW_NONE;

    probe_view_set(probe.view, t);
    lv_obj_set_hidden(probe.key, !ready);
    if (t == PROBE_TOP) {
        set_key(KEY_XY, false, "", 0);
        set_key(KEY_Z, true, "< ", s->max_seek_cmm);
    } else if (ready) {
        set_key(
            KEY_XY,
            true,
            "",
            is_corner(t) ? s->along_cmm : s->step_out_cmm);
        set_key(KEY_Z, true, "", s->depth_cmm);
    }
    for (int i = 0; i < 2; i++) {
        lv_obj_set_style_text_color(
            probe.mode_labels[i],
            ready ? C_TX : C_TX3,
            0);
    }
}

static void picked(int target)
{
    probe_page_select(target);
}

static void load_clicked(lv_event_t* e)
{
    const struct request_msg request = {.action = ACTION_LOAD_PROBE};

    ARG_UNUSED(e);
    ui_send(&request);
}

static void probe_clicked(lv_event_t* e)
{
    if (probe.target == PROBE_VIEW_NONE) {
        ui_message("PICK A TARGET", UI_MESSAGE_WARN);
        return;
    }
    if (!probe.probe_loaded) {
        ui_message("LOAD PROBE", UI_MESSAGE_WARN);
        return;
    }

    const struct request_msg request = {
        .action = ACTION_PROBE,
        .target = (enum probe_target)probe.target,
        .mode = (enum probe_mode)(uintptr_t)lv_event_get_user_data(e),
    };

    ui_send(&request);
}

static void create_key(lv_obj_t* parent)
{
    static const enum key_arrow_kind kinds[KEY_COUNT] = {
        KEY_ARROW_XY,
        KEY_ARROW_Z_DOWN,
    };

    probe.key = ui_box(parent, 0, KEY_Y, UI_BODY_W, KEY_H);
    lv_obj_set_flex_flow(probe.key, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(
        probe.key,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(probe.key, KEY_GROUP_GAP, 0);

    for (int i = 0; i < KEY_COUNT; i++) {
        lv_obj_t* group = ui_box(probe.key, 0, 0, LV_SIZE_CONTENT, KEY_H);

        lv_obj_set_flex_flow(group, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(
            group,
            LV_FLEX_ALIGN_START,
            LV_FLEX_ALIGN_CENTER,
            LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(group, KEY_ITEM_GAP, 0);
        key_arrow_create(group, kinds[i]);
        probe.key_groups[i] = group;
        probe.key_labels[i] = ui_label(group, &font_sans_16, C_TX, "");
    }
}

lv_obj_t* probe_page_create(lv_obj_t* parent)
{
    static const char* const mode_names[2] = {
        [PROBE_MEASURE] = "Measure",
        [PROBE_ZERO] = "Zero",
    };

    probe.view =
        probe_view_create(parent, 0, 0, UI_BODY_W, ACTION_Y - UI_GAP, picked);
    create_key(parent);

    lv_obj_t* load =
        ui_button(parent, 0, ACTION_Y, LOAD_W, ACTION_H, load_clicked, NULL);
    ui_style_outline(load, C_S4, 1);
    lv_obj_t* load_label = ui_label(load, &font_sans_14, C_TX, "Load\nprobe");
    lv_obj_set_style_text_align(load_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(load_label, -2, 0);
    lv_obj_center(load_label);

    for (int i = 0; i < 2; i++) {
        lv_obj_t* btn = ui_button(
            parent,
            LOAD_W + UI_GAP + i * (MODE_W + UI_GAP),
            ACTION_Y,
            MODE_W,
            ACTION_H,
            probe_clicked,
            (void*)(uintptr_t)i);

        ui_style_outline(btn, C_S4, 1);
        probe.mode_labels[i] =
            ui_label(btn, &font_sans_16, C_TX3, mode_names[i]);
        lv_obj_center(probe.mode_labels[i]);
    }

    refresh();
    return parent;
}

void probe_page_update(const struct ui_view* v)
{
    probe.probe_loaded = !v->machine.link || v->machine.tool == PROBE_TOOL;
    if (memcmp(&v->machine.probe, &probe.settings, sizeof(probe.settings)) !=
        0) {
        probe.settings = v->machine.probe;
        refresh();
    }
}

void probe_page_select(int target)
{
    probe.target = target == probe.target ? PROBE_VIEW_NONE : target;
    refresh();
}
