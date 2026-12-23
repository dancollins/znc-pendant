#include "probe_plan.h"

#include "draw.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#define STOCK_W 150
#define STOCK_H 84
#define ANGLE_H 60
#define ROUND_R 30
#define REACH 18
#define WEB_W 44
#define SLOT_GAP 64
#define WALL_W 44
#define PIN_R 22
#define HIT_R 4
#define CENTRE_R 5
#define FACE_W 4
#define POINT_OFF 12
#define ARROW_OFF 22
#define C_PLAN_TOP lv_color_hex(0x2e3137)
#define C_PLAN_LOW lv_color_hex(0x16171a)

struct plan
{
    enum probe_plan_kind kind;
    int sel;
    bool reverse;
    probe_plan_pick_cb pick;
};

static void rect(
    lv_layer_t* layer,
    int32_t x1,
    int32_t y1,
    int32_t x2,
    int32_t y2,
    lv_color_t fill,
    lv_color_t edge)
{
    const lv_area_t area = {x1, y1, x2, y2};
    lv_draw_rect_dsc_t dsc;

    lv_draw_rect_dsc_init(&dsc);
    dsc.radius = 3;
    dsc.bg_color = fill;
    dsc.bg_opa = LV_OPA_COVER;
    dsc.border_color = edge;
    dsc.border_width = 1;
    lv_draw_rect(layer, &dsc, &area);
}

static void hit(lv_layer_t* layer, lv_point_t from, lv_point_t to)
{
    draw_line(layer, from, to, C_WARN, 2);
    draw_dot(layer, to, HIT_R, C_WARN, C_WARN, 0);
}

static void centre(lv_layer_t* layer, lv_point_t c)
{
    draw_dot(layer, c, CENTRE_R, C_ACC_FILL, C_WHITE, 2);
}

static void draw_round(lv_layer_t* layer, lv_point_t c, bool boss)
{
    static const int32_t dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

    rect(
        layer,
        c.x - STOCK_W / 2,
        c.y - STOCK_H / 2 - 8,
        c.x + STOCK_W / 2,
        c.y + STOCK_H / 2 + 8,
        boss ? C_PLAN_LOW : C_PLAN_TOP,
        C_TX3);
    draw_dot(layer, c, ROUND_R, boss ? C_PLAN_TOP : C_BG, C_TX2, 2);
    for (int i = 0; i < 4; i++) {
        const lv_point_t face = {
            c.x + dirs[i][0] * ROUND_R,
            c.y + dirs[i][1] * ROUND_R};
        const lv_point_t out = {
            c.x + dirs[i][0] * (ROUND_R + REACH),
            c.y + dirs[i][1] * (ROUND_R + REACH)};

        hit(layer, boss ? out : c, face);
    }
    centre(layer, c);
}

static void draw_web(lv_layer_t* layer, lv_point_t c, int32_t half, int axis)
{
    const int32_t hw = axis == 0 ? WEB_W / 2 : STOCK_W / 2;
    const int32_t hh = axis == 0 ? half : half - REACH - 6;

    rect(layer, c.x - hw, c.y - hh, c.x + hw, c.y + hh, C_PLAN_TOP, C_TX2);
    for (int s = -1; s <= 1; s += 2) {
        if (axis == 0) {
            hit(layer,
                (lv_point_t){c.x + s * (hw + REACH + 6), c.y},
                (lv_point_t){c.x + s * hw, c.y});
        } else {
            hit(layer,
                (lv_point_t){c.x, c.y + s * (hh + REACH)},
                (lv_point_t){c.x, c.y + s * hh});
        }
    }
    centre(layer, c);
}

static void draw_slot(lv_layer_t* layer, lv_point_t c, int32_t half, int axis)
{
    const int32_t gap = axis == 0 ? SLOT_GAP / 2 : half / 2;

    for (int s = -1; s <= 1; s += 2) {
        if (axis == 0) {
            const int32_t x = c.x + s * gap;

            rect(
                layer,
                s < 0 ? x - WALL_W : x,
                c.y - half,
                s < 0 ? x : x + WALL_W,
                c.y + half,
                C_PLAN_TOP,
                C_TX2);
            hit(layer, c, (lv_point_t){x, c.y});
        } else {
            const int32_t y = c.y + s * gap;

            rect(
                layer,
                c.x - STOCK_W / 2,
                s < 0 ? c.y - half : y,
                c.x + STOCK_W / 2,
                s < 0 ? y : c.y + half,
                C_PLAN_TOP,
                C_TX2);
            hit(layer, c, (lv_point_t){c.x, y});
        }
    }
    centre(layer, c);
}

static void face_line(lv_point_t c, int face, lv_point_t* a, lv_point_t* b)
{
    const int32_t x1 = c.x - STOCK_W / 2;
    const int32_t x2 = c.x + STOCK_W / 2;
    const int32_t y1 = c.y - ANGLE_H / 2;
    const int32_t y2 = c.y + ANGLE_H / 2;

    switch (face) {
        case PROBE_FACE_FRONT:
            *a = (lv_point_t){x1, y2};
            *b = (lv_point_t){x2, y2};
            break;
        case PROBE_FACE_LEFT:
            *a = (lv_point_t){x1, y2};
            *b = (lv_point_t){x1, y1};
            break;
        case PROBE_FACE_BACK:
            *a = (lv_point_t){x1, y1};
            *b = (lv_point_t){x2, y1};
            break;
        default:
            *a = (lv_point_t){x2, y2};
            *b = (lv_point_t){x2, y1};
            break;
    }
}

