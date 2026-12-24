#include "comms.h"

#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/smf.h>
#include <zephyr/sys/byteorder.h>

#include "bus/bus.h"
#include "host_sim.h"
#include "link.h"
#include "wire.h"

LOG_MODULE_REGISTER(comms, LOG_LEVEL_INF);

#define COMMS_PERIOD_MS 10
#define COMMS_STACK_SIZE 4096
#define COMMS_PRIORITY 5
#define LINK_TIMEOUT_MS 100
#define PUB_TIMEOUT K_MSEC(5)
#define RX_CHUNK 64

enum link_state
{
    LINK_DOWN,
    LINK_UP,
};

static struct
{
    struct smf_ctx ctx;
    uint8_t seq;
    bool got;
    int64_t now;
    int64_t last_rx;
    struct host_state host;
    struct machine_msg machine;
    struct wire_decoder decoder;
    uint16_t dropped_id;
    struct machine_message incoming;
    uint8_t incoming_parts;
} comms;

static const struct smf_state link_states[];

static K_THREAD_STACK_DEFINE(comms_stack, COMMS_STACK_SIZE);
static struct k_thread comms_thread_data;

static uint8_t request_arg(const struct request_msg* r)
{
    switch (r->action) {
        case ACTION_ZERO_AXIS:
            return (uint8_t)r->axis;
        case ACTION_PROBE:
            if (r->mode == PROBE_ZERO) {
                return (uint8_t)(r->target | WIRE_PROBE_ZERO);
            }
            return (uint8_t)r->target;
        case ACTION_SPINDLE:
            return (uint8_t)r->dir;
        default:
            return 0;
    }
}

