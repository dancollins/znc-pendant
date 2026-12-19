#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/drivers/led.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>

LOG_MODULE_REGISTER(znc_pendant, LOG_LEVEL_INF);

static const struct device* const display =
    DEVICE_DT_GET(DT_CHOSEN(zephyr_display));
static const struct device* const leds =
    DEVICE_DT_GET(DT_PARENT(DT_ALIAS(backlight)));

#define BACKLIGHT_IDX DT_NODE_CHILD_IDX(DT_ALIAS(backlight))

#if !defined(CONFIG_APP_TOUCH_RAW)
static void touch_cb(struct input_event* evt, void* user_data)
{
    static int x, y;

    ARG_UNUSED(user_data);

    if (evt->code == INPUT_ABS_X) {
        x = evt->value;
    } else if (evt->code == INPUT_ABS_Y) {
        y = evt->value;
    } else if (evt->code == INPUT_BTN_TOUCH) {
        LOG_INF("touch %s at %d,%d", evt->value ? "down" : "up", x, y);
    }
}
INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(DT_CHOSEN(zephyr_touch)), touch_cb, NULL);
#endif

static void fill_rect(
    uint16_t x,
    uint16_t y,
    uint16_t w,
    uint16_t h,
    uint16_t colour,
    enum display_pixel_format fmt)
{
    static uint16_t line[320];
    const struct display_buffer_descriptor desc = {
        .buf_size = w * sizeof(line[0]),
        .width = w,
        .height = 1,
        .pitch = w,
    };

    for (uint16_t i = 0; i < w; i++) {
        line[i] =
            (fmt == PIXEL_FORMAT_RGB_565X) ? sys_cpu_to_be16(colour) : colour;
    }

    for (uint16_t row = y; row < y + h; row++) {
        display_write(display, x, row, &desc, line);
    }
}

static void draw_test_pattern(void)
{
    struct display_capabilities caps;

    display_get_capabilities(display, &caps);

    const uint16_t w = caps.x_resolution;
    const uint16_t h = caps.y_resolution;
    const uint16_t band = h / 4;
    const enum display_pixel_format fmt = caps.current_pixel_format;

    fill_rect(0, 0, w, band, 0xF800, fmt);
    fill_rect(0, band, w, band, 0x07E0, fmt);
    fill_rect(0, 2 * band, w, band, 0x001F, fmt);
    fill_rect(0, 3 * band, w, h - 3 * band, 0x0000, fmt);
    fill_rect(0, 0, 40, 40, 0xFFFF, fmt);

    LOG_INF("display %ux%u fmt 0x%x", w, h, fmt);
}

int main(void)
{
    if (!device_is_ready(display) || !device_is_ready(leds)) {
        LOG_ERR("device not ready");
        return 0;
    }

    draw_test_pattern();
    display_blanking_off(display);
    led_on(leds, BACKLIGHT_IDX);

    LOG_INF("ZNC pendant up");

    static const uint16_t targets[][2] = {
        {20, 20},
        {220, 20},
        {20, 300},
        {220, 300},
        {120, 160},
    };
    struct display_capabilities caps;

    display_get_capabilities(display, &caps);
    k_msleep(2000);
    fill_rect(
        0,
        0,
        caps.x_resolution,
        caps.y_resolution,
        0x0000,
        caps.current_pixel_format);
    for (size_t i = 0; i < ARRAY_SIZE(targets); i++) {
        fill_rect(
            targets[i][0] - 10,
            targets[i][1],
            21,
            1,
            0xFFFF,
            caps.current_pixel_format);
        fill_rect(
            targets[i][0],
            targets[i][1] - 10,
            1,
            21,
            0xFFFF,
            caps.current_pixel_format);
        LOG_INF("target %zu at %u,%u", i, targets[i][0], targets[i][1]);
    }

    return 0;
}
