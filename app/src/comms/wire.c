#include "wire.h"

#include <string.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/crc.h>
#include <zephyr/sys/util.h>

static size_t cobs_encode(
    const uint8_t* in, size_t len, uint8_t* out, size_t cap)
{
    size_t code_at = 0;
    size_t o = 1;
    uint8_t code = 1;

    if (cap < len + 2) {
        return 0;
    }
    for (size_t i = 0; i < len; i++) {
        if (in[i] == 0) {
            out[code_at] = code;
            code_at = o++;
            code = 1;
        } else {
            out[o++] = in[i];
            code++;
            if (code == 0xFF) {
                out[code_at] = code;
                code_at = o++;
                code = 1;
            }
        }
    }
    out[code_at] = code;
    out[o++] = 0;
    return o;
}

static size_t cobs_decode(const uint8_t* in, size_t len, uint8_t* out)
{
    size_t i = 0;
    size_t o = 0;

    while (i < len) {
        const uint8_t code = in[i];
        const size_t end = i + code;

        if (code == 0 || end > len) {
            return 0;
        }
        for (size_t j = i + 1; j < end; j++) {
            out[o++] = in[j];
        }
        i = end;
        if (code < 0xFF && i < len) {
            out[o++] = 0;
        }
    }
    return o;
}

static size_t finish(uint8_t* payload, size_t len, uint8_t* out, size_t cap)
{
    sys_put_le16(crc16_itu_t(WIRE_CRC_SEED, payload, len), &payload[len]);
    return cobs_encode(payload, len + WIRE_CRC_LEN, out, cap);
}

size_t wire_encode_pendant(
    const struct pendant_state* p, uint8_t* out, size_t cap)
{
    uint8_t b[WIRE_PENDANT_LEN + WIRE_CRC_LEN];

    protocol_put_pendant(b, p);
    return finish(b, WIRE_PENDANT_LEN, out, cap);
}

size_t wire_encode_version(const char* version, uint8_t* out, size_t cap)
{
    uint8_t b[WIRE_VERSION_LEN + WIRE_CRC_LEN];
    struct version_state v = {0};

    memcpy(v.version, version, MIN(strlen(version), sizeof(v.version)));
    protocol_put_version(b, &v);
    return finish(b, WIRE_VERSION_LEN, out, cap);
}

static enum wire_result parse_host(
    struct wire_decoder* d, const uint8_t* b, size_t len, struct host_state* h)
{
    if (len < WIRE_HEADER_LEN + WIRE_CRC_LEN || b[0] != WIRE_HOST_TYPE) {
        return WIRE_NOTHING;
    }
    len -= WIRE_CRC_LEN;
    if (crc16_itu_t(WIRE_CRC_SEED, b, len) != sys_get_le16(&b[len])) {
        return WIRE_NOTHING;
    }
    d->protocol = sys_get_le16(&b[1]);
    if (PROTOCOL_VERSION == 0 || d->protocol != PROTOCOL_VERSION) {
        return WIRE_OTHER_PROTOCOL;
    }
    if (len != WIRE_HOST_LEN) {
        return WIRE_NOTHING;
    }
    protocol_get_host(b, h);
    return WIRE_HOST_FRAME;
}

enum wire_result wire_decode_host(
    struct wire_decoder* d, uint8_t byte, struct host_state* out)
{
    uint8_t raw[WIRE_MAX_ENCODED];
    enum wire_result result = WIRE_NOTHING;

    if (byte != 0) {
        if (d->len < sizeof(d->buf)) {
            d->buf[d->len++] = byte;
        } else {
            d->overflow = true;
        }
        return WIRE_NOTHING;
    }
    if (d->len == 0) {
        return WIRE_NOTHING;
    }
    if (!d->overflow) {
        result = parse_host(d, raw, cobs_decode(d->buf, d->len, raw), out);
    }
    if (result == WIRE_NOTHING) {
        d->bad++;
    }
    d->len = 0;
    d->overflow = false;
    return result;
}
