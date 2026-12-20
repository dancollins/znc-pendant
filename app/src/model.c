#include "model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/random/random.h>

#include "wire.h"

LOG_MODULE_REGISTER(model, LOG_LEVEL_INF);

const int32_t model_step_um[MODEL_STEP_COUNT] = {10, 100, 1000};

static struct model model = {
    .state = MACHINE_OFFLINE,
    .axis = AXIS_X,
    .step = 1,
    .battery_pct = MODEL_BATTERY_NONE,
};

static struct k_spinlock lock;
static k_spinlock_key_t lock_key;

void model_snapshot(struct model* out)
{
    k_spinlock_key_t key = k_spin_lock(&lock);

    *out = model;
    k_spin_unlock(&lock, key);
}

uint32_t model_version(void)
{
    k_spinlock_key_t key = k_spin_lock(&lock);
    const uint32_t version = model.version;

    k_spin_unlock(&lock, key);
    return version;
}

struct model* model_lock(void)
{
    lock_key = k_spin_lock(&lock);
    return &model;
}

void model_unlock(bool changed)
{
    if (changed) {
        model.version++;
    }
    k_spin_unlock(&lock, lock_key);
}

void model_select_axis(enum axis axis)
{
    struct model* m = model_lock();
    const bool changed = axis < AXIS_COUNT && m->axis != axis;

    if (changed) {
        m->axis = axis;
    }
    model_unlock(changed);
}

void model_select_step(uint8_t step)
{
    struct model* m = model_lock();
    const bool changed = step < MODEL_STEP_COUNT && m->step != step;

    if (changed) {
        m->step = step;
    }
    model_unlock(changed);
}

void model_set_jog_enabled(bool enabled)
{
    struct model* m = model_lock();

    m->jog_enabled = enabled;
    model_unlock(false);
}

void model_request(const struct cmd* cmd)
{
    struct model* m = model_lock();

    if (m->request_id == 0) {
        m->request_id = sys_rand16_get();
    }
    m->request_id = m->request_id == UINT16_MAX ? 1 : m->request_id + 1;
    m->request = *cmd;
    m->request_pending = true;
    model_unlock(true);
}

uint8_t model_cmd_arg(const struct cmd* cmd)
{
    switch (cmd->type) {
        case CMD_ZERO_AXIS:
            return (uint8_t)cmd->axis;
        case CMD_PROBE:
            return (uint8_t)((cmd->target & 0x0F) | ((cmd->mode & 0x0F) << 4));
        default:
            return 0;
    }
}

static void copy_page(char* dst, const uint8_t* src)
{
    memcpy(dst, src, WIRE_PAGE_SIZE);
    dst[WIRE_PAGE_SIZE] = '\0';
}

void model_host_update(const struct host_state* h)
{
    struct model* m = model_lock();

    m->state = MACHINE_OFFLINE;
    if (h->state < MACHINE_STATE_COUNT) {
        m->state = (enum machine_state)h->state;
    }
    memcpy(m->pos_um, h->pos_um, sizeof(m->pos_um));
    m->line = h->line;
    m->lines = h->lines;
    m->feed_override = h->feed_override;
    m->spindle_override = h->spindle_override;
    m->spindle_rpm = h->spindle_rpm;
    m->feed = h->feed;
    m->tool = h->tool;
    m->run_time = h->run_time;
    if (h->page == WIRE_PAGE_FILE) {
        copy_page(m->file, h->page_data);
    } else if (h->page == WIRE_PAGE_LINE_TEXT) {
        copy_page(m->line_text, h->page_data);
    } else if (h->page == WIRE_PAGE_WORK_OFFSET) {
        copy_page(m->work_offset, h->page_data);
    }
    if (m->request_pending && h->action_ack == m->request_id) {
        m->request_pending = false;
    }
    if (h->action_ack != 0) {
        m->result_id = h->action_ack;
        m->result = h->action_result;
    }
    model_unlock(true);
}

void model_set_link(bool ok, uint8_t bars)
{
    struct model* m = model_lock();
    const bool went_offline = !ok && m->state != MACHINE_OFFLINE;
    const bool changed =
        m->link != ok || m->signal_bars != bars || went_offline;

    m->link = ok;
    m->signal_bars = bars;
    if (!ok) {
        m->state = MACHINE_OFFLINE;
    }
    model_unlock(changed);
}

void model_set_deadman(bool held)
{
    struct model* m = model_lock();
    const bool changed = m->deadman != held;

    m->deadman = held;
    model_unlock(changed);
    if (changed) {
        LOG_INF("dead-man %s", held ? "held" : "released");
    }
}

const char* model_state_name(enum machine_state state)
{
    static const char* const names[] = {
        [MACHINE_OFFLINE] = "OFFLINE",
        [MACHINE_IDLE] = "IDLE",
        [MACHINE_JOG] = "JOG",
        [MACHINE_RUN] = "RUN",
        [MACHINE_HOLD] = "HOLD",
        [MACHINE_PROBE] = "PROBE",
        [MACHINE_ALARM] = "ALARM",
        [MACHINE_MDI] = "MDI",
    };

    return names[state];
}

const char* model_axis_name(enum axis axis)
{
    static const char* const names[] = {"X", "Y", "Z"};

    return names[axis];
}

const char* model_probe_name(enum probe_target target)
{
    static const char* const names[] = {
        [PROBE_BACK_LEFT] = "Back-left corner",
        [PROBE_BACK] = "Back edge",
        [PROBE_BACK_RIGHT] = "Back-right corner",
        [PROBE_LEFT] = "Left edge",
        [PROBE_TOP] = "Top face",
        [PROBE_RIGHT] = "Right edge",
        [PROBE_FRONT_LEFT] = "Front-left corner",
        [PROBE_FRONT] = "Front edge",
        [PROBE_FRONT_RIGHT] = "Front-right corner",
    };

    return names[target];
}

void model_format_um(int32_t um, char* buf, uint32_t len)
{
    const uint32_t mag = (uint32_t)abs(um);

    snprintf(
        buf,
        len,
        "%s%u.%03u",
        um < 0 ? "-" : "",
        mag / 1000U,
        mag % 1000U);
}

void model_format_step(uint8_t step, char* buf, uint32_t len)
{
    static const char* const names[MODEL_STEP_COUNT] = {"0.01", "0.1", "1"};

    snprintf(buf, len, "%s", names[step]);
}
