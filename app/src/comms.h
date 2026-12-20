#ifndef ZNC_COMMS_H_
#define ZNC_COMMS_H_

#include <stdbool.h>

#include "model.h"

bool comms_submit(const struct cmd* cmd);

void host_init(void);
void host_send(const struct cmd* cmd);
void host_tick(void);

#endif
