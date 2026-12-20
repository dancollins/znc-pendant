#ifndef ZNC_COMMS_LINK_H_
#define ZNC_COMMS_LINK_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

int link_init(void);
bool link_send(const uint8_t* data, size_t len);
size_t link_read(uint8_t* buf, size_t cap);

#endif
