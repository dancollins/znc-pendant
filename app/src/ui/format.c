#include "format.h"

#include <stdio.h>
#include <stdlib.h>

const char* format_state_name(enum machine_state state)
{
    static const char* const names[MACHINE_STATE_COUNT] = {
        [MACHINE_OFFLINE] = "OFFLINE",
        [MACHINE_IDLE] = "IDLE",
        [MACHINE_JOG] = "JOG",
        [MACHINE_RUN] = "RUN",
        [MACHINE_HOLD] = "HOLD",
        [MACHINE_PROBE] = "PROBE",
        [MACHINE_ALARM] = "ALARM",
        [MACHINE_MDI] = "MDI",
    };

    return state < MACHINE_STATE_COUNT ? names[state] : names[MACHINE_OFFLINE];
}

const char* format_axis_name(enum axis axis)
{
    static const char* const names[AXIS_COUNT] = {"X", "Y", "Z"};

    return names[axis];
}

const char* format_probe_name(enum probe_target target)
{
    static const char* const names[PROBE_TARGET_COUNT] = {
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

void format_um(int32_t um, char* buf, uint32_t len)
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

void format_step(uint8_t step, char* buf, uint32_t len)
{
    static const char* const names[JOG_STEP_COUNT] = {"0.01", "0.1", "1"};

    snprintf(buf, len, "%s", names[step]);
}
