#ifndef ZNC_FW_ID_H_
#define ZNC_FW_ID_H_

#include <stdint.h>

#define FW_ID_FORMAT 1
#define FW_ID_FLASH_OFFSET 0x1000

struct fw_id
{
    char magic[8];
    uint16_t format;
    uint16_t protocol;
    uint32_t flash_offset;
    char git[16];
    char board[32];
};

const char* fw_git_version(void);

#endif
