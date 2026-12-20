#ifndef ZNC_COMMS_HOST_SIM_H_
#define ZNC_COMMS_HOST_SIM_H_

#include "wire.h"

void host_sim_exchange(const struct pendant_state* p, struct host_state* h);
void host_sim_unhome(void);

#endif
