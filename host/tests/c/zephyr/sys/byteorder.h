#ifndef TEST_BYTEORDER_H_
#define TEST_BYTEORDER_H_

#include <stdint.h>

static inline void sys_put_le16(uint16_t v, uint8_t* b)
{
    b[0] = (uint8_t)v;
    b[1] = (uint8_t)(v >> 8);
}

static inline uint16_t sys_get_le16(const uint8_t* b)
{
    return (uint16_t)(b[0] | (b[1] << 8));
}

#endif