static void build_state(struct pendant_state* p)
{
    struct controls_msg c;
    struct request_msg r;

    zbus_chan_read(&controls_chan, &c, K_FOREVER);
    zbus_chan_read(&request_chan, &r, K_FOREVER);

    *p = (struct pendant_state){
        .seq = comms.seq++,
        .deadman = c.deadman,
        .jog_page = c.jog_page,
        .axis = (uint8_t)c.axis,
        .step = c.step,
        .jog_count = c.jog_count,
        .spindle_edit = c.spindle_edit,
        .spindle_rpm = c.spindle_rpm,
        .spindle_override = c.spindle_override,
    };
    if (r.id != 0 && r.action != ACTION_NONE && r.id != comms.machine.ack_id &&
        r.id != comms.dropped_id) {
        p->action_id = r.id;
        p->action = (uint8_t)r.action;
        p->arg = request_arg(&r);
        memcpy(p->params, r.params, sizeof(p->params));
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

static void copy_page(char* dst, const uint8_t* src)
{
    memcpy(dst, src, WIRE_PAGE_SIZE);
    dst[WIRE_PAGE_SIZE] = '\0';
}

static void apply_message_part(const struct host_state* h)
{
    const unsigned int part = h->page - WIRE_PAGE_MESSAGE_0;
    const uint8_t id = h->page_data[0];
    struct machine_message* in = &comms.incoming;

    if (id == 0) {
        return;
    }
    if (id != in->id) {
        *in = (struct machine_message){
            .id = id,
            .kind =
                h->page_data[1] == MESSAGE_ERROR ? MESSAGE_ERROR : MESSAGE_INFO,
        };
        comms.incoming_parts = 0;
    }
    memcpy(
        &in->text[part * WIRE_MESSAGE_CHUNK],
        &h->page_data[WIRE_MESSAGE_HEADER],
        WIRE_MESSAGE_CHUNK);
    comms.incoming_parts |= BIT(part);
    if (comms.incoming_parts == BIT_MASK(WIRE_MESSAGE_PARTS)) {
        in->text[BUS_MESSAGE_LEN - 1] = '\0';
        comms.machine.message = *in;
    }
}

BUILD_ASSERT(WIRE_MESSAGE_PARTS* WIRE_MESSAGE_CHUNK < BUS_MESSAGE_LEN);

static void apply_host(const struct host_state* h)
{
    struct machine_msg* m = &comms.machine;

    m->link = true;
    m->state = MACHINE_OFFLINE;
    if (h->state < MACHINE_STATE_COUNT) {
        m->state = (enum machine_state)h->state;
    }
    memcpy(m->pos_um, h->pos_um, sizeof(m->pos_um));
    m->ack_id = h->action_ack;
    m->result = (enum request_result)h->action_result;
    m->line = h->line;
    m->lines = h->lines;
    m->feed_override = h->feed_override;
    m->spindle_override = h->spindle_override;
    m->spindle_rpm = h->spindle_rpm;
    m->feed = h->feed;
    m->tool = h->tool;
    m->run_time = h->run_time;
    m->limits = h->limits;
    m->homed = (h->flags & WIRE_MACHINE_HOMED) != 0;
    m->at_safe_z = (h->flags & WIRE_AT_SAFE_Z) != 0;
    m->spindle_dir = SPINDLE_OFF;
    if ((h->flags & WIRE_SPINDLE_CW) != 0) {
        m->spindle_dir = SPINDLE_CW;
    } else if ((h->flags & WIRE_SPINDLE_CCW) != 0) {
        m->spindle_dir = SPINDLE_CCW;
    }
    if (h->page == WIRE_PAGE_FILE) {
        copy_page(m->file, h->page_data);
    } else if (h->page == WIRE_PAGE_LINE_TEXT) {
        copy_page(m->line_text, h->page_data);
    } else if (h->page == WIRE_PAGE_WORK_OFFSET) {
        copy_page(m->work_offset, h->page_data);
    } else if (h->page == WIRE_PAGE_PROBE) {
        m->probe = (struct probe_settings){
            .along_cmm = sys_get_le16(&h->page_data[0]),
            .depth_cmm = sys_get_le16(&h->page_data[2]),
            .step_out_cmm = sys_get_le16(&h->page_data[4]),
            .max_seek_cmm = sys_get_le16(&h->page_data[6]),
            .cal_touches = h->page_data[8],
            .rotation_mdeg = (int32_t)sys_get_le32(&h->page_data[9]),
        };
    } else if (h->page == WIRE_PAGE_PROMPT) {
        copy_page(m->prompt, h->page_data);
    } else if (h->page == WIRE_PAGE_SPINDLE) {
        m->spindle = (struct spindle_settings){
            .min_rpm = sys_get_le16(&h->page_data[0]),
            .max_rpm = sys_get_le16(&h->page_data[2]),
            .default_rpm = sys_get_le16(&h->page_data[4]),
            .min_override = sys_get_le16(&h->page_data[6]),
            .max_override = sys_get_le16(&h->page_data[8]),
        };
    } else if (
        h->page >= WIRE_PAGE_MESSAGE_0 && h->page <= WIRE_PAGE_MESSAGE_2) {
        apply_message_part(h);
    }
}

static void publish(void)
{
    if (zbus_chan_pub(&machine_chan, &comms.machine, PUB_TIMEOUT) != 0) {
        LOG_WRN("machine state not published");
    }
}

static void down_entry(void* obj)
{
    struct request_msg r;

    ARG_UNUSED(obj);
    zbus_chan_read(&request_chan, &r, K_FOREVER);
    comms.dropped_id = r.id;
    comms.machine.link = false;
    comms.machine.state = MACHINE_OFFLINE;
    publish();
    LOG_INF("link down");
}

static enum smf_state_result down_run(void* obj)
{
    ARG_UNUSED(obj);
    if (comms.got) {
        smf_set_state(SMF_CTX(&comms), &link_states[LINK_UP]);
    }
    return SMF_EVENT_HANDLED;
}

static void up_entry(void* obj)
{
    ARG_UNUSED(obj);
    apply_host(&comms.host);
    publish();
    LOG_INF("link up");
}

static enum smf_state_result up_run(void* obj)
{
    ARG_UNUSED(obj);
    if (comms.got) {
        apply_host(&comms.host);
        publish();
    } else if (comms.now - comms.last_rx >= LINK_TIMEOUT_MS) {
        smf_set_state(SMF_CTX(&comms), &link_states[LINK_DOWN]);
    }
    return SMF_EVENT_HANDLED;
}

static const struct smf_state link_states[] = {
    [LINK_DOWN] = SMF_CREATE_STATE(down_entry, down_run, NULL, NULL, NULL),
    [LINK_UP] = SMF_CREATE_STATE(up_entry, up_run, NULL, NULL, NULL),
};

static void comms_step(void)
{
    struct pendant_state p;

    comms.now = k_uptime_get();
    build_state(&p);
    comms.got = exchange(&p, &comms.host);
    if (comms.got) {
        comms.last_rx = comms.now;
    }
    smf_run_state(SMF_CTX(&comms));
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
    smf_set_initial(SMF_CTX(&comms), &link_states[LINK_DOWN]);
    while (true) {
        comms_step();
        k_msleep(COMMS_PERIOD_MS);
    }
}

void comms_start(void)
{
    k_thread_create(
        &comms_thread_data,
        comms_stack,
        K_THREAD_STACK_SIZEOF(comms_stack),
        comms_thread,
        NULL,
        NULL,
        NULL,
        COMMS_PRIORITY,
        0,
        K_NO_WAIT);
    k_thread_name_set(&comms_thread_data, "comms");
}
