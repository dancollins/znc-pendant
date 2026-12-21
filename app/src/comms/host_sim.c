#include "host_sim.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/smf.h>
#include <zephyr/sys/byteorder.h>

#include "bus/bus.h"

LOG_MODULE_REGISTER(host_sim, LOG_LEVEL_INF);

#define JOG_HOLD_MS 300
#define MDI_MS 300
#define PROBE_MS 1500
#define HOME_MS 1500
#define SAFE_Z_UM 25000
#define SIM_FILE "bracket-v3.ngc"

enum sim_state
{
    SIM_IDLE,
    SIM_BUSY,
};

static struct
{
    struct smf_ctx ctx;
    bool started;
    int32_t machine_um[AXIS_COUNT];
    int32_t offset_um[AXIS_COUNT];
    int32_t last_count;
    uint16_t handled_id;
    uint16_t tool;
    uint8_t result;
    enum machine_state reported;
    enum machine_state busy_state;
    int64_t busy_ms;
    int64_t busy_until;
    bool busy_request;
    bool homed;
    bool paused;
    uint16_t paused_id;
    uint8_t seq;
    uint8_t page;
    struct machine_message message;
} sim;

static const struct smf_state sim_states[];

static void start(const struct pendant_state* p)
{
    sim.started = true;
    sim.machine_um[AXIS_X] = 123456;
    sim.machine_um[AXIS_Y] = -20500;
    sim.machine_um[AXIS_Z] = 5000;
    sim.last_count = p->jog_count;
    sim.tool = 1;
    sim.homed = true;
    smf_set_initial(SMF_CTX(&sim), &sim_states[SIM_IDLE]);
}

static void busy(enum machine_state state, int64_t ms)
{
    sim.busy_state = state;
    sim.busy_ms = ms;
    sim.busy_request = true;
}

static void idle_entry(void* obj)
{
    ARG_UNUSED(obj);
    sim.reported = MACHINE_IDLE;
}

static enum smf_state_result idle_run(void* obj)
{
    ARG_UNUSED(obj);
    if (sim.busy_request) {
        smf_set_state(SMF_CTX(&sim), &sim_states[SIM_BUSY]);
    }
    return SMF_EVENT_HANDLED;
}

static void busy_entry(void* obj)
{
    ARG_UNUSED(obj);
    sim.busy_request = false;
    sim.reported = sim.busy_state;
    sim.busy_until = k_uptime_get() + sim.busy_ms;
}

static enum smf_state_result busy_run(void* obj)
{
    ARG_UNUSED(obj);
    if (sim.busy_request) {
        busy_entry(obj);
    } else if (k_uptime_get() >= sim.busy_until) {
        smf_set_state(SMF_CTX(&sim), &sim_states[SIM_IDLE]);
    }
    return SMF_EVENT_HANDLED;
}

static const struct smf_state sim_states[] = {
    [SIM_IDLE] = SMF_CREATE_STATE(idle_entry, idle_run, NULL, NULL, NULL),
    [SIM_BUSY] = SMF_CREATE_STATE(busy_entry, busy_run, NULL, NULL, NULL),
};

void host_sim_unhome(void)
{
    sim.homed = false;
}

void host_sim_message(enum message_kind kind, const char* text)
{
    sim.message.id = sim.message.id == UINT8_MAX ? 1 : sim.message.id + 1;
    sim.message.kind = kind;
    strncpy(sim.message.text, text, sizeof(sim.message.text) - 1);
}

static uint8_t probe_axes(uint8_t target)
{
    if (target == PROBE_TOP) {
        return BIT(AXIS_Z);
    }
    if (target == PROBE_LEFT || target == PROBE_RIGHT) {
        return BIT(AXIS_X);
    }
    if (target == PROBE_BACK || target == PROBE_FRONT) {
        return BIT(AXIS_Y);
    }
    return BIT(AXIS_X) | BIT(AXIS_Y);
}

static void probe(uint8_t target, uint8_t mode)
{
    static const char names[AXIS_COUNT] = {'X', 'Y', 'Z'};
    const uint8_t axes = probe_axes(target);
    char text[BUS_MESSAGE_LEN] = "Probe:";
    size_t len = strlen(text);

    for (int i = 0; i < AXIS_COUNT; i++) {
        const int32_t um = sim.machine_um[i] - sim.offset_um[i];

        if ((axes & BIT(i)) == 0) {
            continue;
        }
        len += snprintf(
            &text[len],
            sizeof(text) - len,
            " %c%s%d.%03d",
            names[i],
            um < 0 ? "-" : "",
            abs(um) / 1000,
            abs(um) % 1000);
        if (mode == PROBE_ZERO) {
            sim.offset_um[i] = sim.machine_um[i];
        }
    }
    snprintf(
        &text[len],
        sizeof(text) - len,
        mode == PROBE_ZERO ? ", zero set" : ", measured");
    host_sim_message(MESSAGE_INFO, text);
}

