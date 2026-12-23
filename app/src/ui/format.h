#ifndef ZNC_UI_FORMAT_H_
#define ZNC_UI_FORMAT_H_

#include <stdint.h>

#include "bus/bus.h"

const char* format_state_name(enum machine_state state);
const char* format_axis_name(enum axis axis);
void format_um(int32_t um, char* buf, uint32_t len);
void format_um_short(int32_t um, char* buf, uint32_t len);
void format_cmm(uint16_t cmm, char* buf, uint32_t len);
void format_step(uint8_t step, char* buf, uint32_t len);
void format_mm(int32_t um, char* buf, uint32_t len);

#endif
