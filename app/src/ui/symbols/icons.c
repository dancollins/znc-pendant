#include "icons.h"

#include "draw.h"
#include "ui/widgets.h"

#define GRID_CELL 8
#define GRID_GAP 3
#define GRID_RADIUS 2
#define CHEVRON_W 6
#define CHEVRON_H 6

static void draw_grid(lv_layer_t* layer, const lv_area_t* a, lv_color_t color)
{
    const int32_t span = 2 * GRID_CELL + GRID_GAP;
    const int32_t x0 = (a->x1 + a->x2 + 1 - span) / 2;
    const int32_t y0 = (a->y1 + a->y2 + 1 - span) / 2;
    lv_draw_rect_dsc_t dsc;

    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = color;
    dsc.bg_opa = LV_OPA_COVER;
    dsc.radius = GRID_RADIUS;
    for (int i = 0; i < 4; i++) {
        const int32_t x = x0 + (i % 2) * (GRID_CELL + GRID_GAP);
        const int32_t y = y0 + (i / 2) * (GRID_CELL + GRID_GAP);
        const lv_area_t cell = {x, y, x + GRID_CELL - 1, y + GRID_CELL - 1};

        lv_draw_rect(layer, &dsc, &cell);
    }
}

static void draw_up(lv_layer_t* layer, const lv_area_t* a, lv_color_t color)
{
    const int32_t x = (a->x1 + a->x2) / 2;

    draw_arrow(
        layer,
        (lv_point_t){x, a->y2 - 2},
        (lv_point_t){x, a->y1 + 2},
        color,
        2);
}

static void draw_chevron(
    lv_layer_t* layer, const lv_area_t* a, lv_color_t color, bool left)
{
    const int32_t cx = (a->x1 + a->x2) / 2;
    const int32_t cy = (a->y1 + a->y2) / 2;
    const int32_t dx = left ? CHEVRON_W : -CHEVRON_W;
    const lv_point_t tip = {cx - dx / 2, cy};

    draw_line(layer, (lv_point_t){cx + dx / 2, cy - CHEVRON_H}, tip, color, 2);
    draw_line(layer, tip, (lv_point_t){cx + dx / 2, cy + CHEVRON_H}, color, 2);
}

static void draw_cb(lv_event_t* e)
{
    lv_obj_t* obj = lv_event_get_target_obj(e);
    const enum icon_kind kind =
        (enum icon_kind)(uintptr_t)lv_event_get_user_data(e);
    const lv_color_t color = lv_obj_get_style_text_color(obj, 0);
    lv_area_t a;

    lv_obj_get_coords(obj, &a);
    if (kind == ICON_GRID) {
        draw_grid(lv_event_get_layer(e), &a, color);
    } else if (kind == ICON_CHEVRON_LEFT || kind == ICON_CHEVRON_RIGHT) {
        draw_chevron(
            lv_event_get_layer(e),
            &a,
            color,
            kind == ICON_CHEVRON_LEFT);
    } else {
        draw_up(lv_event_get_layer(e), &a, color);
    }
}

lv_obj_t* icon_create(lv_obj_t* parent, enum icon_kind kind)
{
    lv_obj_t* obj = ui_box(parent, 0, 0, ICON_SIZE, ICON_SIZE);

    lv_obj_add_event_cb(
        obj,
        draw_cb,
        LV_EVENT_DRAW_MAIN,
        (void*)(uintptr_t)kind);
    return obj;
}

void icon_set_color(lv_obj_t* icon, lv_color_t color)
{
    lv_obj_set_style_text_color(icon, color, 0);
}
