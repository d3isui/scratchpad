// ScratchPad Turntable firmware for the RP2040 Advanced Breakout Board (v5.4E).
//
// Reads a quadrature rotary encoder (the platter), an analog fader and up to 16 buttons,
// and sends them as class-compliant USB MIDI. A USB serial console is included for
// calibration and diagnostics.
#include <stdlib.h>

#include "board_pins.h"
#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "hardware/pio.h"
#include "pico/bootrom.h"
#include "pico/stdlib.h"
#include "quadrature_encoder.pio.h"
#include "settings.h"
#include "tusb.h"
#include "turntable.h"

tt_state_t g_state;

// ---------------------------------------------------------------------------
// Buttons
// ---------------------------------------------------------------------------
typedef struct {
    const char* name;
    uint8_t gpio;
    const char* label;
    uint8_t note;
    uint8_t integ; // debounce integrator
    bool pressed;
} button_t;

#define X(n, g, l, note) {#n, g, l, note, 0, false},
static button_t buttons[] = {BUTTON_LIST(X)};
#undef X
#define NUM_BUTTONS ((int)(sizeof(buttons) / sizeof(buttons[0])))
#define DEBOUNCE_MS 4

int tt_button_count(void) { return NUM_BUTTONS; }
const char* tt_button_name(int i) { return buttons[i].name; }
const char* tt_button_label(int i) { return buttons[i].label; }
int tt_button_gpio(int i) { return buttons[i].gpio; }
uint8_t tt_button_note(int i) { return buttons[i].note; }

// ---------------------------------------------------------------------------
// MIDI out
// ---------------------------------------------------------------------------
static uint64_t last_activity_us;

static bool midi_send(uint8_t status, uint8_t d1, uint8_t d2) {
    if (!tud_midi_mounted()) return false;
    uint8_t msg[3] = {(uint8_t)(status | (g_settings.midi_channel & 0x0F)), (uint8_t)(d1 & 0x7F), (uint8_t)(d2 & 0x7F)};
    if (tud_midi_stream_write(0, msg, 3) != 3) {
        g_state.midi_dropped++;
        return false;
    }
    g_state.midi_sent++;
    last_activity_us = time_us_64();
    return true;
}

// ---------------------------------------------------------------------------
// Encoder (platter)
// ---------------------------------------------------------------------------
static PIO enc_pio = pio0;
static uint enc_sm;
static int32_t enc_sent;   // count already reported to the host
static int32_t rpm_last;   // count at the last RPM sample
static uint64_t rpm_last_us;

static void encoder_init(void) {
    // The decoder uses computed jumps and must sit at instruction 0.
    pio_add_program_at_offset(enc_pio, &quadrature_encoder_program, 0);
    enc_sm = (uint)pio_claim_unused_sm(enc_pio, true);
    // 500k steps/s is ~100x what a hand can do, and the slower sampling rejects glitches.
    quadrature_encoder_program_init(enc_pio, enc_sm, PIN_ENC_A, 500000);
    enc_sent = rpm_last = quadrature_encoder_get_count(enc_pio, enc_sm);
    rpm_last_us = time_us_64();
}

static void encoder_task(uint64_t now) {
    int32_t count = quadrature_encoder_get_count(enc_pio, enc_sm);
    g_state.enc_count = count;

    if (now - rpm_last_us >= 100000) {
        int32_t d = count - rpm_last;
        int32_t cpr = 4 * (int32_t)(g_settings.ppr ? g_settings.ppr : 1000);
        // counts per 100 ms -> RPM x10: d / cpr revs per 0.1 s = d * 600 / cpr RPM
        g_state.rpm_x10 = (int32_t)((int64_t)d * 6000 / cpr) * (g_settings.reverse ? -1 : 1);
        rpm_last = count;
        rpm_last_us = now;
    }

    if (!tud_midi_mounted()) {
        enc_sent = count; // nobody listening: don't build up a backlog
        return;
    }
    int32_t delta = count - enc_sent;
    // Never let more than one revolution queue up if the host stalls.
    int32_t cap = 4 * (int32_t)g_settings.ppr;
    if (delta > cap) { enc_sent += delta - cap; delta = cap; }
    if (delta < -cap) { enc_sent += delta + cap; delta = -cap; }
    while (delta != 0) {
        int32_t step = delta > 63 ? 63 : (delta < -63 ? -63 : delta);
        int32_t out = g_settings.reverse ? -step : step;
        if (!midi_send(0xB0, CC_JOG, (uint8_t)(64 + out))) break; // retry the rest next tick
        enc_sent += step;
        delta -= step;
    }
}

// ---------------------------------------------------------------------------
// Fader
// ---------------------------------------------------------------------------
static int32_t fader_filt = -1; // raw x16, fixed point
static int32_t fader_sent = -1;

static void fader_init(void) {
    adc_init();
    adc_gpio_init(PIN_FADER);
    gpio_pull_down(PIN_FADER); // an unconnected input reads a steady 0 instead of noise
    adc_select_input(FADER_ADC_INPUT);
}

