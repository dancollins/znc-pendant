#ifndef ZNC_WIRE_H_
#define ZNC_WIRE_H_

#include <protocol_def.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WIRE_CRC_LEN 2
#define WIRE_ENCODED_MAX(len) ((len) + WIRE_CRC_LEN + 2)
#define WIRE_PENDANT_FRAME_MAX WIRE_ENCODED_MAX(WIRE_PENDANT_LEN)
#define WIRE_VERSION_FRAME_MAX WIRE_ENCODED_MAX(WIRE_VERSION_LEN)
#define WIRE_PENDANT_SEND_MAX (WIRE_PENDANT_FRAME_MAX + WIRE_VERSION_FRAME_MAX)

enum wire_result
{
    WIRE_NOTHING,
    WIRE_HOST_FRAME,
    WIRE_OTHER_PROTOCOL,
};

struct wire_decoder
{
    uint8_t buf[WIRE_MAX_ENCODED];
    size_t len;
    bool overflow;
    uint32_t bad;
    uint16_t protocol;
};

size_t wire_encode_pendant(
    const struct pendant_state* p, uint8_t* out, size_t cap);
size_t wire_encode_version(const char* version, uint8_t* out, size_t cap);
enum wire_result wire_decode_host(
    struct wire_decoder* d, uint8_t byte, struct host_state* out);

#endif
