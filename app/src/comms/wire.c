#include "wire.h"

#include <string.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/crc.h>

#define FLAG_DEADMAN 0x01
#define FLAG_JOG_PAGE 0x02
#define FLAG_SPINDLE_EDIT 0x04
#define CRC_SEED 0xFFFF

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
    sys_put_le16(crc16_itu_t(CRC_SEED, payload, len), &payload[len]);
    return cobs_encode(payload, len + WIRE_CRC_LEN, out, cap);
}

size_t wire_encode_pendant(
    const struct pendant_state* p, uint8_t* out, size_t cap)
{
    uint8_t b[WIRE_PENDANT_LEN + WIRE_CRC_LEN];

    b[0] = WIRE_PENDANT_TYPE;
    b[1] = p->seq;
    b[2] = p->deadman ? FLAG_DEADMAN : 0;
    b[2] |= p->jog_page ? FLAG_JOG_PAGE : 0;
    b[2] |= p->spindle_edit ? FLAG_SPINDLE_EDIT : 0;
    b[3] = p->axis;
    b[4] = p->step;
    sys_put_le32((uint32_t)p->jog_count, &b[5]);
    sys_put_le16(p->action_id, &b[9]);
    b[11] = p->action;
    b[12] = p->arg;
    sys_put_le16(p->spindle_rpm, &b[13]);
    sys_put_le16(p->spindle_override, &b[15]);
    for (int i = 0; i < WIRE_PARAM_COUNT; i++) {
        sys_put_le32((uint32_t)p->params[i], &b[17 + 4 * i]);
    }
    return finish(b, WIRE_PENDANT_LEN, out, cap);
}

size_t wire_encode_host(const struct host_state* h, uint8_t* out, size_t cap)
{
    uint8_t b[WIRE_HOST_LEN + WIRE_CRC_LEN];

    b[0] = WIRE_HOST_TYPE;
    b[1] = h->seq;
    b[2] = h->state;
    for (int i = 0; i < 3; i++) {
        sys_put_le32((uint32_t)h->pos_um[i], &b[3 + 4 * i]);
    }
    sys_put_le16(h->action_ack, &b[15]);
    b[17] = h->action_result;
    sys_put_le32(h->line, &b[18]);
    sys_put_le32(h->lines, &b[22]);
    sys_put_le16(h->feed_override, &b[26]);
    sys_put_le16(h->spindle_override, &b[28]);
    sys_put_le16(h->spindle_rpm, &b[30]);
    sys_put_le16(h->feed, &b[32]);
    sys_put_le16(h->tool, &b[34]);
    sys_put_le32(h->run_time, &b[36]);
    b[40] = h->limits;
    b[41] = h->flags;
    b[42] = h->page;
    memcpy(&b[43], h->page_data, WIRE_PAGE_SIZE);
    return finish(b, WIRE_HOST_LEN, out, cap);
}

static bool parse_host(const uint8_t* b, size_t len, struct host_state* h)
{
    if (len != WIRE_HOST_LEN + WIRE_CRC_LEN || b[0] != WIRE_HOST_TYPE) {
        return false;
    }
    if (crc16_itu_t(CRC_SEED, b, WIRE_HOST_LEN) !=
        sys_get_le16(&b[WIRE_HOST_LEN])) {
        return false;
    }
    h->seq = b[1];
    h->state = b[2];
    for (int i = 0; i < 3; i++) {
        h->pos_um[i] = (int32_t)sys_get_le32(&b[3 + 4 * i]);
    }
    h->action_ack = sys_get_le16(&b[15]);
    h->action_result = b[17];
    h->line = sys_get_le32(&b[18]);
    h->lines = sys_get_le32(&b[22]);
    h->feed_override = sys_get_le16(&b[26]);
    h->spindle_override = sys_get_le16(&b[28]);
    h->spindle_rpm = sys_get_le16(&b[30]);
    h->feed = sys_get_le16(&b[32]);
    h->tool = sys_get_le16(&b[34]);
    h->run_time = sys_get_le32(&b[36]);
    h->limits = b[40];
    h->flags = b[41];
    h->page = b[42];
    memcpy(h->page_data, &b[43], WIRE_PAGE_SIZE);
    return true;
}

bool wire_decode_host(
    struct wire_decoder* d, uint8_t byte, struct host_state* out)
{
    uint8_t raw[WIRE_HOST_FRAME_MAX];
    bool ok;

    if (byte != 0) {
        if (d->len < sizeof(d->buf)) {
            d->buf[d->len++] = byte;
        } else {
            d->overflow = true;
        }
        return false;
    }
    if (d->len == 0) {
        return false;
    }
    ok = !d->overflow && parse_host(raw, cobs_decode(d->buf, d->len, raw), out);
    if (!ok) {
        d->bad++;
    }
    d->len = 0;
    d->overflow = false;
    return ok;
}
