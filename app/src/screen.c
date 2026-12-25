#include "screen.h"

#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/drivers/led.h>

static void backlight(bool on)
{
#if DT_NODE_EXISTS(DT_ALIAS(backlight))
    const struct device* const leds =
        DEVICE_DT_GET(DT_PARENT(DT_ALIAS(backlight)));
    const uint32_t led = DT_NODE_CHILD_IDX(DT_ALIAS(backlight));

    if (!device_is_ready(leds)) {
        return;
    }
    if (on) {
        led_on(leds, led);
    } else {
        led_off(leds, led);
    }
#else
    ARG_UNUSED(on);
#endif
}

void screen_on(void)
{
    display_blanking_off(DEVICE_DT_GET(DT_CHOSEN(zephyr_display)));
    backlight(true);
}

void screen_off(void)
{
    backlight(false);
    display_blanking_on(DEVICE_DT_GET(DT_CHOSEN(zephyr_display)));
}
