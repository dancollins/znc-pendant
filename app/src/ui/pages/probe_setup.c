#include <stdio.h>
#include <string.h>

#include "pages.h"
#include "ui/fonts/font_sans_14.h"
#include "ui/fonts/font_sans_16.h"
#include "ui/format.h"
#include "ui/symbols/icons.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#define ROW_H 32
#define ROW_PAD 10
#define PAGER_H 42
#define PAGER_Y (UI_TALL_H - PAGER_H)
#define PAGER_W 64
#define VALUE_LEN 20
#define TITLE_LEN 24
#define UM_PER_CMM 10
#define MM_MAX 50000
#define SIZE_MAX_UM 500000
#define PIN_MAX_UM 50000
#define POINTS_MAX 20
#define RUNOUT_MAX 36
#define TOUCHES_MAX 10
#define DEFAULT_POINTS 3
#define DEFAULT_RUNOUT 8

enum zero_meaning
{
    ZERO_NONE,
    ZERO_INI,
    ZERO_ANY,
    ZERO_SAME,
    ZERO_UNSET,
};

struct row_def
{
    const char* name;
    int32_t min;
    int32_t max;
    int32_t base;
    int max_tier;
    bool count;
    enum zero_meaning zero;
};

static const struct row_def rows[SETUP_ROW_COUNT] = {
    [SETUP_DEPTH] = {"Depth", 0, MM_MAX, 100, 2, false, ZERO_INI},
    [SETUP_ALONG] = {"Along (corners)", 0, MM_MAX, 100, 2, false, ZERO_INI},
    [SETUP_STEP_OUT] = {"Step out (faces)", 0, MM_MAX, 100, 2, false, ZERO_INI},
    [SETUP_SIZE_X] = {"Size X", 0, SIZE_MAX_UM, 100, 3, false, ZERO_ANY},
    [SETUP_SIZE_Y] = {"Size Y", 0, SIZE_MAX_UM, 100, 3, false, ZERO_SAME},
    [SETUP_SPACING] =
        {"Angle spacing", -SIZE_MAX_UM, SIZE_MAX_UM, 100, 3, false, ZERO_UNSET},
    [SETUP_POINTS] = {"Angle points", 2, POINTS_MAX, 1, 0, true, ZERO_NONE},
    [SETUP_PIN] = {"Pin dia", 0, PIN_MAX_UM, 1, 3, false, ZERO_UNSET},
    [SETUP_RUNOUT] = {"Runout angles", 2, RUNOUT_MAX, 1, 0, true, ZERO_NONE},
    [SETUP_CAL_TOUCHES] = {"Cal touches", 0, TOUCHES_MAX, 1, 0, true, ZERO_INI},
};

static struct
{
    int32_t values[SETUP_ROW_COUNT];
    int screen;
    int editing;
    struct probe_settings ini;
    lv_obj_t* rows[SETUP_ROWS_PER_SCREEN];
    lv_obj_t* names[SETUP_ROWS_PER_SCREEN];
    lv_obj_t* tags[SETUP_ROWS_PER_SCREEN];
    lv_obj_t* values_text[SETUP_ROWS_PER_SCREEN];
    lv_obj_t* prev;
    lv_obj_t* next;
    lv_obj_t* prev_icon;
    lv_obj_t* next_icon;
    lv_obj_t* title;
    bool dirty;
} setup = {
    .values =
        {
            [SETUP_POINTS] = DEFAULT_POINTS,
            [SETUP_RUNOUT] = DEFAULT_RUNOUT,
        },
    .editing = SETUP_NONE,
};

static int32_t ini_value(enum setup_row row, const struct probe_settings* ini)
{
    switch (row) {
        case SETUP_DEPTH:
            return ini->depth_cmm * UM_PER_CMM;
        case SETUP_ALONG:
            return ini->along_cmm * UM_PER_CMM;
        case SETUP_STEP_OUT:
            return ini->step_out_cmm * UM_PER_CMM;
        case SETUP_CAL_TOUCHES:
            return ini->cal_touches;
        default:
            return 0;
    }
}

int32_t probe_setup_value(enum setup_row row)
{
    return row < SETUP_ROW_COUNT ? setup.values[row] : 0;
}

static int32_t start_value(enum setup_row row)
{
    const int32_t v = setup.values[row];

    if (v != 0) {
        return v;
    }
    if (rows[row].zero == ZERO_INI) {
        return ini_value(row, &setup.ini);
    }
    if (row == SETUP_SIZE_Y) {
        return setup.values[SETUP_SIZE_X];
    }
    return 0;
}

void probe_setup_turn(int row, int32_t detents, int tier)
{
    if (row < 0 || row >= SETUP_ROW_COUNT || detents == 0) {
        return;
    }

    const struct row_def* d = &rows[row];
    int32_t step = d->base;
    int32_t v;

    for (int i = 0; i < MIN(tier, d->max_tier); i++) {
        step *= 10;
    }
    v = CLAMP(start_value(row) + detents * step, d->min, d->max);
    if (d->zero == ZERO_INI && v == ini_value(row, &setup.ini)) {
        v = 0;
    } else if (row == SETUP_SIZE_Y && v == setup.values[SETUP_SIZE_X]) {
        v = 0;
    }
    setup.values[row] = v;
    setup.dirty = true;
}

static void format_value(int32_t v, bool count, char* buf, size_t len)
{
    char mm[VALUE_LEN];

    if (count) {
        snprintf(buf, len, "%d", v);
        return;
    }
    format_mm(v, mm, sizeof(mm));
    snprintf(buf, len, "%s mm", mm);
}

