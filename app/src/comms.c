#include "comms.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "input.h"

LOG_MODULE_REGISTER(comms, LOG_LEVEL_INF);

#define COMMS_PERIOD_MS 10
#define COMMS_STACK_SIZE 4096
#define COMMS_PRIORITY 5

K_MSGQ_DEFINE(cmd_queue, sizeof(struct cmd), 16, 4);

bool comms_submit(const struct cmd* cmd)
{
    if (!input_deadman_held()) {
        return false;
    }
    return k_msgq_put(&cmd_queue, cmd, K_NO_WAIT) == 0;
}

static void send_checked(const struct cmd* cmd)
{
    if (!input_deadman_held()) {
        LOG_INF("blocked: dead-man released");
        return;
    }
    host_send(cmd);
}

static void comms_step(void)
{
    struct cmd cmd;
    const int32_t detents = input_take_wheel();

    model_set_deadman(input_deadman_held());

    if (detents != 0 && model_jog_target(detents, &cmd)) {
        send_checked(&cmd);
    }
    while (k_msgq_get(&cmd_queue, &cmd, K_NO_WAIT) == 0) {
        send_checked(&cmd);
    }
    host_tick();
}

static void comms_thread(void* p1, void* p2, void* p3)
{
    ARG_UNUSED(p1);
    ARG_UNUSED(p2);
    ARG_UNUSED(p3);

    host_init();
    while (true) {
        comms_step();
        k_msleep(COMMS_PERIOD_MS);
    }
}

K_THREAD_DEFINE(
    comms,
    COMMS_STACK_SIZE,
    comms_thread,
    NULL,
    NULL,
    NULL,
    COMMS_PRIORITY,
    0,
    0);
