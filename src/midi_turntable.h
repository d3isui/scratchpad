#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace rt { namespace midi { class RtMidiIn; } }

// The ScratchPad Turntable (RP2040 + rotary encoder) speaks USB MIDI:
//   CC 0x10       platter, relative (64 = still)
//   CC 0x27/0x07  fader, 14-bit (LSB first, MSB completes)
//   notes 0x30-0x3F  buttons (velocity 0 = release)
//   note 0x40     platter touch (hand on the record), sent by touchscreen turntables
//   SysEx F0 7D 'S' 'P' 'T' <version> <counts per rev: 3 x 7 bits> <name...> F7
//                 "hello", sent about twice a second by the ScratchPad Touch phone app. It lets "auto"
//                 find a phone whose MIDI port is named after the phone, and sets the platter resolution.
constexpr int kTurntableButtons = 16;
constexpr int kTurntableFirstNote = 0x30;
constexpr int kTurntableTouchNote = 0x40;

const char* TurntableButtonLabel(int i); // e.g. "K1 (B1)"

class MidiTurntable {
public:
    enum class Event { None, Connected, Disconnected };

    MidiTurntable();
    ~MidiTurntable();

    // Main thread. Connects / reconnects at most every 2 s.
    // portPref: "auto" (first port with "ScratchPad" in its name, or any port that says hello - other
    // ports are listened to for 2 s each in turn), "off", or a port name.
    Event Poll(double now, const std::string& portPref);
    std::vector<std::string> ListPorts();
    std::string PortName() const;
    std::string DeviceName() const; // name from the hello message ("" for the hardware turntable)
    bool Connected() const { return connected_.load(); }
    bool Available() const { return available_; } // false if this system has no MIDI support
    void Close();
    std::vector<int> TakePresses(); // button indices pressed since the last call

    // Parses one MIDI message (called on the MIDI thread; public for the self-test).
    void HandleMessage(const unsigned char* msg, size_t n, double now);

    // Live state, written by the MIDI thread
    std::atomic<int64_t> counts{0};        // accumulated platter steps
    std::atomic<double> lastMotion{-1e9};  // AppNow() of the last platter step
    std::atomic<float> fader{-1.0f};       // 0..1, or -1 before the first fader message
    std::atomic<uint32_t> held{0};         // bit per button currently down
    std::atomic<bool> touch{false};        // touch note: hand on the platter
    std::atomic<int> announcedCpr{0};      // counts per revolution from the hello message (0 = none)
    std::atomic<bool> helloSeen{false};
    std::atomic<uint32_t> messages{0};

private:
    bool EnsureEnumerator();
    std::unique_ptr<rt::midi::RtMidiIn> in_, enum_;
    std::atomic<bool> connected_{false};
    bool available_ = true;
    double nextScan_ = 0;
    std::string pref_;
    mutable std::mutex m_;
    std::string portName_, deviceName_, probeName_;
    std::atomic<bool> probing_{false};
    size_t probeNext_ = 0;
    bool OpenPort(unsigned index, const std::string& name);
    std::vector<int> presses_;
    int faderLsb_ = 0;
};