void probe_setup_format(
    enum setup_row row, const struct probe_settings* ini, char* buf, size_t len)
{
    const struct row_def* d = &rows[row];
    const int32_t v = setup.values[row];

    if (v != 0 || d->zero == ZERO_NONE) {
        format_value(v, d->count, buf, len);
        return;
    }
    switch (d->zero) {
        case ZERO_INI:
            format_value(ini_value(row, ini), d->count, buf, len);
            break;
        case ZERO_ANY:
            snprintf(buf, len, "Any");
            break;
        case ZERO_SAME:
            snprintf(buf, len, "= X");
            break;
        default:
            snprintf(buf, len, "--");
            break;
    }
}

static void row_clicked(lv_event_t* e)
{
    const int slot = (int)(uintptr_t)lv_event_get_user_data(e);
    const int row = setup.screen * SETUP_ROWS_PER_SCREEN + slot;

    ui_setup_edit(row == setup.editing ? SETUP_NONE : row);
}

static void away_clicked(lv_event_t* e)
{
    ARG_UNUSED(e);
    ui_setup_edit(SETUP_NONE);
}

static void pager_clicked(lv_event_t* e)
{
    const int dir = (int)(intptr_t)lv_event_get_user_data(e);

    ui_setup_screen(setup.screen + dir);
}

static void refresh(void)
{
    char text[VALUE_LEN];
    char title[TITLE_LEN];

    for (int i = 0; i < SETUP_ROWS_PER_SCREEN; i++) {
        const enum setup_row row = setup.screen * SETUP_ROWS_PER_SCREEN + i;
        const bool editing = (int)row == setup.editing;
        const bool ini = rows[row].zero == ZERO_INI && setup.values[row] == 0;

        lv_label_set_text(setup.names[i], rows[row].name);
        probe_setup_format(row, &setup.ini, text, sizeof(text));
        lv_label_set_text(setup.values_text[i], text);
        lv_label_set_text(setup.tags[i], ini ? "INI" : "");
        ui_style_fill(setup.rows[i], editing ? C_ACC_BG : C_S2);
        ui_style_outline(
            setup.rows[i],
            editing ? C_ACC : C_S4,
            editing ? 2 : 1);
    }
    snprintf(
        title,
        sizeof(title),
        "Setup %d / %d",
        setup.screen + 1,
        SETUP_SCREENS);
    lv_label_set_text(setup.title, title);
    icon_set_color(setup.prev_icon, setup.screen > 0 ? C_TX : C_S4);
    icon_set_color(
        setup.next_icon,
        setup.screen < SETUP_SCREENS - 1 ? C_TX : C_S4);
    lv_obj_invalidate(setup.prev_icon);
    lv_obj_invalidate(setup.next_icon);
}

static lv_obj_t* pager_button(
    lv_obj_t* parent, int32_t x, int dir, lv_obj_t** icon)
{
    lv_obj_t* btn = ui_button(
        parent,
        x,
        PAGER_Y,
        PAGER_W,
        PAGER_H,
        pager_clicked,
        (void*)(intptr_t)dir);

    ui_style_outline(btn, C_S4, 1);
    *icon = icon_create(btn, dir < 0 ? ICON_CHEVRON_LEFT : ICON_CHEVRON_RIGHT);
    lv_obj_center(*icon);
    return btn;
}

lv_obj_t* probe_setup_page_create(lv_obj_t* parent)
{
    lv_obj_set_clickable(parent, true);
    lv_obj_add_event_cb(parent, away_clicked, LV_EVENT_CLICKED, NULL);

    for (int i = 0; i < SETUP_ROWS_PER_SCREEN; i++) {
        lv_obj_t* row = ui_button(
            parent,
            0,
            i * (ROW_H + UI_GAP),
            UI_BODY_W,
            ROW_H,
            row_clicked,
            (void*)(uintptr_t)i);

        setup.rows[i] = row;
        setup.names[i] = ui_label(row, &font_sans_16, C_TX, "");
        lv_obj_align(setup.names[i], LV_ALIGN_LEFT_MID, ROW_PAD, 0);
        setup.values_text[i] = ui_label(row, &font_sans_16, C_TX, "");
        lv_obj_align(setup.values_text[i], LV_ALIGN_RIGHT_MID, -ROW_PAD, 0);
        setup.tags[i] = ui_label(row, &font_sans_14, C_TX3, "");
        lv_obj_align_to(
            setup.tags[i],
            setup.values_text[i],
            LV_ALIGN_OUT_LEFT_MID,
            -6,
            0);
    }
    setup.prev = pager_button(parent, 0, -1, &setup.prev_icon);
    setup.next = pager_button(parent, UI_BODY_W - PAGER_W, 1, &setup.next_icon);
    setup.title = ui_label(parent, &font_sans_14, C_TX2, "");
    lv_obj_align(setup.title, LV_ALIGN_BOTTOM_MID, 0, -(PAGER_H - 18) / 2);
    refresh();
    return parent;
}

void probe_setup_page_screen(int screen)
{
    setup.screen = CLAMP(screen, 0, SETUP_SCREENS - 1);
    setup.dirty = true;
}

void probe_setup_page_update(const struct ui_view* v)
{
    if (!setup.dirty && setup.editing == v->setup_edit &&
        memcmp(&setup.ini, &v->machine.probe, sizeof(setup.ini)) == 0) {
        return;
    }
    setup.dirty = false;
    setup.ini = v->machine.probe;
    setup.editing = v->setup_edit;
    refresh();
    for (int i = 0; i < SETUP_ROWS_PER_SCREEN; i++) {
        lv_obj_align_to(
            setup.tags[i],
            setup.values_text[i],
            LV_ALIGN_OUT_LEFT_MID,
            -6,
            0);
    }
}
