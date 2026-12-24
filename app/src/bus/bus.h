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
    MACHINE_ESTOP,
    MACHINE_OFF,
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
    ACTION_POWER_ON,
    ACTION_POWER_OFF,
    ACTION_SPINDLE,
    ACTION_CLEAR_ROTATION,
};

enum spindle_dir
{
    SPINDLE_OFF,
    SPINDLE_CW,
    SPINDLE_CCW,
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
    PROBE_IN_BACK_LEFT,
    PROBE_IN_BACK,
    PROBE_IN_BACK_RIGHT,
    PROBE_IN_LEFT,
    PROBE_IN_FLOOR,
    PROBE_IN_RIGHT,
    PROBE_IN_FRONT_LEFT,
    PROBE_IN_FRONT,
    PROBE_IN_FRONT_RIGHT,
    PROBE_BOSS,
    PROBE_HOLE,
    PROBE_WEB_X,
    PROBE_WEB_Y,
    PROBE_SLOT_X,
    PROBE_SLOT_Y,
    PROBE_ANGLE_FRONT,
    PROBE_ANGLE_LEFT,
    PROBE_ANGLE_BACK,
    PROBE_ANGLE_RIGHT,
    PROBE_CALIBRATE,
    PROBE_RUNOUT,
    PROBE_TARGET_COUNT,
};

#define PROBE_GRID_COUNT 9
#define PROBE_PARAM_COUNT 4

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
    int32_t params[PROBE_PARAM_COUNT];
};

#define BUS_LIMIT_MIN(axis) BIT(2 * (axis))
#define BUS_LIMIT_MAX(axis) BIT(2 * (axis) + 1)

struct probe_settings
{
    uint16_t along_cmm;
    uint16_t depth_cmm;
    uint16_t step_out_cmm;
    uint16_t max_seek_cmm;
    uint8_t cal_touches;
    int32_t rotation_mdeg;
};

struct spindle_settings
{
    uint16_t min_rpm;
    uint16_t max_rpm;
    uint16_t default_rpm;
    uint16_t min_override;
    uint16_t max_override;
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
    bool at_safe_z;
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
