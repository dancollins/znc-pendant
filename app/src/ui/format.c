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
        [MACHINE_HOMING] = "HOMING",
        [MACHINE_ESTOP] = "E-STOP",
        [MACHINE_OFF] = "OFF",
    };

    return state < MACHINE_STATE_COUNT ? names[state] : names[MACHINE_OFFLINE];
}

const char* format_axis_name(enum axis axis)
{
    static const char* const names[AXIS_COUNT] = {"X", "Y", "Z"};

    return names[axis];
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

void format_um_short(int32_t um, char* buf, uint32_t len)
{
    const int32_t hundredths = um / 10;
    const uint32_t mag = (uint32_t)abs(hundredths);

    snprintf(
        buf,
        len,
        "%s%u.%02u",
        hundredths < 0 ? "-" : "",
        mag / 100U,
        mag % 100U);
}

void format_cmm(uint16_t cmm, char* buf, uint32_t len)
{
    if (cmm % 100U == 0) {
        snprintf(buf, len, "%u mm", cmm / 100U);
    } else if (cmm % 10U == 0) {
        snprintf(buf, len, "%u.%u mm", cmm / 100U, (cmm % 100U) / 10U);
    } else {
        snprintf(buf, len, "%u.%02u mm", cmm / 100U, cmm % 100U);
    }
}

void format_step(uint8_t step, char* buf, uint32_t len)
{
    static const char* const names[JOG_STEP_COUNT] = {"0.01", "0.1", "1"};

    snprintf(buf, len, "%s", names[step]);
}

void format_mm(int32_t um, char* buf, uint32_t len)
{
    const uint32_t mag = (uint32_t)abs(um);
    uint32_t frac = mag % 1000U;
    int digits = 3;

    while (digits > 0 && frac % 10U == 0) {
        frac /= 10U;
        digits--;
    }
    if (digits == 0) {
        snprintf(buf, len, "%s%u", um < 0 ? "-" : "", mag / 1000U);
    } else {
        snprintf(
            buf,
            len,
            "%s%u.%0*u",
            um < 0 ? "-" : "",
            mag / 1000U,
            digits,
            frac);
    }
}