static void run_action(const struct pendant_state* p)
{
    const uint8_t axis = p->arg;

    if (p->action == ACTION_RESUME) {
        sim.result = sim.paused ? RESULT_DONE : RESULT_REJECTED;
        if (sim.paused) {
            LOG_INF("resume");
            sim.paused = false;
            busy(MACHINE_MDI, MDI_MS);
        }
        return;
    }
    if (p->action == ACTION_HOME_ALL) {
        LOG_INF("home all");
        sim.homed = true;
        busy(MACHINE_HOMING, HOME_MS);
        sim.result = RESULT_DONE;
        return;
    }
    if (!sim.homed || sim.paused) {
        sim.result = RESULT_REJECTED;
        return;
    }
    switch ((enum action)p->action) {
        case ACTION_ZERO_AXIS:
            if (axis >= AXIS_COUNT) {
                sim.result = RESULT_REJECTED;
                return;
            }
            LOG_INF("zero axis %u", axis);
            sim.offset_um[axis] = sim.machine_um[axis];
            break;
        case ACTION_ZERO_ALL:
            LOG_INF("zero all");
            memcpy(sim.offset_um, sim.machine_um, sizeof(sim.offset_um));
            break;
        case ACTION_GOTO_XY0:
            LOG_INF("go X0 Y0");
            sim.machine_um[AXIS_X] = sim.offset_um[AXIS_X];
            sim.machine_um[AXIS_Y] = sim.offset_um[AXIS_Y];
            break;
        case ACTION_SAFE_Z:
            LOG_INF("safe Z");
            sim.machine_um[AXIS_Z] = SAFE_Z_UM;
            break;
        case ACTION_LOAD_PROBE:
            LOG_INF("load probe: M6 T99");
            sim.tool = PROBE_TOOL;
            sim.paused = true;
            sim.paused_id = p->action_id;
            sim.result = RESULT_PENDING;
            return;
        case ACTION_PROBE:
            LOG_INF("probe target %u mode %u", p->arg & 0x0F, p->arg >> 4);
            probe(p->arg & 0x0F, p->arg >> 4);
            busy(MACHINE_PROBE, PROBE_MS);
            sim.result = RESULT_DONE;
            return;
        default:
            sim.result = RESULT_REJECTED;
            return;
    }
    busy(MACHINE_MDI, MDI_MS);
    sim.result = RESULT_DONE;
}

static void handle(const struct pendant_state* p)
{
    const int32_t delta =
        (int32_t)((uint32_t)p->jog_count - (uint32_t)sim.last_count);

    sim.last_count = p->jog_count;
    if (delta != 0 && sim.homed && p->deadman && p->jog_page &&
        p->axis < AXIS_COUNT && p->step < JOG_STEP_COUNT) {
        sim.machine_um[p->axis] += delta * jog_step_um[p->step];
        busy(MACHINE_JOG, JOG_HOLD_MS);
    }

    if (p->action_id == 0 || p->action_id == sim.handled_id) {
        return;
    }
    sim.handled_id = p->action_id;
    if (!p->deadman) {
        LOG_INF("request %u rejected: dead-man released", p->action_id);
        sim.result = RESULT_REJECTED;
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
    smf_run_state(SMF_CTX(&sim));

    *h = (struct host_state){
        .seq = sim.seq++,
        .state = (uint8_t)(sim.paused ? MACHINE_HOLD : sim.reported),
        .action_ack = sim.handled_id,
        .action_result = sim.result,
        .feed_override = 100,
        .spindle_override = 100,
        .tool = sim.tool,
        .page = sim.page,
    };
    if (sim.homed && sim.reported != MACHINE_HOMING) {
        h->flags |= WIRE_MACHINE_HOMED;
    }
    for (int i = 0; i < AXIS_COUNT; i++) {
        h->pos_um[i] = sim.machine_um[i] - sim.offset_um[i];
    }
    if (sim.page == WIRE_PAGE_FILE) {
        memcpy(h->page_data, SIM_FILE, sizeof(SIM_FILE) - 1);
    } else if (sim.page == WIRE_PAGE_WORK_OFFSET) {
        memcpy(h->page_data, "G54", 3);
    } else if (sim.page == WIRE_PAGE_PROBE) {
        sys_put_le16(500, &h->page_data[0]);
        sys_put_le16(300, &h->page_data[2]);
        sys_put_le16(200, &h->page_data[4]);
        sys_put_le16(1000, &h->page_data[6]);
    } else if (sim.page == WIRE_PAGE_PROMPT && sim.paused) {
        snprintf((char*)h->page_data, WIRE_PAGE_SIZE, "Load tool %u", sim.tool);
    } else if (sim.page >= WIRE_PAGE_MESSAGE_0) {
        const unsigned int part = sim.page - WIRE_PAGE_MESSAGE_0;

        h->page_data[0] = sim.message.id;
        h->page_data[1] = (uint8_t)sim.message.kind;
        memcpy(
            &h->page_data[WIRE_MESSAGE_HEADER],
            &sim.message.text[part * WIRE_MESSAGE_CHUNK],
            WIRE_MESSAGE_CHUNK);
    }
    sim.page = (sim.page + 1) % WIRE_PAGE_COUNT;
}
