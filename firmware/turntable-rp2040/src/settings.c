#include "settings.h"

#include <stddef.h>
#include <string.h>

#include "hardware/flash.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

#define SETTINGS_MAGIC 0x53435254u // "SCRT"
#define SETTINGS_VERSION 1
// Works on any board with at least 2 MB of flash (the firmware itself is far smaller).
#define SETTINGS_OFFSET ((2u * 1024u * 1024u) - FLASH_SECTOR_SIZE)

settings_t g_settings;

static uint32_t checksum(const settings_t* s) {
    const uint8_t* p = (const uint8_t*)s;
    uint32_t h = 2166136261u; // FNV-1a
    for (size_t i = 0; i < offsetof(settings_t, checksum); ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}

void settings_defaults(settings_t* s) {
    memset(s, 0, sizeof(*s));
    s->magic = SETTINGS_MAGIC;
    s->version = SETTINGS_VERSION;
    s->ppr = 1000;
    s->fader_min = 40;
    s->fader_max = 4055;
    s->reverse = 0;
    s->fader_invert = 0;
    s->fader_enabled = 1;
    s->midi_channel = 0;
}

void settings_load(void) {
    const settings_t* stored = (const settings_t*)(XIP_BASE + SETTINGS_OFFSET);
    if (stored->magic == SETTINGS_MAGIC && stored->version == SETTINGS_VERSION && stored->checksum == checksum(stored)) {
        g_settings = *stored;
    } else {
        settings_defaults(&g_settings);
    }
}

bool settings_save(void) {
    static uint8_t page[FLASH_PAGE_SIZE * 2] __attribute__((aligned(4)));
    _Static_assert(sizeof(settings_t) <= sizeof(page), "settings too large");
    g_settings.magic = SETTINGS_MAGIC;
    g_settings.version = SETTINGS_VERSION;
    g_settings.checksum = checksum(&g_settings);
    memset(page, 0xFF, sizeof(page));
    memcpy(page, &g_settings, sizeof(g_settings));
    // Interrupts off while flash is unavailable (~50 ms). USB tolerates the short pause.
    uint32_t irq = save_and_disable_interrupts();
    flash_range_erase(SETTINGS_OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(SETTINGS_OFFSET, page, sizeof(page));
    restore_interrupts(irq);
    const settings_t* stored = (const settings_t*)(XIP_BASE + SETTINGS_OFFSET);
    return memcmp(stored, &g_settings, sizeof(g_settings)) == 0;
}
