#include "popup.h"

#include "fonts/font_sans_14.h"
#include "fonts/font_sans_16.h"
#include "fonts/font_sans_20.h"
#include "theme.h"
#include "widgets.h"

#define CARD_W (UI_W - 2 * UI_PAD)
#define CARD_PAD 14
#define TEXT_W (CARD_W - 2 * CARD_PAD)
#define BACKDROP_OPA LV_OPA_70

static struct
{
    lv_obj_t* backdrop;
    lv_obj_t* card;
    lv_obj_t* title;
    lv_obj_t* text;
    uint8_t shown_id;
    uint8_t dismissed_id;
} popup;

void popup_dismiss(void)
{
    popup.dismissed_id = popup.shown_id;
    lv_obj_set_hidden(popup.backdrop, true);
}

static void backdrop_clicked(lv_event_t* e)
{
    ARG_UNUSED(e);
    popup_dismiss();
}

void popup_create(lv_obj_t* parent)
{
    lv_obj_t* hint;

    popup.backdrop = ui_box(parent, 0, 0, UI_W, UI_H);
    lv_obj_set_clickable(popup.backdrop, true);
    lv_obj_set_style_bg_color(popup.backdrop, C_BG, 0);
    lv_obj_set_style_bg_opa(popup.backdrop, BACKDROP_OPA, 0);
    lv_obj_add_event_cb(
        popup.backdrop,
        backdrop_clicked,
        LV_EVENT_CLICKED,
        NULL);

    popup.card = lv_obj_create(popup.backdrop);
    lv_obj_remove_style_all(popup.card);
    lv_obj_set_clickable(popup.card, false);
    lv_obj_set_scrollable(popup.card, false);
    lv_obj_set_width(popup.card, CARD_W);
    lv_obj_set_height(popup.card, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(popup.card, CARD_PAD, 0);
    lv_obj_set_style_pad_row(popup.card, 10, 0);
    lv_obj_set_flex_flow(popup.card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(
        popup.card,
        LV_FLEX_ALIGN_START,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_radius(popup.card, UI_RADIUS, 0);
    ui_style_fill(popup.card, C_S2);
    lv_obj_center(popup.card);

    popup.title = ui_label(popup.card, &font_sans_20, C_ALARM, "");

    popup.text = ui_label(popup.card, &font_sans_16, C_TX, "");
    lv_obj_set_width(popup.text, TEXT_W);
    lv_label_set_long_mode(popup.text, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_align(popup.text, LV_TEXT_ALIGN_CENTER, 0);

    hint =
        ui_label(popup.card, &font_sans_14, C_TX3, "Tap anywhere to dismiss");
    lv_obj_set_style_pad_top(hint, 6, 0);

    lv_obj_set_hidden(popup.backdrop, true);
}

bool popup_update(const struct ui_view* v)
{
    const struct machine_message* msg = &v->machine.message;
    const bool error = msg->kind == MESSAGE_ERROR;

    if (msg->id == 0 || msg->id == popup.dismissed_id) {
        lv_obj_set_hidden(popup.backdrop, true);
        return false;
    }
    if (msg->id != popup.shown_id) {
        popup.shown_id = msg->id;
        lv_label_set_text(popup.title, error ? "ERROR" : "MESSAGE");
        lv_obj_set_style_text_color(popup.title, error ? C_ALARM : C_ACC, 0);
        ui_style_outline(popup.card, error ? C_ALARM : C_ACC, 2);
        lv_label_set_text(popup.text, msg->text);
    }
    lv_obj_set_hidden(popup.backdrop, false);
    return true;
}
