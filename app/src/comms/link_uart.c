#include <string.h>
#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/ring_buffer.h>

#include "link.h"
#include "wire.h"

#define LINK_NODE DT_CHOSEN(znc_link_uart)
#define RX_RING_SIZE 512

BUILD_ASSERT(DT_PROP(LINK_NODE, current_speed) == WIRE_BAUD);

static const struct device* const uart = DEVICE_DT_GET(LINK_NODE);

RING_BUF_DECLARE(rx_ring, RX_RING_SIZE);

static uint8_t tx_buf[WIRE_PENDANT_SEND_MAX];
static size_t tx_len;
static size_t tx_pos;
static atomic_t tx_busy;

static void link_isr(const struct device* dev, void* user_data)
{
    ARG_UNUSED(user_data);

    uart_irq_update(dev);
    while (uart_irq_rx_ready(dev) > 0) {
        uint8_t b[32];
        const int n = uart_fifo_read(dev, b, sizeof(b));

        if (n <= 0) {
            break;
        }
        ring_buf_put(&rx_ring, b, (uint32_t)n);
    }
    if (uart_irq_tx_ready(dev) > 0) {
        if (tx_pos < tx_len) {
            const int n =
                uart_fifo_fill(dev, &tx_buf[tx_pos], (int)(tx_len - tx_pos));

            if (n > 0) {
                tx_pos += (size_t)n;
            }
        } else {
            uart_irq_tx_disable(dev);
            atomic_clear(&tx_busy);
        }
    }
}

int link_init(void)
{
    if (!device_is_ready(uart)) {
        return -ENODEV;
    }
    uart_irq_callback_set(uart, link_isr);
    uart_irq_rx_enable(uart);
    return 0;
}

bool link_send(const uint8_t* data, size_t len)
{
    if (len == 0 || len > sizeof(tx_buf) || !atomic_cas(&tx_busy, 0, 1)) {
        return false;
    }
    memcpy(tx_buf, data, len);
    tx_pos = 0;
    tx_len = len;
    uart_irq_tx_enable(uart);
    return true;
}

size_t link_read(uint8_t* buf, size_t cap)
{
    return ring_buf_get(&rx_ring, buf, (uint32_t)cap);
}
