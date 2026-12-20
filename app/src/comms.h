#ifndef ZNC_COMMS_H_
#define ZNC_COMMS_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "wire.h"

void host_sim_exchange(const struct pendant_state* p, struct host_state* h);

int link_init(void);
bool link_send(const uint8_t* data, size_t len);
size_t link_read(uint8_t* buf, size_t cap);

#endif
