#include "probe_view.h"

#include "bus/bus.h"
#include "draw.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#define SCALE 120
#define ORIGIN_X 24
#define ORIGIN_Y 132
#define STOCK_X 100
#define STOCK_Z 22
#define OUT_Y 60
#define IN_Y 76
#define POCKET_X0 14
#define POCKET_X1 86
#define POCKET_Y0 12
#define POCKET_Y1 64
#define POCKET_Z 16
#define CORNER_ALONG 22
#define IN_ALONG 14
#define REACH 14
#define IN_REACH 9
#define DROP 14
#define IN_DROP 10
#define LIFT 12
#define TOP_START 22
#define TOP_PROBE 12
#define DOT_R 7
#define START_R 3
#define HIT_R 4
#define C_FRONT lv_color_hex(0x23252a)
#define C_SIDE lv_color_hex(0x1b1d21)
#define C_TOP lv_color_hex(0x2e3137)
#define C_FLOOR lv_color_hex(0x16171a)
#define C_WALL lv_color_hex(0x1f2125)

struct point3
{
    int32_t x;
    int32_t y;
    int32_t z;
};

struct view
{
    enum probe_view_kind kind;
    int target;
    probe_view_pick_cb pick;
};

static lv_point_t project(const lv_area_t* a, struct point3 p)
{
    return (lv_point_t){
        .x = a->x1 + ORIGIN_X + (p.x * 120 + p.y * 45) * SCALE / 10000,
        .y = a->y1 + ORIGIN_Y - (p.y * 65 + p.z * 145) * SCALE / 10000,
    };
}

static int32_t stock_y(enum probe_view_kind kind)
{
    return kind == PROBE_VIEW_INSIDE ? IN_Y : OUT_Y;
}

static struct point3 target_point(enum probe_view_kind kind, int target)
{
    const int row = target / 3;
    const int col = target % 3;

    if (kind == PROBE_VIEW_INSIDE) {
        if (target == PROBE_TOP) {
            return (struct point3){
                (POCKET_X0 + POCKET_X1) / 2,
                (POCKET_Y0 + POCKET_Y1) / 2,
                STOCK_Z - POCKET_Z};
        }
        return (struct point3){
            .x = POCKET_X0 + col * (POCKET_X1 - POCKET_X0) / 2,
            .y = POCKET_Y0 + (2 - row) * (POCKET_Y1 - POCKET_Y0) / 2,
            .z = STOCK_Z,
        };
    }
    return (struct point3){
        .x = col * STOCK_X / 2,
        .y = (2 - row) * OUT_Y / 2,
        .z = STOCK_Z,
    };
}

static void quad(
    lv_layer_t* layer,
    const lv_area_t* a,
    const struct point3* q,
    lv_color_t fill,
    lv_color_t edge)
{
    lv_point_t p[4];

    for (int i = 0; i < 4; i++) {
        p[i] = project(a, q[i]);
    }
    draw_quad(layer, p, fill, edge);
}

static void draw_block(lv_layer_t* layer, const lv_area_t* a, int32_t sy)
{
    const struct point3 front[4] = {
        {0, 0, 0},
        {STOCK_X, 0, 0},
        {STOCK_X, 0, STOCK_Z},
        {0, 0, STOCK_Z}};
    const struct point3 side[4] = {
        {STOCK_X, 0, 0},
        {STOCK_X, sy, 0},
        {STOCK_X, sy, STOCK_Z},
        {STOCK_X, 0, STOCK_Z}};

    quad(layer, a, front, C_FRONT, C_TX3);
    quad(layer, a, side, C_SIDE, C_TX3);
}

static void draw_top(lv_layer_t* layer, const lv_area_t* a, int32_t sy)
{
    const struct point3 top[4] = {
        {0, 0, STOCK_Z},
        {STOCK_X, 0, STOCK_Z},
        {STOCK_X, sy, STOCK_Z},
        {0, sy, STOCK_Z}};

    quad(layer, a, top, C_TOP, C_TX2);
}

