#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "comms.h"
#include "model.h"

LOG_MODULE_REGISTER(host_sim, LOG_LEVEL_INF);

#define JOG_HOLD_MS 300
#define MDI_MS 300
#define PROBE_MS 1500
#define SAFE_Z_UM 25000

static struct
{
    bool started;
    int32_t machine_um[AXIS_COUNT];
    int32_t offset_um[AXIS_COUNT];
    int32_t last_count;
    uint16_t handled_id;
    uint8_t result;
    enum machine_state busy_state;
    int64_t busy_until;
    uint8_t seq;
    uint8_t page;
} sim;

static void start(const struct pendant_state* p)
{
    sim.started = true;
    sim.machine_um[AXIS_X] = 123456;
    sim.machine_um[AXIS_Y] = -20500;
    sim.machine_um[AXIS_Z] = 5000;
    sim.last_count = p->jog_count;

    struct model* m = model_lock();

    m->battery_pct = 80;
    model_unlock(true);
}

static void busy(enum machine_state state, int64_t ms)
{
    sim.busy_state = state;
    sim.busy_until = k_uptime_get() + ms;
}

static void run_action(const struct pendant_state* p)
{
    const uint8_t axis = p->arg;

    switch ((enum cmd_type)p->action) {
        case CMD_ZERO_AXIS:
            if (axis >= AXIS_COUNT) {
                sim.result = WIRE_RESULT_REJECTED;
                return;
            }
            LOG_INF("zero %s", model_axis_name(axis));
            sim.offset_um[axis] = sim.machine_um[axis];
            break;
        case CMD_ZERO_ALL:
            LOG_INF("zero all");
            memcpy(sim.offset_um, sim.machine_um, sizeof(sim.offset_um));
            break;
        case CMD_GOTO_XY0:
            LOG_INF("go X0 Y0");
            sim.machine_um[AXIS_X] = sim.offset_um[AXIS_X];
            sim.machine_um[AXIS_Y] = sim.offset_um[AXIS_Y];
            break;
        case CMD_SAFE_Z:
            LOG_INF("safe Z");
            sim.machine_um[AXIS_Z] = SAFE_Z_UM;
            break;
        case CMD_LOAD_PROBE:
            LOG_INF("load probe: M6 T99");
            break;
        case CMD_PROBE:
            LOG_INF(
                "probe %s: %s",
                model_probe_name(p->arg & 0x0F),
                (p->arg >> 4) != 0 ? "zero" : "measure");
            busy(MACHINE_PROBE, PROBE_MS);
            sim.result = WIRE_RESULT_DONE;
            return;
        default:
            sim.result = WIRE_RESULT_REJECTED;
            return;
    }
    busy(MACHINE_MDI, MDI_MS);
    sim.result = WIRE_RESULT_DONE;
}

static void handle(const struct pendant_state* p)
{
    const int32_t delta =
        (int32_t)((uint32_t)p->jog_count - (uint32_t)sim.last_count);

    sim.last_count = p->jog_count;
    if (delta != 0 && p->deadman && p->jog_page && p->axis < AXIS_COUNT &&
        p->step < MODEL_STEP_COUNT) {
        sim.machine_um[p->axis] += delta * model_step_um[p->step];
        busy(MACHINE_JOG, JOG_HOLD_MS);
    }

    if (p->action_id == 0 || p->action_id == sim.handled_id) {
        return;
    }
    sim.handled_id = p->action_id;
    if (!p->deadman) {
        LOG_INF("request %u rejected: dead-man released", p->action_id);
        sim.result = WIRE_RESULT_REJECTED;
        return;
    }
    run_action(p);
}

void host_sim_exchange(const struct pendant_state* p, struct host_state* h)
{
    if (!sim.started) {
        start(p);
    }
    handle(p);

    *h = (struct host_state){
        .seq = sim.seq++,
        .state =
            k_uptime_get() < sim.busy_until ? sim.busy_state : MACHINE_IDLE,
        .action_ack = sim.handled_id,
        .action_result = sim.result,
        .feed_override = 100,
        .spindle_override = 100,
        .tool = 1,
        .page = sim.page,
    };
    for (int i = 0; i < AXIS_COUNT; i++) {
        h->pos_um[i] = sim.machine_um[i] - sim.offset_um[i];
    }
    if (sim.page == WIRE_PAGE_WORK_OFFSET) {
        memcpy(h->page_data, "G54", 3);
    }
    sim.page = (sim.page + 1) % WIRE_PAGE_COUNT;
}
