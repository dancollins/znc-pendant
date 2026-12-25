#include "host_sim.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/smf.h>

#include "bus/bus.h"

LOG_MODULE_REGISTER(host_sim, LOG_LEVEL_INF);

#define JOG_HOLD_MS 300
#define MDI_MS 300
#define PROBE_MS 1500
#define HOME_MS 1500
#define SAFE_Z_UM 25000
#define POWER_MS 600
#define SIM_MIN_RPM 6000
#define SIM_MAX_RPM 24000
#define SIM_MIN_OVERRIDE 50
#define SIM_MAX_OVERRIDE 200
#define SIM_FILE "bracket-v3.ngc"
#define SIM_LINES 1200
#define SPINDLE_UP_MS 2000
#define SIM_ANGLE_MDEG 1250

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
    uint16_t next_tool;
    uint8_t result;
    enum machine_state reported;
    enum machine_state busy_state;
    int64_t busy_ms;
    int64_t busy_until;
    bool busy_request;
    bool homed;
    bool powered;
    bool paused;
    bool program;
    bool held;
    int64_t program_start;
    enum spindle_dir spindle_dir;
    uint16_t spindle_rpm;
    uint16_t spindle_override;
    uint16_t last_rpm;
    uint16_t last_override;
    uint16_t paused_id;
    int32_t rotation_mdeg;
    uint8_t seq;
    uint8_t page;
    struct machine_message message;
} sim;

static const struct smf_state sim_states[];

static uint16_t sim_protocol = PROTOCOL_VERSION;

static bool deadman(const struct pendant_state* p)
{
    return (p->flags & WIRE_PENDANT_DEADMAN) != 0;
}

void host_sim_set_protocol(uint16_t protocol)
{
    sim_protocol = protocol;
}

static void start(const struct pendant_state* p)
{
    sim.started = true;
    sim.machine_um[AXIS_X] = 123456;
    sim.machine_um[AXIS_Y] = -20500;
    sim.machine_um[AXIS_Z] = 5000;
    sim.last_count = p->jog_count;
    sim.tool = 1;
    sim.homed = true;
    sim.powered = true;
    sim.spindle_rpm = SIM_MIN_RPM;
    sim.spindle_override = 100;
    sim.last_rpm = p->spindle_rpm;
    sim.last_override = p->spindle_override;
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

static void stop_all(void)
{
    sim.program = false;
    sim.held = false;
    sim.paused = false;
    sim.busy_request = false;
    sim.busy_until = 0;
    sim.spindle_dir = SPINDLE_OFF;
}

static void change_tool(const struct pendant_state* p, uint16_t tool)
{
    sim.next_tool = tool;
    sim.paused = true;
    sim.paused_id = p->action_id;
    sim.result = RESULT_PENDING;
}

void host_sim_unhome(void)
{
    sim.homed = false;
}

void host_sim_power_off(void)
{
    sim.powered = false;
    sim.homed = false;
    stop_all();
}

void host_sim_message(enum message_kind kind, const char* text)
{
    sim.message.id = sim.message.id == UINT8_MAX ? 1 : sim.message.id + 1;
    sim.message.kind = kind;
    strncpy(sim.message.text, text, sizeof(sim.message.text) - 1);
}

static uint8_t grid_axes(uint8_t target)
{
    const uint8_t grid = target % PROBE_GRID_COUNT;

    if (grid == PROBE_TOP) {
        return BIT(AXIS_Z);
    }
    if (grid == PROBE_LEFT || grid == PROBE_RIGHT) {
        return BIT(AXIS_X);
    }
    if (grid == PROBE_BACK || grid == PROBE_FRONT) {
        return BIT(AXIS_Y);
    }
    return BIT(AXIS_X) | BIT(AXIS_Y);
}

static uint8_t probe_axes(uint8_t target)
{
    if (target < PROBE_BOSS) {
        return grid_axes(target);
    }
    switch (target) {
        case PROBE_BOSS:
        case PROBE_HOLE:
            return BIT(AXIS_X) | BIT(AXIS_Y);
        case PROBE_WEB_X:
        case PROBE_SLOT_X:
            return BIT(AXIS_X);
        case PROBE_WEB_Y:
        case PROBE_SLOT_Y:
            return BIT(AXIS_Y);
        default:
            return 0;
    }
}

static bool probe_other(uint8_t target, bool zero)
{
    if (target >= PROBE_ANGLE_FRONT && target <= PROBE_ANGLE_RIGHT) {
        if (zero) {
            sim.rotation_mdeg = SIM_ANGLE_MDEG;
            host_sim_message(
                MESSAGE_INFO,
                "probe_angle: rotation set to 1.250");
        } else {
            host_sim_message(
                MESSAGE_INFO,
                "probe_angle: face at 1.250 deg, 3 points");
        }
        return true;
    }
    if (target == PROBE_CALIBRATE) {
        host_sim_message(MESSAGE_INFO, "probe_calibrate: X 1.987, Y 1.991");
        return true;
    }
    if (target == PROBE_RUNOUT) {
        host_sim_message(MESSAGE_INFO, "probe_runout: runout 0.004");
        return true;
    }
    return false;
}

static void probe(uint8_t target, bool zero)
{
    static const char names[AXIS_COUNT] = {'X', 'Y', 'Z'};
    const uint8_t axes = probe_axes(target);
    char text[BUS_MESSAGE_LEN] = "Probe:";

    if (probe_other(target, zero)) {
        return;
    }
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
        if (zero) {
            sim.offset_um[i] = sim.machine_um[i];
        }
    }
    snprintf(
        &text[len],
        sizeof(text) - len,
        zero ? ", zero set" : ", measured");
    host_sim_message(MESSAGE_INFO, text);
}

