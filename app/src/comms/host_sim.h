#ifndef ZNC_COMMS_HOST_SIM_H_
#define ZNC_COMMS_HOST_SIM_H_

#include "bus/bus.h"
#include "wire.h"

uint16_t host_sim_exchange(const struct pendant_state* p, struct host_state* h);
void host_sim_set_protocol(uint16_t protocol);
void host_sim_unhome(void);
void host_sim_power_off(void);
void host_sim_message(enum message_kind kind, const char* text);

#endif
