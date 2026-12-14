// USB serial console: open the "ScratchPad Console" serial port (any baud rate) and type `h`.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pico/stdlib.h"
#include "settings.h"
#include "tusb.h"
#include "turntable.h"

static bool monitor = false;
static uint64_t next_monitor_us;
static bool was_connected = false;
static char line[32];
static int line_len = 0;

void console_printf(const char* fmt, ...) {
    if (!tud_cdc_connected()) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    if (n > (int)sizeof(buf) - 1) n = sizeof(buf) - 1;
    if ((int)tud_cdc_write_available() < n) return; // never block the scan loop
    tud_cdc_write(buf, (uint32_t)n);
    tud_cdc_write_flush();
}

static void print_help(void) {
    console_printf(
        "\r\nScratchPad Turntable " FW_VERSION "\r\n"
        "  s          status\r\n"
        "  m          live monitor on/off\r\n"
        "  c          calibrate fader (move it end to end for 6 s)\r\n"
        "  r          reverse platter direction\r\n"
        "  i          invert fader\r\n"
        "  f          fader on/off\r\n"
        "  p <ppr>    encoder pulses per revolution (default 1000)\r\n"
        "  n <1-16>   MIDI channel\r\n"
        "  d          restore defaults\r\n"
        "  b          reboot into the USB bootloader (for flashing)\r\n");
}

static void print_buttons(void) {
    for (int i = 0; i < tt_button_count(); ++i)
        if (g_state.buttons & (1u << i)) console_printf("%s(%s) ", tt_button_name(i), tt_button_label(i));
}

static void print_status(void) {
    console_printf("\r\nFirmware %s | MIDI ch %u | %s\r\n", FW_VERSION, g_settings.midi_channel + 1,
                   tud_midi_mounted() ? "USB MIDI connected" : "USB MIDI idle");
    console_printf("Platter: count %ld, %ld.%ld RPM, %u PPR (%u counts/rev)%s\r\n", (long)g_state.enc_count,
                   (long)(g_state.rpm_x10 / 10), (long)labs(g_state.rpm_x10 % 10), g_settings.ppr, 4u * g_settings.ppr,
                   g_settings.reverse ? ", reversed" : "");
    console_printf("Fader:   raw %u -> %u / 16383 (cal %u..%u)%s%s\r\n", g_state.fader_raw, g_state.fader_value,
                   g_settings.fader_min, g_settings.fader_max, g_settings.fader_invert ? ", inverted" : "",
                   g_settings.fader_enabled ? "" : ", DISABLED");
    console_printf("Buttons: ");
    if (!g_state.buttons) console_printf("none");
    print_buttons();
    console_printf("\r\nMIDI:    %lu sent, %lu dropped\r\n", (unsigned long)g_state.midi_sent, (unsigned long)g_state.midi_dropped);
}

static void save_and_report(const char* what) {
    bool ok = settings_save();
    console_printf("%s%s\r\n", what, ok ? " (saved)" : " (SAVE FAILED)");
}

static void run_command(char* cmd) {
    while (*cmd == ' ') cmd++;
    char c = cmd[0];
    char* arg = cmd + 1;
    while (*arg == ' ') arg++;
    switch (c) {
        case 0: break;
        case 'h':
        case '?': print_help(); break;
        case 's': print_status(); break;
        case 'm':
            monitor = !monitor;
            console_printf("Monitor %s\r\n", monitor ? "on (type m to stop)" : "off");
            break;
        case 'c':
            tt_start_calibration();
            console_printf("Calibrating: move the fader slowly from one end to the other a few times...\r\n");
            break;
        case 'r':
            g_settings.reverse = !g_settings.reverse;
            save_and_report(g_settings.reverse ? "Platter reversed" : "Platter direction normal");
            break;
        case 'i':
            g_settings.fader_invert = !g_settings.fader_invert;
            save_and_report(g_settings.fader_invert ? "Fader inverted" : "Fader normal");
            break;
        case 'f':
            g_settings.fader_enabled = !g_settings.fader_enabled;
            save_and_report(g_settings.fader_enabled ? "Fader on" : "Fader off");
            break;
        case 'p': {
            long v = strtol(arg, NULL, 10);
            if (v < 10 || v > 10000) { console_printf("Usage: p <10-10000>\r\n"); break; }
            g_settings.ppr = (uint16_t)v;
            save_and_report("PPR set");
            break;
        }
        case 'n': {
            long v = strtol(arg, NULL, 10);
            if (v < 1 || v > 16) { console_printf("Usage: n <1-16>\r\n"); break; }
            g_settings.midi_channel = (uint8_t)(v - 1);
            save_and_report("MIDI channel set");
            break;
        }
        case 'd':
            settings_defaults(&g_settings);
            save_and_report("Defaults restored");
            break;
        case 'b':
            console_printf("Rebooting into the bootloader - drop the .uf2 onto the RPI-RP2 drive.\r\n");
            tud_task();
            sleep_ms(100);
            tt_reboot_to_bootloader();
            break;
        default: console_printf("Unknown command '%c' - type h for help\r\n", c); break;
    }
    console_printf("> ");
}

void console_task(void) {
    bool connected = tud_cdc_connected();
    if (connected && !was_connected) {
        console_printf("\r\nScratchPad Turntable %s - type h for help\r\n> ", FW_VERSION);
    }
    was_connected = connected;
    if (!connected) {
        monitor = false;
        return;
    }
    while (tud_cdc_available()) {
        char ch = (char)tud_cdc_read_char();
        if (ch == '\r' || ch == '\n') {
            console_printf("\r\n");
            line[line_len] = 0;
            line_len = 0;
            run_command(line);
        } else if ((ch == 8 || ch == 127) && line_len > 0) {
            line_len--;
            console_printf("\b \b");
        } else if (ch >= 32 && line_len < (int)sizeof(line) - 1) {
            line[line_len++] = ch;
            char echo[2] = {ch, 0};
            console_printf("%s", echo);
        }
    }
    uint64_t now = time_us_64();
    if (monitor && now >= next_monitor_us) {
        next_monitor_us = now + 100000;
        console_printf("enc %8ld  rpm %4ld.%ld  fader %4u -> %5u  ", (long)g_state.enc_count, (long)(g_state.rpm_x10 / 10),
                       (long)labs(g_state.rpm_x10 % 10), g_state.fader_raw, g_state.fader_value);
        print_buttons();
        console_printf("\r\n");
    }
}