static void draw_points(lv_layer_t* layer, lv_point_t c, int face, bool reverse)
{
    lv_point_t a;
    lv_point_t b;
    const int32_t ox[PROBE_FACE_COUNT] = {0, -1, 0, 1};
    const int32_t oy[PROBE_FACE_COUNT] = {1, 0, -1, 0};

    face_line(c, face, &a, &b);
    for (int i = 0; i < 3; i++) {
        const int32_t t = 1 + 2 * i;
        const lv_point_t p = {
            a.x + (b.x - a.x) * t / 6 + ox[face] * POINT_OFF,
            a.y + (b.y - a.y) * t / 6 + oy[face] * POINT_OFF};

        draw_dot(layer, p, HIT_R, C_WARN, C_WARN, 0);
    }
    const lv_point_t s = {
        a.x + (b.x - a.x) / 6 + ox[face] * ARROW_OFF,
        a.y + (b.y - a.y) / 6 + oy[face] * ARROW_OFF};
    const lv_point_t e = {
        a.x + (b.x - a.x) * 5 / 6 + ox[face] * ARROW_OFF,
        a.y + (b.y - a.y) * 5 / 6 + oy[face] * ARROW_OFF};

    draw_arrow(layer, reverse ? e : s, reverse ? s : e, C_TX3, 2);
}

static void draw_angle(lv_layer_t* layer, lv_point_t c, int sel, bool reverse)
{
    rect(
        layer,
        c.x - STOCK_W / 2,
        c.y - ANGLE_H / 2,
        c.x + STOCK_W / 2,
        c.y + ANGLE_H / 2,
        C_PLAN_TOP,
        C_TX3);
    for (int f = 0; f < PROBE_FACE_COUNT; f++) {
        lv_point_t a;
        lv_point_t b;

        face_line(c, f, &a, &b);
        draw_line(
            layer,
            a,
            b,
            f == sel ? C_ACC : C_EDGE,
            f == sel ? FACE_W : 2);
    }
    if (sel != PROBE_PLAN_NONE) {
        draw_points(layer, c, sel, reverse);
    }
}

static void draw_pin(lv_layer_t* layer, lv_point_t c)
{
    static const int32_t dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

    draw_dot(layer, c, PIN_R, C_PLAN_TOP, C_TX2, 2);
    for (int i = 0; i < 4; i++) {
        hit(layer,
            (lv_point_t){
                c.x + dirs[i][0] * (PIN_R + REACH + 8),
                c.y + dirs[i][1] * (PIN_R + REACH + 8)},
            (lv_point_t){c.x + dirs[i][0] * PIN_R, c.y + dirs[i][1] * PIN_R});
    }
}

static void draw_cb(lv_event_t* e)
{
    lv_obj_t* obj = lv_event_get_target_obj(e);
    lv_layer_t* layer = lv_event_get_layer(e);
    const struct plan* p = lv_obj_get_user_data(obj);
    lv_area_t a;

    lv_obj_get_coords(obj, &a);
    const lv_point_t c = {(a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2};
    const int32_t half = (a.y2 - a.y1) / 2 - 4;

    switch (p->kind) {
        case PROBE_PLAN_BOSS:
            draw_round(layer, c, true);
            break;
        case PROBE_PLAN_HOLE:
            draw_round(layer, c, false);
            break;
        case PROBE_PLAN_WEB:
            draw_web(layer, c, half, p->sel);
            break;
        case PROBE_PLAN_SLOT:
            draw_slot(layer, c, half, p->sel);
            break;
        case PROBE_PLAN_ANGLE:
            draw_angle(layer, c, p->sel, p->reverse);
            break;
        default:
            draw_pin(layer, c);
            break;
    }
}

static void click_cb(lv_event_t* e)
{
    lv_obj_t* obj = lv_event_get_target_obj(e);
    const struct plan* p = lv_obj_get_user_data(obj);
    lv_point_t tap;
    lv_area_t a;
    int best = PROBE_PLAN_NONE;
    int32_t best_d = INT32_MAX;

    if (p->kind != PROBE_PLAN_ANGLE) {
        return;
    }
    lv_indev_get_point(lv_indev_active(), &tap);
    lv_obj_get_coords(obj, &a);
    const lv_point_t c = {(a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2};

    for (int f = 0; f < PROBE_FACE_COUNT; f++) {
        lv_point_t s;
        lv_point_t t;

        face_line(c, f, &s, &t);
        const int32_t dx = (s.x + t.x) / 2 - tap.x;
        const int32_t dy = (s.y + t.y) / 2 - tap.y;
        const int32_t d = dx * dx + dy * dy;

        if (d < best_d) {
            best_d = d;
            best = f;
        }
    }
    p->pick(best);
}

lv_obj_t* probe_plan_create(
    lv_obj_t* parent,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    probe_plan_pick_cb pick)
{
    static struct plan state = {.sel = PROBE_PLAN_NONE};
    lv_obj_t* obj = ui_box(parent, x, y, w, h);

    state.pick = pick;
    lv_obj_set_user_data(obj, &state);
    lv_obj_set_clickable(obj, true);
    lv_obj_add_event_cb(obj, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(obj, click_cb, LV_EVENT_CLICKED, NULL);
    return obj;
}

void probe_plan_set(
    lv_obj_t* plan, enum probe_plan_kind kind, int sel, bool reverse)
{
    struct plan* p = lv_obj_get_user_data(plan);

    p->kind = kind;
    p->sel = sel;
    p->reverse = reverse;
    lv_obj_invalidate(plan);
}
