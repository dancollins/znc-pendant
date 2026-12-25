#include <stdio.h>

#include "wire.h"

static void show(const uint8_t* data, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        printf("%02x", data[i]);
    }
    printf("\n");
}

static void show_host(const struct host_state* h)
{
    printf(
        "host %u %u %d %d %d %u %u %u %u %u %u %u %u %u %u %u %u %u ",
        h->seq,
        h->state,
        h->pos_um[0],
        h->pos_um[1],
        h->pos_um[2],
        h->action_ack,
        h->action_result,
        h->line,
        h->lines,
        h->feed_override,
        h->spindle_override,
        h->spindle_rpm,
        h->feed,
        h->tool,
        h->run_time,
        h->limits,
        h->flags,
        h->page);
    show(h->page_data, sizeof(h->page_data));
}

static void show_page(const struct host_state* h)
{
    uint8_t again[WIRE_PAGE_SIZE] = {0};

    if (h->page == WIRE_PAGE_PROBE) {
        struct probe_settings p;

        protocol_get_probe(h->page_data, &p);
        printf(
            "probe %u %u %u %u %u %d\n",
            p.along_cmm,
            p.depth_cmm,
            p.step_out_cmm,
            p.max_seek_cmm,
            p.cal_touches,
            p.rotation_mdeg);
        protocol_put_probe(again, &p);
        show(again, sizeof(again));
    }
}

int main(void)
{
    const struct pendant_state p = {
        .seq = 7,
        .flags = WIRE_PENDANT_DEADMAN | WIRE_PENDANT_SPINDLE_EDIT,
        .axis = AXIS_Z,
        .step = 1,
        .jog_count = -123456,
        .action_id = 513,
        .action = ACTION_PROBE,
        .arg = PROBE_HOLE | WIRE_PROBE_ZERO,
        .spindle_rpm = 18200,
        .spindle_override = 135,
        .params = {50000, -80000, 3, 2000000000},
    };
    struct wire_decoder decoder = {0};
    struct host_state host = {0};
    uint8_t out[WIRE_PENDANT_SEND_MAX];
    int byte;

    show(out, wire_encode_pendant(&p, out, sizeof(out)));
    show(out, wire_encode_version("49185c5+", out, sizeof(out)));
    while ((byte = getchar()) != EOF) {
        const enum wire_result result =
            wire_decode_host(&decoder, (uint8_t)byte, &host);

        if (result == WIRE_HOST_FRAME) {
            show_host(&host);
            show_page(&host);
        } else if (result == WIRE_OTHER_PROTOCOL) {
            printf("other %u\n", decoder.protocol);
        }
    }
    printf("bad %u\n", decoder.bad);
    return 0;
}
