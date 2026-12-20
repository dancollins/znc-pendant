#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "comms.h"

LOG_MODULE_REGISTER(host_sim, LOG_LEVEL_INF);

#define JOG_HOLD_MS 300
#define PROBE_MS 1500
#define SAFE_Z_UM 5000

static int64_t busy_until;

static void set_state(struct model* model, enum machine_state state, int64_t ms)
{
    model->state = state;
    busy_until = ms > 0 ? k_uptime_get() + ms : 0;
}

void host_init(void)
{
    struct model* model = model_lock();

    model->link = true;
    model->signal_bars = 4;
    model->battery_pct = 80;
    model->pos_um[AXIS_X] = 123456;
    model->pos_um[AXIS_Y] = -20500;
    model->pos_um[AXIS_Z] = 5000;
    set_state(model, MACHINE_IDLE, 0);
    model_unlock(true);
}

void host_send(const struct cmd* cmd)
{
    char dist[16];
    struct model* model = model_lock();

    switch (cmd->type) {
        case CMD_JOG:
            model_format_um(cmd->distance_um, dist, sizeof(dist));
            LOG_INF("jog %s %s", model_axis_name(cmd->axis), dist);
            model->pos_um[cmd->axis] += cmd->distance_um;
            set_state(model, MACHINE_JOG, JOG_HOLD_MS);
            break;
        case CMD_ZERO_AXIS:
            LOG_INF("zero %s", model_axis_name(cmd->axis));
            model->pos_um[cmd->axis] = 0;
            break;
        case CMD_ZERO_ALL:
            LOG_INF("zero all");
            for (int i = 0; i < AXIS_COUNT; i++) {
                model->pos_um[i] = 0;
            }
            break;
        case CMD_GOTO_XY0:
            LOG_INF("go X0 Y0");
            model->pos_um[AXIS_X] = 0;
            model->pos_um[AXIS_Y] = 0;
            break;
        case CMD_SAFE_Z:
            LOG_INF("safe Z");
            model->pos_um[AXIS_Z] = SAFE_Z_UM;
            break;
        case CMD_LOAD_PROBE:
            LOG_INF("load probe: M6 T99");
            set_state(model, MACHINE_RUN, PROBE_MS);
            break;
        case CMD_PROBE:
            LOG_INF(
                "probe %s: %s",
                model_probe_name(cmd->target),
                cmd->mode == PROBE_ZERO ? "zero" : "measure");
            set_state(model, MACHINE_PROBE, PROBE_MS);
            break;
    }
    model_unlock(true);
}

void host_tick(void)
{
    if (busy_until != 0 && k_uptime_get() >= busy_until) {
        set_state(model_lock(), MACHINE_IDLE, 0);
        model_unlock(true);
    }
}
