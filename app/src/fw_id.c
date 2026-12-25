#include "fw_id.h"

#include <git_version.h>
#include <protocol_def.h>
#include <zephyr/devicetree.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>

BUILD_ASSERT(sizeof(struct fw_id) == 64);
BUILD_ASSERT(IS_ENABLED(CONFIG_LITTLE_ENDIAN));
BUILD_ASSERT(sizeof(APP_GIT_VERSION) <= sizeof(((struct fw_id*)0)->git));
BUILD_ASSERT(sizeof(CONFIG_BOARD_TARGET) <= sizeof(((struct fw_id*)0)->board));
#ifdef CONFIG_SOC_ESP32
#define FW_ID_SECTION .fini.literal
BUILD_ASSERT(DT_REG_ADDR(DT_NODELABEL(boot_partition)) == FW_ID_FLASH_OFFSET);
#else
#define FW_ID_SECTION .znc_fw_id
#endif

const struct fw_id fw_id __used __aligned(4)
    Z_GENERIC_SECTION(FW_ID_SECTION) = {
        .magic = {'Z', 'N', 'C', '-', 'F', 'W', 'I', 'D'},
        .format = FW_ID_FORMAT,
        .protocol = PROTOCOL_VERSION,
        .flash_offset = FW_ID_FLASH_OFFSET,
        .git = APP_GIT_VERSION,
        .board = CONFIG_BOARD_TARGET,
};

static union
{
    struct fw_id id;
    uint32_t words[sizeof(struct fw_id) / sizeof(uint32_t)];
} copy;

static int fw_id_load(void)
{
    const volatile uint32_t* from = (const volatile uint32_t*)&fw_id;

    for (size_t i = 0; i < ARRAY_SIZE(copy.words); i++) {
        copy.words[i] = from[i];
    }
    return 0;
}

SYS_INIT(fw_id_load, APPLICATION, 0);

const char* fw_git_version(void)
{
    return copy.id.git;
}