static void draw_pocket(lv_layer_t* layer, const lv_area_t* a)
{
    const int32_t z0 = STOCK_Z;
    const int32_t z1 = STOCK_Z - POCKET_Z;
    const struct point3 floor[4] = {
        {POCKET_X0, POCKET_Y0, z1},
        {POCKET_X1, POCKET_Y0, z1},
        {POCKET_X1, POCKET_Y1, z1},
        {POCKET_X0, POCKET_Y1, z1}};
    const struct point3 back[4] = {
        {POCKET_X0, POCKET_Y1, z1},
        {POCKET_X1, POCKET_Y1, z1},
        {POCKET_X1, POCKET_Y1, z0},
        {POCKET_X0, POCKET_Y1, z0}};
    const struct point3 left[4] = {
        {POCKET_X0, POCKET_Y0, z1},
        {POCKET_X0, POCKET_Y1, z1},
        {POCKET_X0, POCKET_Y1, z0},
        {POCKET_X0, POCKET_Y0, z0}};
    const int32_t x0 = POCKET_X0;
    const int32_t x1 = POCKET_X1;
    const int32_t y0 = POCKET_Y0;
    const int32_t y1 = POCKET_Y1;
    const struct point3 rim[4][4] = {
        {{0, 0, z0}, {STOCK_X, 0, z0}, {STOCK_X, y0, z0}, {0, y0, z0}},
        {{0, y1, z0}, {STOCK_X, y1, z0}, {STOCK_X, IN_Y, z0}, {0, IN_Y, z0}},
        {{0, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {0, y1, z0}},
        {{x1, y0, z0}, {STOCK_X, y0, z0}, {STOCK_X, y1, z0}, {x1, y1, z0}},
    };

    quad(layer, a, floor, C_FLOOR, C_TX3);
    quad(layer, a, back, C_WALL, C_TX3);
    quad(layer, a, left, C_WALL, C_TX3);
    for (int i = 0; i < 4; i++) {
        quad(layer, a, rim[i], C_TOP, C_TOP);
    }
}

static void draw_stock(
    lv_layer_t* layer, const lv_area_t* a, enum probe_view_kind kind)
{
    const int32_t sy = stock_y(kind);

    draw_block(layer, a, sy);
    if (kind == PROBE_VIEW_INSIDE) {
        draw_pocket(layer, a);
        const struct point3 outline[4] = {
            {POCKET_X0, POCKET_Y0, STOCK_Z},
            {POCKET_X1, POCKET_Y0, STOCK_Z},
            {POCKET_X1, POCKET_Y1, STOCK_Z},
            {POCKET_X0, POCKET_Y1, STOCK_Z}};
        const struct point3 edge[4] = {
            {0, 0, STOCK_Z},
            {STOCK_X, 0, STOCK_Z},
            {STOCK_X, sy, STOCK_Z},
            {0, sy, STOCK_Z}};

        for (int i = 0; i < 4; i++) {
            draw_line(
                layer,
                project(a, outline[i]),
                project(a, outline[(i + 1) % 4]),
                C_TX2,
                1);
            draw_line(
                layer,
                project(a, edge[i]),
                project(a, edge[(i + 1) % 4]),
                C_TX2,
                1);
        }
        return;
    }
    draw_top(layer, a, sy);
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

static void path_corner_in(
    lv_layer_t* layer,
    const lv_area_t* a,
    struct point3 c,
    int32_t sx,
    int32_t sy)
{
    const struct point3 home = {c.x, c.y, STOCK_Z + LIFT};
    const struct point3 over[2] = {
        {c.x - sx * IN_REACH, c.y - sy * IN_ALONG, STOCK_Z + LIFT},
        {c.x - sx * IN_ALONG, c.y - sy * IN_REACH, STOCK_Z + LIFT},
    };
    const struct point3 hit[2] = {
        {c.x, c.y - sy * IN_ALONG, STOCK_Z - IN_DROP},
        {c.x - sx * IN_ALONG, c.y, STOCK_Z - IN_DROP},
    };

    draw_dot(layer, project(a, home), START_R, C_ACC, C_ACC, 0);
    for (int i = 0; i < 2; i++) {
        const struct point3 down = {over[i].x, over[i].y, STOCK_Z - IN_DROP};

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
    int32_t dy,
    bool inside)
{
    const int32_t reach = inside ? -IN_REACH : REACH;
    const int32_t drop = inside ? IN_DROP : DROP;
    const struct point3 start = {
        c.x + dx * reach,
        c.y + dy * reach,
        STOCK_Z + LIFT};
    const struct point3 down = {start.x, start.y, STOCK_Z - drop};

    draw_dot(layer, project(a, start), START_R, C_ACC, C_ACC, 0);
    move(layer, a, start, down);
    touch(layer, a, down, (struct point3){c.x, c.y, STOCK_Z - drop});
}

static void path_top(lv_layer_t* layer, const lv_area_t* a, struct point3 c)
{
    const struct point3 start = {c.x, c.y, STOCK_Z + TOP_START};
    const struct point3 probe = {c.x, c.y, c.z + TOP_PROBE};

    draw_dot(layer, project(a, start), START_R, C_ACC, C_ACC, 0);
    move(layer, a, start, probe);
    touch(layer, a, probe, c);
}

static void draw_path(
    lv_layer_t* layer,
    const lv_area_t* a,
    enum probe_view_kind kind,
    int target)
{
    const struct point3 c = target_point(kind, target);
    const int32_t dx = target % 3 - 1;
    const int32_t dy = 1 - target / 3;
    const bool inside = kind == PROBE_VIEW_INSIDE;

    if (target == PROBE_TOP) {
        path_top(layer, a, c);
    } else if (dx != 0 && dy != 0) {
        if (inside) {
            path_corner_in(layer, a, c, dx, dy);
        } else {
            path_corner(layer, a, c, dx, dy);
        }
    } else {
        path_edge(layer, a, c, dx, dy, inside);
    }
}

static bool shows(const struct view* v, int target)
{
    return v->kind != PROBE_VIEW_TOP || target == PROBE_TOP;
}

static void draw_cb(lv_event_t* e)
{
    lv_obj_t* obj = lv_event_get_target_obj(e);
    lv_layer_t* layer = lv_event_get_layer(e);
    const struct view* v = lv_obj_get_user_data(obj);
    lv_area_t a;

    lv_obj_get_coords(obj, &a);
    draw_stock(layer, &a, v->kind);
    for (int i = 0; i < PROBE_GRID_COUNT; i++) {
        if (i != v->target && shows(v, i)) {
            draw_dot(
                layer,
                project(&a, target_point(v->kind, i)),
                DOT_R,
                C_S2,
                C_EDGE,
                2);
        }
    }
    if (v->target != PROBE_VIEW_NONE) {
        draw_dot(
            layer,
            project(&a, target_point(v->kind, v->target)),
            DOT_R,
            C_ACC_FILL,
            C_WHITE,
            2);
        draw_path(layer, &a, v->kind, v->target);
    }
}

static void click_cb(lv_event_t* e)
{
    lv_obj_t* obj = lv_event_get_target_obj(e);
    const struct view* v = lv_obj_get_user_data(obj);
    lv_point_t tap;
    lv_area_t a;
    int best = PROBE_VIEW_NONE;
    int32_t best_d = INT32_MAX;

    if (v->kind == PROBE_VIEW_TOP) {
        return;
    }
    lv_indev_get_point(lv_indev_active(), &tap);
    lv_obj_get_coords(obj, &a);
    for (int i = 0; i < PROBE_GRID_COUNT; i++) {
        const lv_point_t p = project(&a, target_point(v->kind, i));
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

void probe_view_set(lv_obj_t* view, enum probe_view_kind kind, int target)
{
    struct view* v = lv_obj_get_user_data(view);

    v->kind = kind;
    v->target = target;
    lv_obj_invalidate(view);
}
