#ifndef TEST_CRC_H_
#define TEST_CRC_H_

#include <stddef.h>
#include <stdint.h>

static inline uint16_t crc16_itu_t(uint16_t seed, const uint8_t* b, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        seed ^= (uint16_t)(b[i] << 8);
        for (int bit = 0; bit < 8; bit++) {
            seed =
                (uint16_t)((seed << 1) ^ ((seed & 0x8000) != 0 ? 0x1021 : 0));
        }
    }
    return seed;
}

#endif
