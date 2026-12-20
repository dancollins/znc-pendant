#include "toast.h"

#include <zephyr/kernel.h>
#include <zephyr/smf.h>

#include "fonts/font_sans_16.h"
#include "theme.h"
#include "widgets.h"

#define TOAST_MS 1500

enum toast_state
{
    TOAST_HIDDEN,
    TOAST_SHOWN,
};

static struct
{
    struct smf_ctx ctx;
    const char* pending;
    int64_t until;
    lv_obj_t* box;
    lv_obj_t* label;
} toast;

static const struct smf_state toast_states[];

static void hidden_entry(void* obj)
{
    ARG_UNUSED(obj);
    lv_obj_set_hidden(toast.box, true);
}

static enum smf_state_result hidden_run(void* obj)
{
    ARG_UNUSED(obj);
    if (toast.pending != NULL) {
        smf_set_state(SMF_CTX(&toast), &toast_states[TOAST_SHOWN]);
    }
    return SMF_EVENT_HANDLED;
}

static void shown_entry(void* obj)
{
    ARG_UNUSED(obj);
    lv_label_set_text(toast.label, toast.pending);
    toast.pending = NULL;
    toast.until = k_uptime_get() + TOAST_MS;
    lv_obj_set_hidden(toast.box, false);
}

static enum smf_state_result shown_run(void* obj)
{
    if (toast.pending != NULL) {
        shown_entry(obj);
    } else if (k_uptime_get() >= toast.until) {
        smf_set_state(SMF_CTX(&toast), &toast_states[TOAST_HIDDEN]);
    }
    return SMF_EVENT_HANDLED;
}

static const struct smf_state toast_states[] = {
    [TOAST_HIDDEN] =
        SMF_CREATE_STATE(hidden_entry, hidden_run, NULL, NULL, NULL),
    [TOAST_SHOWN] = SMF_CREATE_STATE(shown_entry, shown_run, NULL, NULL, NULL),
};

void toast_create(lv_obj_t* parent)
{
    toast.box = ui_box(parent, UI_BODY_X, UI_STRIP_Y, UI_BODY_W, UI_STRIP_H);
    lv_obj_set_style_radius(toast.box, UI_RADIUS, 0);
    ui_style_fill(toast.box, C_WARN_BG);
    ui_style_outline(toast.box, C_WARN, 1);
    toast.label = ui_label(toast.box, &font_sans_16, C_WARN, "");
    lv_obj_center(toast.label);
    smf_set_initial(SMF_CTX(&toast), &toast_states[TOAST_HIDDEN]);
}

void toast_show(const char* text)
{
    toast.pending = text;
}

void toast_step(void)
{
    smf_run_state(SMF_CTX(&toast));
}
