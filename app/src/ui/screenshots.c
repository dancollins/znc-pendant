#include <lvgl.h>
#include <nsi_main.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/base64.h>
#include <zephyr/sys/printk.h>

#include "bus/bus.h"
#include "comms/host_sim.h"
#include "input/input.h"
#include "pages/pages.h"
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

static void send(struct request_msg request)
{
    settle();
    ui_send(&request);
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

    ui_show_page(UI_PAGE_PROBE_GRID);
    shot("05-probe-grid");

    ui_open_probe(PROBE_KIND_OUTSIDE);
    ui_probe_select(PROBE_FRONT_LEFT);
    shot("06-probe-outside");

    ui_open_probe(PROBE_KIND_INSIDE);
    ui_probe_select(PROBE_BACK_LEFT);
    shot("07-probe-inside");

    ui_open_probe(PROBE_KIND_TOP);
    shot("08-probe-top");

    probe_setup_turn(SETUP_SIZE_X, 25, 1);
    ui_open_probe(PROBE_KIND_HOLE);
    shot("09-probe-hole");

    probe_setup_turn(SETUP_SIZE_X, 15, 1);
    probe_setup_turn(SETUP_SIZE_Y, -15, 1);
    ui_open_probe(PROBE_KIND_BOSS);
    shot("10-probe-boss");

    ui_open_probe(PROBE_KIND_WEB);
    shot("11-probe-web");

    ui_open_probe(PROBE_KIND_SLOT);
    ui_probe_select(AXIS_Y);
    shot("12-probe-slot");

    probe_setup_turn(SETUP_SPACING, 50, 1);
    ui_open_probe(PROBE_KIND_ANGLE);
    ui_probe_select(0);
    shot("13-probe-angle");

    probe_setup_turn(SETUP_PIN, 12, 3);
    ui_open_probe(PROBE_KIND_CALIBRATE);
    shot("14-probe-calibrate");

    ui_show_page(UI_PAGE_ZERO);
    shot("15-probe-zero");

    ui_show_page(UI_PAGE_PROBE_SETUP);
    ui_setup_edit(SETUP_SIZE_X);
    shot("16-probe-setup");

    ui_setup_screen(1);
    shot("17-probe-setup-2");
    ui_setup_screen(0);

    ui_show_page(UI_PAGE_MENU);
    shot("18-menu");

    ui_show_page(UI_PAGE_SPINDLE);
    shot("19-spindle");

    ui_spindle_edit(true);
    input_wheel(25);
    shot("20-spindle-edit");

    ui_spindle_edit(false);
    input_set_deadman(true);
    send((struct request_msg){.action = ACTION_SPINDLE, .dir = SPINDLE_CW});
    k_msleep(100);
    ui_spindle_edit(true);
    input_wheel(40);
    k_msleep(100);
    shot("21-spindle-running");

    ui_spindle_edit(false);
    send((struct request_msg){.action = ACTION_SPINDLE, .dir = SPINDLE_OFF});
    k_msleep(100);
    input_set_deadman(false);
    ui_show_page(UI_PAGE_JOG);
    ui_toggle_sheet();
    shot("22-machine-sheet");

    ui_toggle_sheet();
    ui_show_page(UI_PAGE_SETTINGS);
    shot("23-settings");

    ui_show_page(UI_PAGE_JOG);
    input_set_deadman(true);
    send((struct request_msg){.action = ACTION_LOAD_PROBE});
    k_msleep(100);
    shot("24-paused");

    send((struct request_msg){.action = ACTION_RESUME});
    k_msleep(600);
    host_sim_power_off();
    input_set_deadman(false);
    k_msleep(100);
    shot("25-power-off");

    input_set_deadman(true);
    send((struct request_msg){.action = ACTION_POWER_ON});
    k_msleep(800);
    input_set_deadman(false);
    shot("26-not-homed");

    input_set_deadman(true);
    send((struct request_msg){.action = ACTION_HOME_ALL});
    k_msleep(100);
    shot("27-homing");

    k_msleep(1600);
    ui_open_probe(PROBE_KIND_TOP);
    send((struct request_msg){
        .action = ACTION_PROBE,
        .target = PROBE_TOP,
        .mode = PROBE_MEASURE,
    });
    k_msleep(300);
    shot("28-message");

    ui_tap_popup();
    host_sim_message(MESSAGE_ERROR, "probe: no contact within [PROBE]MAX_SEEK");
    k_msleep(300);
    shot("29-error");

    ui_tap_popup();
    send((struct request_msg){
        .action = ACTION_PROBE,
        .target = PROBE_ANGLE_FRONT,
        .mode = PROBE_ZERO,
        .params = {0, 0, 50000, 3},
    });
    k_msleep(1500);
    settle();
    ui_tap_popup();
    input_set_deadman(false);
    ui_show_page(UI_PAGE_JOG);
    k_msleep(300);
    shot("30-rotated");

    ui_toggle_sheet();
    shot("31-rotated-sheet");

    ui_toggle_sheet();
    input_set_deadman(true);
    send((struct request_msg){.action = ACTION_SAFE_Z});
    k_msleep(600);
    input_set_deadman(false);
    shot("32-jog-safe-z");

    ui_show_page(UI_PAGE_PROGRAM);
    shot("33-program");

    input_set_deadman(true);
    send((struct request_msg){.action = ACTION_START});
    k_msleep(100);
    shot("34-spindle-wait-held");
    input_set_deadman(false);
    shot("35-spindle-wait");

    k_msleep(2200);
    shot("36-program-running");

    ui_send_any(&(struct request_msg){.action = ACTION_HOLD});
    k_msleep(100);
    shot("37-program-held");

    ui_send_any(&(struct request_msg){.action = ACTION_STOP});
    k_msleep(100);
    ui_open_probe(PROBE_KIND_OUTSIDE);
    shot("39-probe-unload");
    input_set_deadman(true);
    send((struct request_msg){.action = ACTION_UNLOAD_PROBE});
    k_msleep(100);
    shot("40-unload-paused");
    send((struct request_msg){.action = ACTION_RESUME});
    k_msleep(600);
    input_set_deadman(false);
    ui_show_page(UI_PAGE_JOG);
    host_sim_set_protocol(PROTOCOL_VERSION + 1);
    k_msleep(400);
    shot("38-update-needed");

    nsi_exit(0);
}
