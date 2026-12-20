#include "draw.h"

#include <math.h>
#include <zephyr/sys/util.h>

#define DASH 4
#define HEAD_LEN 7.0f
#define HEAD_SPREAD 0.45f

static lv_point_precise_t precise(lv_point_t p)
{
    return (lv_point_precise_t){.x = p.x, .y = p.y};
}

void draw_line(
    lv_layer_t* layer,
    lv_point_t a,
    lv_point_t b,
    lv_color_t color,
    int32_t width)
{
    lv_draw_line_dsc_t dsc;

    lv_draw_line_dsc_init(&dsc);
    dsc.p1 = precise(a);
    dsc.p2 = precise(b);
    dsc.color = color;
    dsc.width = width;
    dsc.round_start = 1;
    dsc.round_end = 1;
    lv_draw_line(layer, &dsc);
}

void draw_dashed(
    lv_layer_t* layer,
    lv_point_t a,
    lv_point_t b,
    lv_color_t color,
    int32_t width)
{
    const int32_t dx = b.x - a.x;
    const int32_t dy = b.y - a.y;
    const int32_t len = (int32_t)sqrtf((float)(dx * dx + dy * dy));
    const int32_t n = MAX(1, len / DASH);

    for (int32_t i = 0; i < n; i += 2) {
        const int32_t j = MIN(i + 1, n);
        const lv_point_t s = {a.x + dx * i / n, a.y + dy * i / n};
        const lv_point_t e = {a.x + dx * j / n, a.y + dy * j / n};

        draw_line(layer, s, e, color, width);
    }
}

void draw_arrow(
    lv_layer_t* layer,
    lv_point_t a,
    lv_point_t b,
    lv_color_t color,
    int32_t width)
{
    const float ang = atan2f((float)(b.y - a.y), (float)(b.x - a.x));
    lv_draw_triangle_dsc_t head;

    draw_line(layer, a, b, color, width);
    lv_draw_triangle_dsc_init(&head);
    head.color = color;
    head.p[0] = precise(b);
    head.p[1] = (lv_point_precise_t){
        .x = b.x - (int32_t)lroundf(HEAD_LEN * cosf(ang - HEAD_SPREAD)),
        .y = b.y - (int32_t)lroundf(HEAD_LEN * sinf(ang - HEAD_SPREAD)),
    };
    head.p[2] = (lv_point_precise_t){
        .x = b.x - (int32_t)lroundf(HEAD_LEN * cosf(ang + HEAD_SPREAD)),
        .y = b.y - (int32_t)lroundf(HEAD_LEN * sinf(ang + HEAD_SPREAD)),
    };
    lv_draw_triangle(layer, &head);
}

void draw_dot(
    lv_layer_t* layer,
    lv_point_t c,
    int32_t r,
    lv_color_t fill,
    lv_color_t border,
    int32_t border_w)
{
    const lv_area_t area = {c.x - r, c.y - r, c.x + r, c.y + r};
    lv_draw_rect_dsc_t dsc;

    lv_draw_rect_dsc_init(&dsc);
    dsc.radius = LV_RADIUS_CIRCLE;
    dsc.bg_color = fill;
    dsc.border_color = border;
    dsc.border_width = border_w;
    lv_draw_rect(layer, &dsc, &area);
}

void draw_quad(
    lv_layer_t* layer, const lv_point_t* p, lv_color_t fill, lv_color_t edge)
{
    lv_draw_triangle_dsc_t tri;

    lv_draw_triangle_dsc_init(&tri);
    tri.color = fill;
    tri.p[0] = precise(p[0]);
    tri.p[1] = precise(p[1]);
    tri.p[2] = precise(p[2]);
    lv_draw_triangle(layer, &tri);
    tri.p[1] = precise(p[2]);
    tri.p[2] = precise(p[3]);
    lv_draw_triangle(layer, &tri);
    for (int i = 0; i < 4; i++) {
        draw_line(layer, p[i], p[(i + 1) % 4], edge, 1);
    }
}
