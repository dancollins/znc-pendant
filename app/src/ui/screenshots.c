#include <lvgl.h>
#include <nsi_main.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/base64.h>
#include <zephyr/sys/printk.h>

#include "bus/bus.h"
#include "comms/host_sim.h"
#include "input/input.h"
#include "ui.h"
#include "ui_internal.h"

#define CHUNK 48

static void settle(void)
{
    for (int i = 0; i < 4; i++) {
        ui_step();
        lv_timer_handler();
        k_msleep(20);
    }
}

static void shot(const char* name)
{
    settle();

    lv_draw_buf_t* buf =
        lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_RGB888);

    if (buf == NULL) {
        printk("SHOT-ERROR %s\n", name);
        return;
    }

    const uint32_t w = buf->header.w;
    const uint32_t h = buf->header.h;
    const uint32_t stride = buf->header.stride;

    printk("SHOT-BEGIN %s %u %u\n", name, w, h);
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t* row = buf->data + y * stride;

        for (uint32_t x = 0; x < w * 3; x += CHUNK) {
            uint8_t out[CHUNK * 2];
            size_t len;

            base64_encode(
                out,
                sizeof(out),
                &len,
                row + x,
                MIN(CHUNK, w * 3 - x));
            printk("%.*s\n", (int)len, out);
        }
    }
    printk("SHOT-END %s\n", name);
    lv_draw_buf_destroy(buf);
}

void screenshots_run(void)
{
    const struct power_msg power = {.battery_pct = 80};

    zbus_chan_pub(&power_chan, &power, K_FOREVER);
    shot("01-jog-safe");

    input_set_deadman(true);
    ui_select_axis(AXIS_Z);
    ui_select_step(2);
    shot("02-jog-live");

    input_wheel(-3);
    shot("03-jog-moving");
    k_msleep(400);

    input_set_deadman(false);
    input_wheel(1);
    shot("04-jog-blocked");
    k_msleep(1600);

    ui_show_page(UI_PAGE_PROBE);
    shot("05-probe");

    ui_probe_select(PROBE_FRONT_LEFT);
    shot("06-probe-corner");

    ui_probe_select(PROBE_TOP);
    shot("07-probe-top");

    ui_probe_select(PROBE_LEFT);
    shot("08-probe-edge");

    input_set_deadman(true);
    ui_probe_select(PROBE_BACK_RIGHT);
    shot("09-probe-live");

    ui_show_page(UI_PAGE_ZERO);
    shot("10-zero");

    ui_show_page(UI_PAGE_SETUP);
    shot("11-setup");

    ui_show_page(UI_PAGE_ZERO);
    ui_send(&(struct request_msg){.action = ACTION_LOAD_PROBE});
    k_msleep(100);
    shot("12-paused");

    ui_send(&(struct request_msg){.action = ACTION_RESUME});
    k_msleep(600);
    host_sim_unhome();
    ui_show_page(UI_PAGE_JOG);
    shot("13-not-homed");

    ui_send(&(struct request_msg){.action = ACTION_HOME_ALL});
    k_msleep(100);
    shot("14-homing");

    k_msleep(1600);
    ui_show_page(UI_PAGE_PROBE);
    ui_send(&(struct request_msg){
        .action = ACTION_PROBE,
        .target = PROBE_TOP,
        .mode = PROBE_MEASURE,
    });
    k_msleep(300);
    shot("15-message");

    ui_tap_popup();
    host_sim_message(MESSAGE_ERROR, "probe: no contact within [PROBE]MAX_SEEK");
    k_msleep(300);
    shot("16-error");

    nsi_exit(0);
}
