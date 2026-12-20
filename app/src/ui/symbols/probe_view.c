#include "probe_view.h"

#include <stdlib.h>

#include "bus/bus.h"
#include "draw.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#define STOCK_X 100
#define STOCK_Y 60
#define STOCK_Z 22
#define ORIGIN_X 41
#define ORIGIN_Y 134
#define CORNER_ALONG 26
#define REACH 14
#define DROP 14
#define LIFT 12
#define TOP_START 22
#define TOP_PROBE 12
#define DOT_R 6
#define START_R 3
#define HIT_R 4
#define PICK_R 40
#define C_FRONT lv_color_hex(0x23252a)
#define C_SIDE lv_color_hex(0x1b1d21)
#define C_TOP lv_color_hex(0x2e3137)

struct point3
{
    int32_t x;
    int32_t y;
    int32_t z;
};

struct view
{
    int target;
    probe_view_pick_cb pick;
};

static lv_point_t project(const lv_area_t* a, struct point3 p)
{
    return (lv_point_t){
        .x = a->x1 + ORIGIN_X + (p.x * 120 + p.y * 45) / 100,
        .y = a->y1 + ORIGIN_Y - (p.y * 65 + p.z * 145) / 100,
    };
}

static struct point3 target_point(int target)
{
    const int row = target / 3;
    const int col = target % 3;

    return (struct point3){
        .x = col * STOCK_X / 2,
        .y = (2 - row) * STOCK_Y / 2,
        .z = STOCK_Z,
    };
}

static void draw_stock(lv_layer_t* layer, const lv_area_t* a)
{
    const struct point3 front[4] = {
        {0, 0, 0},
        {STOCK_X, 0, 0},
        {STOCK_X, 0, STOCK_Z},
        {0, 0, STOCK_Z}};
    const struct point3 side[4] = {
        {STOCK_X, 0, 0},
        {STOCK_X, STOCK_Y, 0},
        {STOCK_X, STOCK_Y, STOCK_Z},
        {STOCK_X, 0, STOCK_Z}};
    const struct point3 top[4] = {
        {0, 0, STOCK_Z},
        {STOCK_X, 0, STOCK_Z},
        {STOCK_X, STOCK_Y, STOCK_Z},
        {0, STOCK_Y, STOCK_Z}};
    lv_point_t p[4];

    for (int i = 0; i < 4; i++) {
        p[i] = project(a, front[i]);
    }
    draw_quad(layer, p, C_FRONT, C_TX3);
    for (int i = 0; i < 4; i++) {
        p[i] = project(a, side[i]);
    }
    draw_quad(layer, p, C_SIDE, C_TX3);
    for (int i = 0; i < 4; i++) {
        p[i] = project(a, top[i]);
    }
    draw_quad(layer, p, C_TOP, C_TX2);
}

static void move(
    lv_layer_t* layer, const lv_area_t* a, struct point3 from, struct point3 to)
{
    draw_dashed(layer, project(a, from), project(a, to), C_ACC, 2);
}

static void touch(
    lv_layer_t* layer,
    const lv_area_t* a,
    struct point3 from,
    struct point3 hit)
{
    const lv_point_t h = project(a, hit);

    draw_line(layer, project(a, from), h, C_WARN, 2);
    draw_dot(layer, h, HIT_R, C_WARN, C_WARN, 0);
}

static void path_corner(
    lv_layer_t* layer,
    const lv_area_t* a,
    struct point3 c,
    int32_t sx,
    int32_t sy)
{
    const struct point3 home = {
        c.x + sx * REACH,
        c.y + sy * REACH,
        STOCK_Z + LIFT};
    const struct point3 over[2] = {
        {c.x + sx * REACH, c.y - sy * CORNER_ALONG, STOCK_Z + LIFT},
        {c.x - sx * CORNER_ALONG, c.y + sy * REACH, STOCK_Z + LIFT},
    };
    const struct point3 hit[2] = {
        {c.x, c.y - sy * CORNER_ALONG, STOCK_Z - DROP},
        {c.x - sx * CORNER_ALONG, c.y, STOCK_Z - DROP},
    };

    draw_dot(layer, project(a, home), START_R, C_ACC, C_ACC, 0);
    for (int i = 0; i < 2; i++) {
        const struct point3 down = {over[i].x, over[i].y, STOCK_Z - DROP};

        move(layer, a, home, over[i]);
        move(layer, a, over[i], down);
        touch(layer, a, down, hit[i]);
    }
}

