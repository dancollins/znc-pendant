#ifndef ZNC_WIRE_H_
#define ZNC_WIRE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WIRE_PENDANT_TYPE 0x11
#define WIRE_HOST_TYPE 0x21
#define WIRE_PENDANT_LEN 33
#define WIRE_HOST_LEN 75
#define WIRE_MACHINE_HOMED 0x01
#define WIRE_SPINDLE_CW 0x02
#define WIRE_SPINDLE_CCW 0x04
#define WIRE_AT_SAFE_Z 0x08
#define WIRE_PAGE_SIZE 32
#define WIRE_PARAM_COUNT 4
#define WIRE_PROBE_ZERO 0x80
#define WIRE_MESSAGE_HEADER 2
#define WIRE_MESSAGE_CHUNK (WIRE_PAGE_SIZE - WIRE_MESSAGE_HEADER)
#define WIRE_MESSAGE_PARTS 3
#define WIRE_CRC_LEN 2
#define WIRE_ENCODED_MAX(len) ((len) + WIRE_CRC_LEN + 2)
#define WIRE_PENDANT_FRAME_MAX WIRE_ENCODED_MAX(WIRE_PENDANT_LEN)
#define WIRE_HOST_FRAME_MAX WIRE_ENCODED_MAX(WIRE_HOST_LEN)

enum wire_page
{
    WIRE_PAGE_FILE,
    WIRE_PAGE_LINE_TEXT,
    WIRE_PAGE_WORK_OFFSET,
    WIRE_PAGE_PROBE,
    WIRE_PAGE_PROMPT,
    WIRE_PAGE_MESSAGE_0,
    WIRE_PAGE_MESSAGE_1,
    WIRE_PAGE_MESSAGE_2,
    WIRE_PAGE_SPINDLE,
    WIRE_PAGE_COUNT,
};

struct pendant_state
{
    uint8_t seq;
    bool deadman;
    bool jog_page;
    bool spindle_edit;
    uint8_t axis;
    uint8_t step;
    int32_t jog_count;
    uint16_t action_id;
    uint8_t action;
    uint8_t arg;
    uint16_t spindle_rpm;
    uint16_t spindle_override;
    int32_t params[WIRE_PARAM_COUNT];
};

struct host_state
{
    uint8_t seq;
    uint8_t state;
    int32_t pos_um[3];
    uint16_t action_ack;
    uint8_t action_result;
    uint32_t line;
    uint32_t lines;
    uint16_t feed_override;
    uint16_t spindle_override;
    uint16_t spindle_rpm;
    uint16_t feed;
    uint16_t tool;
    uint32_t run_time;
    uint8_t limits;
    uint8_t flags;
    uint8_t page;
    uint8_t page_data[WIRE_PAGE_SIZE];
};

struct wire_decoder
{
    uint8_t buf[WIRE_HOST_FRAME_MAX];
    size_t len;
    bool overflow;
    uint32_t bad;
};

size_t wire_encode_pendant(
    const struct pendant_state* p, uint8_t* out, size_t cap);
size_t wire_encode_host(const struct host_state* h, uint8_t* out, size_t cap);
bool wire_decode_host(
    struct wire_decoder* d, uint8_t byte, struct host_state* out);

#endif
