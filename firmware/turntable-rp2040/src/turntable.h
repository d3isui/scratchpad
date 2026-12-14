#pragma once
#include <stdbool.h>
#include <stdint.h>

// Live state shared between the main loop and the console.
typedef struct {
    int32_t enc_count;      // raw encoder count (4 per pulse)
    int32_t rpm_x10;        // platter speed, RPM x 10
    uint16_t fader_raw;     // 0..4095
    uint16_t fader_value;   // 0..16383 after calibration
    uint32_t buttons;       // bit per button, 1 = pressed
    uint32_t midi_sent;
    uint32_t midi_dropped;
    bool cal_active;
    uint64_t cal_end_us;
    uint16_t cal_min, cal_max;
} tt_state_t;

extern tt_state_t g_state;

int tt_button_count(void);
const char* tt_button_name(int i);  // board label, e.g. "K1"
const char* tt_button_label(int i); // GP2040-CE label, e.g. "B1"
int tt_button_gpio(int i);
uint8_t tt_button_note(int i);

void tt_start_calibration(void);
void tt_reboot_to_bootloader(void);

void console_task(void);
void console_printf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
