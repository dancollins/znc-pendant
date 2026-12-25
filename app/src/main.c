#include <lvgl.h>
#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "comms/comms.h"
#include "input/input.h"
#include "screen.h"
#include "ui/ui.h"

LOG_MODULE_REGISTER(znc_pendant, LOG_LEVEL_INF);

void screenshots_run(void);

int main(void)
{
    const struct device* const display =
        DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

    if (!device_is_ready(display)) {
        LOG_ERR("display not ready");
        return 0;
    }

    input_init();
    ui_init();
    comms_start();
    lv_timer_handler();
    screen_on();
    LOG_INF("ZNC pendant up");

    if (IS_ENABLED(CONFIG_APP_SCREENSHOTS)) {
        screenshots_run();
    }

    ui_run();
    return 0;
}
