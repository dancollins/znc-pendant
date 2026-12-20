#include "model.h"

#include <stdio.h>
#include <stdlib.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(model, LOG_LEVEL_INF);

const int32_t model_step_um[MODEL_STEP_COUNT] = {10, 100, 1000};

static struct model model = {
    .state = MACHINE_OFFLINE,
    .axis = AXIS_X,
    .step = 1,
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

bool model_jog_target(int32_t detents, struct cmd* out)
{
    struct model* m = model_lock();
    const bool enabled = m->jog_enabled;

    *out = (struct cmd){
        .type = CMD_JOG,
        .axis = m->axis,
        .distance_um = detents * model_step_um[m->step],
    };
    model_unlock(false);
    return enabled;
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