static void path_edge(
    lv_layer_t* layer,
    const lv_area_t* a,
    struct point3 c,
    int32_t dx,
    int32_t dy)
{
    const struct point3 start = {
        c.x + dx * REACH,
        c.y + dy * REACH,
        STOCK_Z + LIFT};
    const struct point3 down = {start.x, start.y, STOCK_Z - DROP};

    draw_dot(layer, project(a, start), START_R, C_ACC, C_ACC, 0);
    move(layer, a, start, down);
    touch(layer, a, down, (struct point3){c.x, c.y, STOCK_Z - DROP});
}

static void path_top(lv_layer_t* layer, const lv_area_t* a, struct point3 c)
{
    const struct point3 start = {c.x, c.y, STOCK_Z + TOP_START};
    const struct point3 probe = {c.x, c.y, STOCK_Z + TOP_PROBE};

    draw_dot(layer, project(a, start), START_R, C_ACC, C_ACC, 0);
    move(layer, a, start, probe);
    touch(layer, a, probe, c);
}

static void draw_path(lv_layer_t* layer, const lv_area_t* a, int target)
{
    const struct point3 c = target_point(target);
    const int row = target / 3;
    const int col = target % 3;
    const int32_t dx = col - 1;
    const int32_t dy = 1 - row;

    if (target == PROBE_TOP) {
        path_top(layer, a, c);
    } else if (dx != 0 && dy != 0) {
        path_corner(layer, a, c, dx, dy);
    } else {
        path_edge(layer, a, c, dx, dy);
    }
}

static void draw_cb(lv_event_t* e)
{
    lv_obj_t* obj = lv_event_get_target_obj(e);
    lv_layer_t* layer = lv_event_get_layer(e);
    const struct view* v = lv_obj_get_user_data(obj);
    lv_area_t a;

    lv_obj_get_coords(obj, &a);
    draw_stock(layer, &a);
    for (int i = 0; i < PROBE_TARGET_COUNT; i++) {
        if (i != v->target) {
            draw_dot(
                layer,
                project(&a, target_point(i)),
                DOT_R,
                C_S2,
                C_EDGE,
                2);
        }
    }
    if (v->target != PROBE_VIEW_NONE) {
        draw_dot(
            layer,
            project(&a, target_point(v->target)),
            DOT_R,
            C_ACC_FILL,
            C_WHITE,
            2);
        draw_path(layer, &a, v->target);
    }
}

static void click_cb(lv_event_t* e)
{
    lv_obj_t* obj = lv_event_get_target_obj(e);
    const struct view* v = lv_obj_get_user_data(obj);
    lv_point_t tap;
    lv_area_t a;
    int best = PROBE_VIEW_NONE;
    int32_t best_d = PICK_R * PICK_R;

    lv_indev_get_point(lv_indev_active(), &tap);
    lv_obj_get_coords(obj, &a);
    for (int i = 0; i < PROBE_TARGET_COUNT; i++) {
        const lv_point_t p = project(&a, target_point(i));
        const int32_t dx = p.x - tap.x;
        const int32_t dy = p.y - tap.y;
        const int32_t d = dx * dx + dy * dy;

        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    if (best != PROBE_VIEW_NONE) {
        v->pick(best);
    }
}

lv_obj_t* probe_view_create(
    lv_obj_t* parent,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    probe_view_pick_cb pick)
{
    static struct view state = {.target = PROBE_VIEW_NONE};
    lv_obj_t* obj = ui_box(parent, x, y, w, h);

    state.pick = pick;
    lv_obj_set_user_data(obj, &state);
    lv_obj_set_clickable(obj, true);
    lv_obj_add_event_cb(obj, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(obj, click_cb, LV_EVENT_CLICKED, NULL);
    return obj;
}

void probe_view_set(lv_obj_t* view, int target)
{
    struct view* v = lv_obj_get_user_data(view);

    v->target = target;
    lv_obj_invalidate(view);
}
