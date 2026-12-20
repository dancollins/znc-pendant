#include "comms.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "input.h"
#include "model.h"

LOG_MODULE_REGISTER(comms, LOG_LEVEL_INF);

#define COMMS_PERIOD_MS 10
#define COMMS_STACK_SIZE 4096
#define COMMS_PRIORITY 5
#define LINK_TIMEOUT_MS 100
#define QUALITY_WINDOW_MS 500
#define HOST_PERIOD_MS 20
#define RX_CHUNK 64

static struct
{
    uint8_t seq;
    uint32_t jog_count;
    int64_t last_rx;
    int64_t window_start;
    uint32_t window_frames;
    uint8_t bars;
    struct wire_decoder decoder;
} comms;

static void build_state(struct pendant_state* p)
{
    struct model m;
    const bool deadman = input_deadman_held();
    const int32_t detents = input_take_wheel();

    model_set_deadman(deadman);
    model_snapshot(&m);
    if (m.jog_enabled) {
        comms.jog_count += (uint32_t)detents;
    }

    *p = (struct pendant_state){
        .seq = comms.seq++,
        .deadman = deadman,
        .jog_page = m.jog_enabled,
        .axis = (uint8_t)m.axis,
        .step = m.step,
        .jog_count = (int32_t)comms.jog_count,
    };
    if (m.request_pending) {
        p->action_id = m.request_id;
        p->action = (uint8_t)m.request.type;
        p->arg = model_cmd_arg(&m.request);
    }
}

static bool exchange(const struct pendant_state* p, struct host_state* h)
{
    if (!IS_ENABLED(CONFIG_APP_LINK_UART)) {
        host_sim_exchange(p, h);
        return true;
    }

    uint8_t frame[WIRE_PENDANT_FRAME_MAX];
    uint8_t rx[RX_CHUNK];
    const size_t len = wire_encode_pendant(p, frame, sizeof(frame));
    bool got = false;
    size_t n;

    link_send(frame, len);
    while ((n = link_read(rx, sizeof(rx))) > 0) {
        for (size_t i = 0; i < n; i++) {
            got |= wire_decode_host(&comms.decoder, rx[i], h);
        }
    }
    return got;
}

static uint8_t quality_bars(uint32_t frames)
{
    const uint32_t expected = QUALITY_WINDOW_MS / HOST_PERIOD_MS;

    if (frames * 10 >= expected * 9) {
        return 4;
    }
    if (frames * 10 >= expected * 7) {
        return 3;
    }
    if (frames * 10 >= expected * 4) {
        return 2;
    }
    return frames > 0 ? 1 : 0;
}

static void comms_step(void)
{
    struct pendant_state p;
    struct host_state h;
    const int64_t now = k_uptime_get();

    build_state(&p);
    if (exchange(&p, &h)) {
        comms.last_rx = now;
        comms.window_frames++;
        model_host_update(&h);
    }

    if (now - comms.window_start >= QUALITY_WINDOW_MS) {
        comms.bars = quality_bars(comms.window_frames);
        if (!IS_ENABLED(CONFIG_APP_LINK_UART)) {
            comms.bars = 4;
        }
        comms.window_frames = 0;
        comms.window_start = now;
    }

    const bool ok = comms.last_rx != 0 && now - comms.last_rx < LINK_TIMEOUT_MS;

    model_set_link(ok, ok ? comms.bars : 0);
}

static void comms_thread(void* p1, void* p2, void* p3)
{
    ARG_UNUSED(p1);
    ARG_UNUSED(p2);
    ARG_UNUSED(p3);

    if (IS_ENABLED(CONFIG_APP_LINK_UART) && link_init() != 0) {
        LOG_ERR("link UART not ready");
        return;
    }
    comms.last_rx = 0;
    comms.bars = IS_ENABLED(CONFIG_APP_LINK_UART) ? 0 : 4;
    while (true) {
        comms_step();
        k_msleep(COMMS_PERIOD_MS);
    }
}

K_THREAD_DEFINE(
    comms_tid,
    COMMS_STACK_SIZE,
    comms_thread,
    NULL,
    NULL,
    NULL,
    COMMS_PRIORITY,
    0,
    0);
