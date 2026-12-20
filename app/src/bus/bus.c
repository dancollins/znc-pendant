#include "bus.h"

const int32_t jog_step_um[JOG_STEP_COUNT] = {10, 100, 1000};

ZBUS_CHAN_DEFINE(
    controls_chan,
    struct controls_msg,
    NULL,
    NULL,
    ZBUS_OBSERVERS_EMPTY,
    ZBUS_MSG_INIT(.axis = AXIS_X, .step = 1));

ZBUS_CHAN_DEFINE(
    request_chan,
    struct request_msg,
    NULL,
    NULL,
    ZBUS_OBSERVERS_EMPTY,
    ZBUS_MSG_INIT(0));

ZBUS_CHAN_DEFINE(
    machine_chan,
    struct machine_msg,
    NULL,
    NULL,
    ZBUS_OBSERVERS_EMPTY,
    ZBUS_MSG_INIT(.state = MACHINE_OFFLINE));

ZBUS_CHAN_DEFINE(
    power_chan,
    struct power_msg,
    NULL,
    NULL,
    ZBUS_OBSERVERS_EMPTY,
    ZBUS_MSG_INIT(.battery_pct = BATTERY_NONE));