static void run_spindle(const struct pendant_state* p)
{
    if (p->arg > SPINDLE_CCW ||
        (p->arg != SPINDLE_OFF && sim.tool == WIRE_PROBE_TOOL)) {
        sim.result = RESULT_REJECTED;
        return;
    }
    sim.spindle_dir = (enum spindle_dir)p->arg;
    if (sim.spindle_dir != SPINDLE_OFF) {
        sim.spindle_rpm = CLAMP(p->spindle_rpm, SIM_MIN_RPM, SIM_MAX_RPM);
    }
    LOG_INF("spindle %u at %u rpm", p->arg, sim.spindle_rpm);
    sim.result = RESULT_DONE;
}

static void run_action(const struct pendant_state* p)
{
    const uint8_t axis = p->arg;

    if (p->action == ACTION_POWER_ON) {
        LOG_INF("power on");
        sim.powered = true;
        busy(MACHINE_OFF, POWER_MS);
        sim.result = RESULT_DONE;
        return;
    }
    if (p->action == ACTION_POWER_OFF) {
        LOG_INF("power off");
        host_sim_power_off();
        sim.result = RESULT_DONE;
        return;
    }
    if (p->action == ACTION_STOP) {
        LOG_INF("stop");
        stop_all();
        sim.result = RESULT_DONE;
        return;
    }
    if (!sim.powered) {
        sim.result = RESULT_REJECTED;
        return;
    }
    if (p->action == ACTION_HOLD) {
        sim.result = sim.program && !sim.held ? RESULT_DONE : RESULT_REJECTED;
        sim.held = sim.program;
        return;
    }
    if (p->action == ACTION_RESUME && sim.held) {
        sim.held = false;
        sim.result = RESULT_DONE;
        return;
    }
    if (sim.program) {
        sim.result = RESULT_BUSY;
        return;
    }
    if (p->action == ACTION_SPINDLE) {
        run_spindle(p);
        return;
    }

    if (p->action == ACTION_RESUME) {
        sim.result = sim.paused ? RESULT_DONE : RESULT_REJECTED;
        if (sim.paused) {
            LOG_INF("resume");
            sim.paused = false;
            sim.tool = sim.next_tool;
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
    if (!sim.homed) {
        sim.result = RESULT_REJECTED;
        return;
    }
    if (sim.paused) {
        sim.result = RESULT_BUSY;
        return;
    }
    if (p->action == ACTION_START) {
        LOG_INF("start");
        sim.program = true;
        sim.program_start = k_uptime_get();
        sim.spindle_dir = SPINDLE_CW;
        sim.result = RESULT_DONE;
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
            if (sim.machine_um[AXIS_Z] < SAFE_Z_UM) {
                sim.result = RESULT_REJECTED;
                return;
            }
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
            change_tool(p, WIRE_PROBE_TOOL);
            return;
        case ACTION_UNLOAD_PROBE:
            if (sim.tool != WIRE_PROBE_TOOL) {
                sim.result = RESULT_REJECTED;
                return;
            }
            LOG_INF("unload probe: M6 T0");
            change_tool(p, 0);
            return;
        case ACTION_PROBE: {
            const uint8_t target = p->arg & ~WIRE_PROBE_ZERO;

            if (target >= PROBE_TARGET_COUNT) {
                sim.result = RESULT_REJECTED;
                return;
            }
            LOG_INF(
                "probe target %u params %d %d %d %d",
                target,
                p->params[0],
                p->params[1],
                p->params[2],
                p->params[3]);
            probe(target, (p->arg & WIRE_PROBE_ZERO) != 0);
            busy(MACHINE_PROBE, PROBE_MS);
            sim.result = RESULT_DONE;
            return;
        }
        case ACTION_CLEAR_ROTATION:
            LOG_INF("clear rotation");
            sim.rotation_mdeg = 0;
            break;
        default:
            sim.result = RESULT_REJECTED;
            return;
    }
    busy(MACHINE_MDI, MDI_MS);
    sim.result = RESULT_DONE;
}

static void edit_spindle(const struct pendant_state* p)
{
    const bool editing = (p->flags & WIRE_PENDANT_SPINDLE_EDIT) != 0;
    const bool live = deadman(p) && editing && sim.powered;

    if (live && p->spindle_rpm != sim.last_rpm &&
        sim.spindle_dir != SPINDLE_OFF) {
        sim.spindle_rpm = CLAMP(p->spindle_rpm, SIM_MIN_RPM, SIM_MAX_RPM);
    }
    if (live && p->spindle_override != sim.last_override) {
        sim.spindle_override =
            CLAMP(p->spindle_override, SIM_MIN_OVERRIDE, SIM_MAX_OVERRIDE);
    }
    sim.last_rpm = p->spindle_rpm;
    sim.last_override = p->spindle_override;
}

static void handle(const struct pendant_state* p)
{
    const int32_t delta =
        (int32_t)((uint32_t)p->jog_count - (uint32_t)sim.last_count);

    edit_spindle(p);

    sim.last_count = p->jog_count;
    if (delta != 0 && sim.homed && deadman(p) &&
        (p->flags & WIRE_PENDANT_JOG_PAGE) != 0 && p->axis < AXIS_COUNT &&
        p->step < JOG_STEP_COUNT) {
        sim.machine_um[p->axis] += delta * jog_step_um[p->step];
        busy(MACHINE_JOG, JOG_HOLD_MS);
    }

    if (p->action_id == 0 || p->action_id == sim.handled_id) {
        return;
    }
    sim.handled_id = p->action_id;
    if (!deadman(p) && p->action != ACTION_HOLD && p->action != ACTION_STOP) {
        LOG_INF("request %u rejected: dead-man released", p->action_id);
        sim.result = RESULT_REJECTED;
        return;
    }
    run_action(p);
}

static enum machine_state reported_state(void)
{
    if (sim.paused || sim.held) {
        return MACHINE_HOLD;
    }
    return sim.program ? MACHINE_RUN : sim.reported;
}

static void report_program(struct host_state* h)
{
    const int64_t ms = k_uptime_get() - sim.program_start;

    h->lines = SIM_LINES;
    if (!sim.program) {
        return;
    }
    h->run_time = (uint32_t)(ms / MSEC_PER_SEC);
    h->line = (h->run_time * 7) % SIM_LINES + 1;
    if (!sim.held && ms < SPINDLE_UP_MS) {
        h->flags |= WIRE_MACHINE_SPINDLE_WAIT;
    }
}

uint16_t host_sim_exchange(const struct pendant_state* p, struct host_state* h)
{
    if (!sim.started) {
        start(p);
    }
    handle(p);
    smf_run_state(SMF_CTX(&sim));

    *h = (struct host_state){
        .seq = sim.seq++,
        .state = (uint8_t)reported_state(),
        .action_ack = sim.handled_id,
        .action_result = sim.result,
        .feed_override = 100,
        .spindle_override = sim.spindle_override,
        .spindle_rpm = sim.spindle_rpm,
        .tool = sim.tool,
        .page = sim.page,
    };
    if (!sim.powered) {
        h->state = MACHINE_ESTOP;
    }
    report_program(h);
    if (sim.spindle_dir == SPINDLE_CW) {
        h->flags |= WIRE_MACHINE_SPINDLE_CW;
    } else if (sim.spindle_dir == SPINDLE_CCW) {
        h->flags |= WIRE_MACHINE_SPINDLE_CCW;
    }
    if (sim.homed && sim.reported != MACHINE_HOMING) {
        h->flags |= WIRE_MACHINE_HOMED;
        if (sim.machine_um[AXIS_Z] >= SAFE_Z_UM) {
            h->flags |= WIRE_MACHINE_AT_SAFE_Z;
        }
    }
    for (int i = 0; i < AXIS_COUNT; i++) {
        h->pos_um[i] = sim.machine_um[i] - sim.offset_um[i];
    }
    if (sim.page == WIRE_PAGE_FILE) {
        memcpy(h->page_data, SIM_FILE, sizeof(SIM_FILE) - 1);
    } else if (sim.page == WIRE_PAGE_WORK_OFFSET) {
        memcpy(h->page_data, "G54", 3);
    } else if (sim.page == WIRE_PAGE_PROBE) {
        const struct probe_settings probe_page = {
            .along_cmm = 500,
            .depth_cmm = 300,
            .step_out_cmm = 200,
            .max_seek_cmm = 1000,
            .cal_touches = 3,
            .rotation_mdeg = sim.rotation_mdeg,
        };

        protocol_put_probe(h->page_data, &probe_page);
    } else if (sim.page == WIRE_PAGE_PROMPT && sim.paused) {
        const bool load = sim.next_tool != 0;

        snprintf(
            (char*)h->page_data,
            WIRE_PAGE_SIZE,
            "%s tool %u",
            load ? "Load" : "Remove",
            load ? sim.next_tool : sim.tool);
    } else if (sim.page == WIRE_PAGE_SPINDLE) {
        const struct spindle_settings spindle = {
            .min_rpm = SIM_MIN_RPM,
            .max_rpm = SIM_MAX_RPM,
            .default_rpm = SIM_MIN_RPM,
            .min_override = SIM_MIN_OVERRIDE,
            .max_override = SIM_MAX_OVERRIDE,
        };

        protocol_put_spindle(h->page_data, &spindle);
    } else if (
        sim.page >= WIRE_PAGE_MESSAGE_0 && sim.page <= WIRE_PAGE_MESSAGE_2) {
        const unsigned int part = sim.page - WIRE_PAGE_MESSAGE_0;

        struct message_page message = {
            .id = sim.message.id,
            .kind = (uint8_t)sim.message.kind,
        };

        memcpy(
            message.text,
            &sim.message.text[part * WIRE_MESSAGE_CHUNK],
            sizeof(message.text));
        protocol_put_message(h->page_data, &message);
    }
    sim.page = (sim.page + 1) % WIRE_PAGE_COUNT;
    return sim_protocol;
}
