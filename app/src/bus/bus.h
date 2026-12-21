#ifndef ZNC_BUS_H_
#define ZNC_BUS_H_

#include <stdbool.h>
#include <stdint.h>
#include <zephyr/sys/util.h>
#include <zephyr/zbus/zbus.h>

enum axis
{
    AXIS_X,
    AXIS_Y,
    AXIS_Z,
    AXIS_COUNT,
};

enum machine_state
{
    MACHINE_OFFLINE,
    MACHINE_IDLE,
    MACHINE_JOG,
    MACHINE_RUN,
    MACHINE_HOLD,
    MACHINE_PROBE,
    MACHINE_ALARM,
    MACHINE_MDI,
    MACHINE_HOMING,
    MACHINE_STATE_COUNT,
};

enum action
{
    ACTION_NONE,
    ACTION_ZERO_AXIS,
    ACTION_ZERO_ALL,
    ACTION_GOTO_XY0,
    ACTION_SAFE_Z,
    ACTION_LOAD_PROBE,
    ACTION_PROBE,
    ACTION_HOME_ALL,
    ACTION_RESUME,
};

enum probe_target
{
    PROBE_BACK_LEFT,
    PROBE_BACK,
    PROBE_BACK_RIGHT,
    PROBE_LEFT,
    PROBE_TOP,
    PROBE_RIGHT,
    PROBE_FRONT_LEFT,
    PROBE_FRONT,
    PROBE_FRONT_RIGHT,
    PROBE_TARGET_COUNT,
};

enum probe_mode
{
    PROBE_MEASURE,
    PROBE_ZERO,
};

enum request_result
{
    RESULT_PENDING,
    RESULT_DONE,
    RESULT_REJECTED,
    RESULT_FAILED,
};

#define JOG_STEP_COUNT 3
#define BUS_TEXT_LEN 33
#define BATTERY_NONE 0xFF
#define PROBE_TOOL 99
#define BUS_MESSAGE_LEN 91

extern const int32_t jog_step_um[JOG_STEP_COUNT];

struct controls_msg
{
    bool deadman;
    bool jog_page;
    enum axis axis;
    uint8_t step;
    int32_t jog_count;
};

struct request_msg
{
    uint16_t id;
    enum action action;
    enum axis axis;
    enum probe_target target;
    enum probe_mode mode;
};

#define BUS_LIMIT_MIN(axis) BIT(2 * (axis))
#define BUS_LIMIT_MAX(axis) BIT(2 * (axis) + 1)

struct probe_settings
{
    uint16_t along_cmm;
    uint16_t depth_cmm;
    uint16_t step_out_cmm;
    uint16_t max_seek_cmm;
};

enum message_kind
{
    MESSAGE_INFO,
    MESSAGE_ERROR,
};

struct machine_message
{
    uint8_t id;
    enum message_kind kind;
    char text[BUS_MESSAGE_LEN];
};

struct machine_msg
{
    bool link;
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
    char file[BUS_TEXT_LEN];
    char line_text[BUS_TEXT_LEN];
    char work_offset[BUS_TEXT_LEN];
    struct probe_settings probe;
    char prompt[BUS_TEXT_LEN];
    struct machine_message message;
};

struct power_msg
{
    uint8_t battery_pct;
};

ZBUS_CHAN_DECLARE(controls_chan, request_chan, machine_chan, power_chan);

#endif