static void fader_task(uint64_t now) {
    uint32_t sum = 0;
    for (int i = 0; i < 16; ++i) sum += adc_read();
    int32_t raw = (int32_t)(sum >> 4);
    if (fader_filt < 0) fader_filt = raw << 4;
    fader_filt += ((raw << 4) - fader_filt) / 3; // light smoothing (~3 ms), fast enough for cuts
    int32_t smooth = fader_filt >> 4;
    g_state.fader_raw = (uint16_t)smooth;

    if (g_state.cal_active) {
        if (smooth < g_state.cal_min) g_state.cal_min = (uint16_t)smooth;
        if (smooth > g_state.cal_max) g_state.cal_max = (uint16_t)smooth;
        if (now >= g_state.cal_end_us) {
            g_state.cal_active = false;
            int32_t range = (int32_t)g_state.cal_max - g_state.cal_min;
            if (range < 400) {
                console_printf("\r\nCalibration failed: the fader only moved %ld counts. Check the wiring and try again.\r\n",
                               (long)range);
            } else {
                // Leave a small dead zone at each end so the extremes are reached reliably.
                g_settings.fader_min = (uint16_t)(g_state.cal_min + range / 50);
                g_settings.fader_max = (uint16_t)(g_state.cal_max - range / 50);
                bool ok = settings_save();
                console_printf("\r\nCalibrated: %u .. %u%s\r\n", g_settings.fader_min, g_settings.fader_max,
                               ok ? " (saved)" : " (SAVE FAILED)");
            }
        }
    }

    int32_t lo = g_settings.fader_min, hi = g_settings.fader_max;
    if (hi <= lo + 10) { lo = 0; hi = 4095; }
    int32_t v = (smooth - lo) * 16383 / (hi - lo);
    if (v < 0) v = 0;
    if (v > 16383) v = 16383;
    if (g_settings.fader_invert) v = 16383 - v;
    g_state.fader_value = (uint16_t)v;

    if (!g_settings.fader_enabled || !tud_midi_mounted()) {
        fader_sent = -1;
        return;
    }
    bool atEnd = (v == 0 || v == 16383) && v != fader_sent;
    if (fader_sent < 0 || abs(v - fader_sent) >= 24 || atEnd) {
        // LSB first: the MSB completes the 14-bit value on the host side
        if (midi_send(0xB0, CC_FADER_LSB, (uint8_t)(v & 0x7F)) && midi_send(0xB0, CC_FADER_MSB, (uint8_t)(v >> 7)))
            fader_sent = v;
    }
}

void tt_start_calibration(void) {
    g_state.cal_min = 4095;
    g_state.cal_max = 0;
    g_state.cal_end_us = time_us_64() + 6000000;
    g_state.cal_active = true;
}

// ---------------------------------------------------------------------------
// Buttons
// ---------------------------------------------------------------------------
static void buttons_init(void) {
    for (int i = 0; i < NUM_BUTTONS; ++i) {
        gpio_init(buttons[i].gpio);
        gpio_set_dir(buttons[i].gpio, GPIO_IN);
        gpio_pull_up(buttons[i].gpio);
    }
}

static void buttons_task(void) {
    uint32_t mask = 0;
    for (int i = 0; i < NUM_BUTTONS; ++i) {
        button_t* b = &buttons[i];
        bool down = !gpio_get(b->gpio);
        if (down && b->integ < DEBOUNCE_MS) b->integ++;
        else if (!down && b->integ > 0) b->integ--;
        if (!b->pressed && b->integ == DEBOUNCE_MS) {
            b->pressed = true;
            midi_send(0x90, b->note, 127);
        } else if (b->pressed && b->integ == 0) {
            b->pressed = false;
            midi_send(0x90, b->note, 0); // note-on with velocity 0 = note off
        }
        if (b->pressed) mask |= 1u << i;
    }
    g_state.buttons = mask;
}

// ---------------------------------------------------------------------------
// LED: slow blink = waiting for USB, on = connected, flicker = sending MIDI
// ---------------------------------------------------------------------------
static void led_task(uint64_t now) {
    bool on;
    if (!tud_mounted()) on = (now / 500000) % 2;
    else on = (now - last_activity_us) > 15000 || ((now / 15000) % 2);
    if (g_state.cal_active) on = (now / 100000) % 2;
    gpio_put(PIN_LED, on);
}

void tt_reboot_to_bootloader(void) {
    gpio_put(PIN_LED, 0);
    sleep_ms(50);
    reset_usb_boot(1u << PIN_LED, 0); // appears as the RPI-RP2 drive
}

// ---------------------------------------------------------------------------
int main(void) {
    // Hold Start / the onboard button while plugging in to enter the USB bootloader.
    gpio_init(PIN_BOOT_BUTTON);
    gpio_set_dir(PIN_BOOT_BUTTON, GPIO_IN);
    gpio_pull_up(PIN_BOOT_BUTTON);
    sleep_ms(10);
    if (!gpio_get(PIN_BOOT_BUTTON)) reset_usb_boot(0, 0);

    gpio_init(PIN_LED);
    gpio_set_dir(PIN_LED, GPIO_OUT);

    settings_load();
    buttons_init();
    encoder_init();
    fader_init();
    tusb_init();

    uint64_t next_tick = time_us_64();
    for (;;) {
        tud_task();
        console_task();

        // Discard anything the host sends to the MIDI port (reserved for LED feedback later).
        uint8_t inbuf[16];
        while (tud_midi_available()) tud_midi_stream_read(inbuf, sizeof(inbuf));

        uint64_t now = time_us_64();
        if (now >= next_tick) {
            next_tick += 1000; // 1 kHz scan
            if (now > next_tick + 10000) next_tick = now + 1000;
            buttons_task();
            encoder_task(now);
            fader_task(now);
            led_task(now);
        }
    }
}
