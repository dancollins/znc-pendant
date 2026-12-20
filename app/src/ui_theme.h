#ifndef ZNC_UI_THEME_H_
#define ZNC_UI_THEME_H_

#include <lvgl.h>

#define C_BG lv_color_hex(0x0c0d0f)
#define C_S1 lv_color_hex(0x121315)
#define C_S2 lv_color_hex(0x191a1d)
#define C_S3 lv_color_hex(0x1e2023)
#define C_S4 lv_color_hex(0x26282c)
#define C_EDGE lv_color_hex(0x767981)
#define C_TX lv_color_hex(0xececee)
#define C_TX2 lv_color_hex(0xa3a6ad)
#define C_TX3 lv_color_hex(0x8d9098)
#define C_ACC lv_color_hex(0x5b93ff)
#define C_ACC_FILL lv_color_hex(0x2b66e0)
#define C_ACC_BG lv_color_hex(0x1e2f54)
#define C_WHITE lv_color_hex(0xffffff)
#define C_OK lv_color_hex(0x3ecf8e)
#define C_WARN lv_color_hex(0xf2b441)
#define C_WARN_BG lv_color_hex(0x493c25)
#define C_ALARM lv_color_hex(0xff6166)
#define C_AX_X lv_color_hex(0xff6b6b)
#define C_AX_Y lv_color_hex(0x4cd28a)
#define C_AX_Z lv_color_hex(0x6aa8ff)

#define UI_W 240
#define UI_H 320
#define UI_PAD 6
#define UI_GAP 4
#define UI_RADIUS 8
#define UI_BAR_H 32
#define UI_TAB_H 50
#define UI_TAB_Y (UI_H - UI_PAD - UI_TAB_H)
#define UI_BODY_X UI_PAD
#define UI_BODY_Y (UI_BAR_H + UI_PAD)
#define UI_BODY_W (UI_W - 2 * UI_PAD)
#define UI_STRIP_H 34
#define UI_STRIP_Y (UI_TAB_Y - UI_GAP - UI_STRIP_H)
#define UI_BODY_H (UI_STRIP_Y - UI_GAP - UI_BODY_Y)

extern const lv_font_t font_sans_16;
extern const lv_font_t font_sans_20;
extern const lv_font_t font_mono_28;

lv_obj_t* ui_box(lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h);
lv_obj_t* ui_label(
    lv_obj_t* parent,
    const lv_font_t* font,
    lv_color_t color,
    const char* text);
lv_obj_t* ui_button(
    lv_obj_t* parent,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    lv_event_cb_t cb,
    void* user_data);
void ui_style_outline(lv_obj_t* obj, lv_color_t border, int32_t width);
void ui_style_fill(lv_obj_t* obj, lv_color_t bg);

#endif
