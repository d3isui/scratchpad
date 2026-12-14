#pragma once
#include <stdbool.h>
#include <stdint.h>

// Persistent settings, stored in the last 4 KB sector of the first 2 MB of flash.
typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t ppr;          // encoder pulses per revolution (counts = 4 x ppr), for status display
    uint16_t fader_min;    // calibrated raw ADC endpoints (0..4095)
    uint16_t fader_max;
    uint8_t reverse;       // flip platter direction
    uint8_t fader_invert;  // flip fader direction
    uint8_t fader_enabled;
    uint8_t midi_channel;  // 0..15
    uint8_t reserved[16];
    uint32_t checksum;
} settings_t;

extern settings_t g_settings;

void settings_defaults(settings_t* s);
void settings_load(void);
bool settings_save(void);
