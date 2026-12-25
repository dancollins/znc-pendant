#include "sleep.h"

#include <lvgl.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/smf.h>

#include "input/input.h"
#include "screen.h"

LOG_MODULE_REGISTER(sleep, LOG_LEVEL_INF);

#define IDLE_MS (CONFIG_APP_SLEEP_S * MSEC_PER_SEC)

enum sleep_state
{
    SLEEP_AWAKE,
    SLEEP_ASLEEP,
    SLEEP_WAKING,
};

static struct
{
    struct smf_ctx ctx;
    const struct ui_view* view;
} sleep;

static const struct smf_state sleep_states[];

static bool machine_busy(const struct machine_msg* m)
{
    switch (m->state) {
        case MACHINE_OFFLINE:
        case MACHINE_OFF:
        case MACHINE_ESTOP:
        case MACHINE_ALARM:
            return false;
        case MACHINE_IDLE:
            return m->spindle_dir != SPINDLE_OFF;
        default:
            return true;
    }
}

static void awake_entry(void* obj)
{
    ARG_UNUSED(obj);
    lv_display_trigger_activity(NULL);
    input_mute(false);
}

static enum smf_state_result awake_run(void* obj)
{
    ARG_UNUSED(obj);
    if (input_active() || machine_busy(&sleep.view->machine)) {
        lv_display_trigger_activity(NULL);
    } else if (lv_display_get_inactive_time(NULL) >= IDLE_MS) {
        smf_set_state(SMF_CTX(&sleep), &sleep_states[SLEEP_ASLEEP]);
    }
    return SMF_EVENT_HANDLED;
}

static void asleep_entry(void* obj)
{
    ARG_UNUSED(obj);
    input_mute(true);
    screen_off();
    LOG_INF("asleep");
}

static enum smf_state_result asleep_run(void* obj)
{
    ARG_UNUSED(obj);
    if (input_button_down()) {
        smf_set_state(SMF_CTX(&sleep), &sleep_states[SLEEP_WAKING]);
    }
    return SMF_EVENT_HANDLED;
}

static void asleep_exit(void* obj)
{
    ARG_UNUSED(obj);
    screen_on();
    LOG_INF("awake");
}

static enum smf_state_result waking_run(void* obj)
{
    ARG_UNUSED(obj);
    if (!input_button_down()) {
        smf_set_state(SMF_CTX(&sleep), &sleep_states[SLEEP_AWAKE]);
    }
    return SMF_EVENT_HANDLED;
}

static const struct smf_state sleep_states[] = {
    [SLEEP_AWAKE] = SMF_CREATE_STATE(awake_entry, awake_run, NULL, NULL, NULL),
    [SLEEP_ASLEEP] =
        SMF_CREATE_STATE(asleep_entry, asleep_run, asleep_exit, NULL, NULL),
    [SLEEP_WAKING] = SMF_CREATE_STATE(NULL, waking_run, NULL, NULL, NULL),
};

void sleep_init(void)
{
    smf_set_initial(SMF_CTX(&sleep), &sleep_states[SLEEP_AWAKE]);
}

void sleep_step(const struct ui_view* v)
{
    sleep.view = v;
    smf_run_state(SMF_CTX(&sleep));
}
