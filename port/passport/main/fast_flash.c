#include "fast_flash.h"
#include "esp_attr.h"
#include "esp_rom_efuse.h"
#include "esp_rom_spiflash.h"
#include "freertos/FreeRTOS.h"
#include "rom/cache.h"
#include "soc/soc.h"

enum { WORDS = 256 };
static DRAM_ATTR uint32_t s_copy[WORDS];

// No code or constants from flash may be used in here: between suspend and resume there is no flash.
static void IRAM_ATTR __attribute__((noinline)) mode(esp_rom_spiflash_read_mode_t m) {
    const uint32_t held = Cache_Suspend_ICache();
    esp_rom_spiflash_config_readmode(m);
    Cache_Invalidate_ICache_All();
    Cache_Resume_ICache(held);
}

static bool IRAM_ATTR __attribute__((noinline)) same(const volatile uint32_t *p) {
    uint32_t wrong = 0;
    for (int i = 0; i < WORDS; i++) wrong |= p[i] ^ s_copy[i];
    return !wrong;
}

static bool IRAM_ATTR __attribute__((noinline)) change(const volatile uint32_t *p) {
    mode(ESP_ROM_SPIFLASH_QIO_MODE);
    const bool good = same(p);
    if (!good) mode(ESP_ROM_SPIFLASH_DIO_MODE);
    return good;
}

bool fast_flash(const void *probe) {
    const volatile uint32_t *p = (const volatile uint32_t *)probe;
    for (int i = 0; i < WORDS; i++) s_copy[i] = p[i];
    // Two more wires, GPIO 12 and 13, which nothing else on this board uses.
    esp_rom_spiflash_select_qio_pins(esp_rom_efuse_get_flash_wp_gpio(), esp_rom_efuse_get_flash_gpio_info());
    portDISABLE_INTERRUPTS();
    const bool good = change(p);
    portENABLE_INTERRUPTS();
    return good;
}

void read_ahead(const void *start, size_t size) {
    const struct autoload_config c = { .order = CACHE_AUTOLOAD_POSITIVE, .trigger = CACHE_AUTOLOAD_BOTH_TRIGGER, .ena0 = 1, .addr0 = (uint32_t)(uintptr_t)start, .size0 = size };
    Cache_Config_ICache_Autoload(&c);
    Cache_Enable_ICache_Autoload();
}
