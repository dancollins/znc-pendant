#include "input.h"

#include <lvgl.h>
#include <zephyr/device.h>
#include <zephyr/input/input.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>

static atomic_t deadman;
static atomic_t wheel;
static atomic_t wheel_held;
static atomic_t mute;

bool input_deadman_held(void)
{
    return input_button_down() && atomic_get(&mute) == 0;
}

bool input_button_down(void)
{
    return atomic_get(&deadman) != 0;
}

bool input_active(void)
{
    return input_button_down() || atomic_get(&wheel) != 0;
}

void input_mute(bool muted)
{
    atomic_set(&mute, muted ? 1 : 0);
}

int32_t input_take_wheel(int32_t* held)
{
    *held = (int32_t)atomic_set(&wheel_held, 0);
    return (int32_t)atomic_set(&wheel, 0);
}

void input_set_deadman(bool held)
{
    atomic_set(&deadman, held ? 1 : 0);
}

void input_wheel(int32_t detents)
{
    if (atomic_get(&mute) != 0) {
        return;
    }
    if (atomic_get(&deadman) != 0) {
        atomic_add(&wheel_held, detents);
    }
    atomic_add(&wheel, detents);
}

#if DT_NODE_HAS_STATUS_OKAY(DT_ALIAS(deadman))
#define DEADMAN DT_ALIAS(deadman)

static void deadman_cb(struct input_event* evt, void* user_data)
{
    ARG_UNUSED(user_data);
    if (evt->type == INPUT_EV_KEY &&
        evt->code == DT_PROP(DEADMAN, zephyr_code)) {
        input_set_deadman(evt->value != 0);
    }
}
INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(DT_PARENT(DEADMAN)), deadman_cb, NULL);
#endif

#if DT_NODE_HAS_STATUS_OKAY(DT_ALIAS(mpg))
static void mpg_cb(struct input_event* evt, void* user_data)
{
    ARG_UNUSED(user_data);
    if (evt->type != INPUT_EV_REL || evt->code != INPUT_REL_WHEEL) {
        return;
    }
    input_wheel(evt->value);
}
INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(DT_ALIAS(mpg)), mpg_cb, NULL);
#endif

#if DT_HAS_CHOSEN(zephyr_touch) && !defined(CONFIG_APP_TOUCH_RAW)
#define WINDOW 5

static struct
{
    struct k_spinlock lock;
    int32_t pend_x;
    int32_t pend_y;
    int32_t xs[WINDOW];
    int32_t ys[WINDOW];
    uint8_t count;
    uint8_t head;
    int32_t x;
    int32_t y;
    bool pressed;
    bool ignore;
} touch;

static int32_t median(const int32_t* v, uint8_t n)
{
    int32_t s[WINDOW];

    for (uint8_t i = 0; i < n; i++) {
        s[i] = v[i];
        for (uint8_t j = i; j > 0 && s[j - 1] > s[j]; j--) {
            const int32_t t = s[j];

            s[j] = s[j - 1];
            s[j - 1] = t;
        }
    }
    return s[n / 2];
}

static void touch_cb(struct input_event* evt, void* user_data)
{
    ARG_UNUSED(user_data);
    k_spinlock_key_t key = k_spin_lock(&touch.lock);

    if (evt->code == INPUT_ABS_X) {
        touch.pend_x = evt->value;
    } else if (evt->code == INPUT_ABS_Y) {
        touch.pend_y = evt->value;
    } else if (evt->code == INPUT_BTN_TOUCH && evt->value != 0) {
        if (!touch.pressed) {
            touch.count = 0;
            touch.head = 0;
            touch.pressed = true;
        }
        touch.xs[touch.head] = touch.pend_x;
        touch.ys[touch.head] = touch.pend_y;
        touch.head = (touch.head + 1) % WINDOW;
        touch.count = MIN(touch.count + 1, WINDOW);
        touch.x = median(touch.xs, touch.count);
        touch.y = median(touch.ys, touch.count);
    } else if (evt->code == INPUT_BTN_TOUCH) {
        touch.pressed = false;
    }

    k_spin_unlock(&touch.lock, key);
}
INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(DT_CHOSEN(zephyr_touch)), touch_cb, NULL);

static void touch_read(lv_indev_t* indev, lv_indev_data_t* data)
{
    ARG_UNUSED(indev);
    k_spinlock_key_t key = k_spin_lock(&touch.lock);

    data->point.x = touch.x;
    data->point.y = touch.y;
    if (atomic_get(&mute) != 0) {
        touch.ignore = true;
    } else if (!touch.pressed) {
        touch.ignore = false;
    }
    data->state = LV_INDEV_STATE_RELEASED;
    if (touch.pressed && !touch.ignore) {
        data->state = LV_INDEV_STATE_PRESSED;
    }

    k_spin_unlock(&touch.lock, key);
}

void input_init(void)
{
    lv_indev_t* indev = lv_indev_create();

    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, touch_read);
}
#else
void input_init(void)
{
}
#endif
