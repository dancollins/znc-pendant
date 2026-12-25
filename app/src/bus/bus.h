#ifndef ZNC_BUS_H_
#define ZNC_BUS_H_

#include <protocol_def.h>
#include <stdbool.h>
#include <stdint.h>
#include <zephyr/sys/util.h>
#include <zephyr/zbus/zbus.h>

#define PROBE_GRID_COUNT PROBE_IN_BACK_LEFT

enum probe_mode
{
    PROBE_MEASURE,
    PROBE_ZERO,
};

#define BUS_TEXT_LEN (WIRE_PAGE_SIZE + 1)
#define BUS_MESSAGE_LEN (WIRE_MESSAGE_PARTS * WIRE_MESSAGE_CHUNK + 1)
#define BATTERY_NONE 0xFF

extern const int32_t jog_step_um[JOG_STEP_COUNT];

struct controls_msg
{
    bool deadman;
    bool jog_page;
    enum axis axis;
    uint8_t step;
    int32_t jog_count;
    bool spindle_edit;
    uint16_t spindle_rpm;
    uint16_t spindle_override;
};

struct request_msg
{
    uint16_t id;
    enum action action;
    enum axis axis;
    enum probe_target target;
    enum probe_mode mode;
    enum spindle_dir dir;
    int32_t params[WIRE_PARAM_COUNT];
};

#define BUS_LIMIT_MIN(axis) BIT(2 * (axis))
#define BUS_LIMIT_MAX(axis) BIT(2 * (axis) + 1)

struct machine_message
{
    uint8_t id;
    enum message_kind kind;
    char text[BUS_MESSAGE_LEN];
};

struct machine_msg
{
    bool link;
    bool mismatch;
    uint16_t host_protocol;
    enum machine_state state;
    int32_t pos_um[AXIS_COUNT];
    uint16_t ack_id;
    enum request_result result;
    uint32_t line;
    uint32_t lines;
    uint16_t feed_override;
    uint16_t spindle_override;
    uint16_t spindle_rpm;
    uint16_t feed;
    uint16_t tool;
    uint32_t run_time;
    uint8_t limits;
    bool homed;
    bool at_safe_z;
    bool spindle_wait;
    char file[BUS_TEXT_LEN];
    char line_text[BUS_TEXT_LEN];
    char work_offset[BUS_TEXT_LEN];
    struct probe_settings probe;
    char prompt[BUS_TEXT_LEN];
    struct machine_message message;
    enum spindle_dir spindle_dir;
    struct spindle_settings spindle;
};

struct power_msg
{
    uint8_t battery_pct;
};

ZBUS_CHAN_DECLARE(controls_chan, request_chan, machine_chan, power_chan);

#endif
