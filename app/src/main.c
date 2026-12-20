#include <lvgl.h>
#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/drivers/led.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "input.h"
#include "ui.h"

LOG_MODULE_REGISTER(znc_pendant, LOG_LEVEL_INF);

#define LOOP_MS 5

void screenshots_run(void);

static void backlight_on(void)
{
#if DT_NODE_EXISTS(DT_ALIAS(backlight))
    const struct device* const leds =
        DEVICE_DT_GET(DT_PARENT(DT_ALIAS(backlight)));

    if (device_is_ready(leds)) {
        led_on(leds, DT_NODE_CHILD_IDX(DT_ALIAS(backlight)));
    }
#endif
}

int main(void)
{
    const struct device* const display =
        DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

    if (!device_is_ready(display)) {
        LOG_ERR("display not ready");
        return 0;
    }

    ui_init();
    input_init();
    lv_timer_handler();
    display_blanking_off(display);
    backlight_on();
    LOG_INF("ZNC pendant up");

    if (IS_ENABLED(CONFIG_APP_SCREENSHOTS)) {
        screenshots_run();
    }

    while (true) {
        ui_update();
        lv_timer_handler();
        k_msleep(LOOP_MS);
    }

    return 0;
}
