#ifndef ZNC_MODEL_H_
#define ZNC_MODEL_H_

#include <stdbool.h>
#include <stdint.h>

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
    MACHINE_STATE_COUNT,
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

enum cmd_type
{
    CMD_NONE,
    CMD_ZERO_AXIS,
    CMD_ZERO_ALL,
    CMD_GOTO_XY0,
    CMD_SAFE_Z,
    CMD_LOAD_PROBE,
    CMD_PROBE,
};

enum probe_mode
{
    PROBE_MEASURE,
    PROBE_ZERO,
};

struct cmd
{
    enum cmd_type type;
    enum axis axis;
    int32_t distance_um;
    enum probe_target target;
    enum probe_mode mode;
};

#define MODEL_STEP_COUNT 3
#define MODEL_TEXT_LEN 33
#define MODEL_BATTERY_NONE 0xFF

struct model
{
    enum machine_state state;
    int32_t pos_um[AXIS_COUNT];
    enum axis axis;
    uint8_t step;
    bool deadman;
    bool jog_enabled;
    bool link;
    uint8_t signal_bars;
    uint8_t battery_pct;
    uint32_t line;
    uint32_t lines;
    uint16_t feed_override;
    uint16_t spindle_override;
    uint16_t spindle_rpm;
    uint16_t feed;
    uint16_t tool;
    uint32_t run_time;
    char file[MODEL_TEXT_LEN];
    char line_text[MODEL_TEXT_LEN];
    char work_offset[MODEL_TEXT_LEN];
    struct cmd request;
    uint16_t request_id;
    bool request_pending;
    uint16_t result_id;
    uint8_t result;
    uint32_t version;
};

struct host_state;

extern const int32_t model_step_um[MODEL_STEP_COUNT];

void model_snapshot(struct model* out);
uint32_t model_version(void);

void model_select_axis(enum axis axis);
void model_select_step(uint8_t step);
void model_set_jog_enabled(bool enabled);
void model_request(const struct cmd* cmd);
uint8_t model_cmd_arg(const struct cmd* cmd);
void model_host_update(const struct host_state* h);
void model_set_link(bool ok, uint8_t bars);

void model_set_deadman(bool held);
struct model* model_lock(void);
void model_unlock(bool changed);

const char* model_state_name(enum machine_state state);
const char* model_axis_name(enum axis axis);
const char* model_probe_name(enum probe_target target);
void model_format_um(int32_t um, char* buf, uint32_t len);
void model_format_step(uint8_t step, char* buf, uint32_t len);

#endif
