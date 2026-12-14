#include "midi_turntable.h"

#include <algorithm>
#include <cctype>

#include "RtMidi.h"
#include "clock.h"

const char* TurntableButtonLabel(int i) {
    static const char* labels[kTurntableButtons] = {
        "K1 (B1)", "K2 (B2)", "K3 (R2)", "K4 (L2)", "P1 (B3)", "P2 (B4)", "P3 (R1)", "P4 (L1)",
        "Start (S2)", "Home (A1)", "Select (S1)", "Down", "Up", "A2", "L3", "R3",
    };
    return i >= 0 && i < kTurntableButtons ? labels[i] : "?";
}

static void SilentError(RtMidiError::Type, const std::string&, void*) {}

static void OnMidi(double, std::vector<unsigned char>* msg, void* user) {
    if (msg && !msg->empty())
        static_cast<MidiTurntable*>(user)->HandleMessage(msg->data(), msg->size(), AppNow());
}

MidiTurntable::MidiTurntable() = default;
MidiTurntable::~MidiTurntable() { Close(); }

void MidiTurntable::HandleMessage(const unsigned char* msg, size_t n, double now) {
    messages.fetch_add(1, std::memory_order_relaxed);
    const int type = msg[0] & 0xF0;
    if (type == 0xB0 && n >= 3) {
        const int cc = msg[1], v = msg[2];
        if (cc == 0x10) {
            int delta = v - 64;
            if (delta != 0) {
                counts.fetch_add(delta, std::memory_order_release);
                lastMotion.store(now, std::memory_order_release);
            }
        } else if (cc == 0x27) {
            faderLsb_ = v;
        } else if (cc == 0x07) {
            fader.store(float((v << 7) | faderLsb_) / 16383.0f, std::memory_order_release);
        }
    } else if ((type == 0x90 || type == 0x80) && n >= 3) {
        int idx = msg[1] - kTurntableFirstNote;
        if (idx < 0 || idx >= kTurntableButtons) return;
        bool down = type == 0x90 && msg[2] > 0;
        uint32_t bit = 1u << idx;
        uint32_t prev = down ? held.fetch_or(bit) : held.fetch_and(~bit);
        if (down && !(prev & bit)) {
            std::lock_guard<std::mutex> lock(m_);
            presses_.push_back(idx);
        }
    }
}

std::vector<int> MidiTurntable::TakePresses() {
    std::lock_guard<std::mutex> lock(m_);
    std::vector<int> out;
    out.swap(presses_);
    return out;
}

std::string MidiTurntable::PortName() const {
    std::lock_guard<std::mutex> lock(m_);
    return portName_;
}

bool MidiTurntable::EnsureEnumerator() {
    if (enum_) return true;
    if (!available_) return false;
    try {
        enum_ = std::make_unique<RtMidiIn>(RtMidi::UNSPECIFIED, "ScratchPad");
        enum_->setErrorCallback(&SilentError, nullptr);
    } catch (...) {
        enum_.reset();
        available_ = false; // e.g. no ALSA sequencer on this system
    }
    return enum_ != nullptr;
}

std::vector<std::string> MidiTurntable::ListPorts() {
    std::vector<std::string> v;
    if (!EnsureEnumerator()) return v;
    try {
        unsigned int n = enum_->getPortCount();
        for (unsigned int i = 0; i < n; ++i) v.push_back(enum_->getPortName(i));
    } catch (...) {
    }
    return v;
}

void MidiTurntable::Close() {
    if (in_) {
        try {
            in_->cancelCallback();
            in_->closePort();
        } catch (...) {
        }
        in_.reset();
    }
    connected_ = false;
    held = 0;
    std::lock_guard<std::mutex> lock(m_);
    portName_.clear();
}

static std::string Lower(std::string s) {
    for (auto& c : s) c = char(std::tolower((unsigned char)c));
    return s;
}

MidiTurntable::Event MidiTurntable::Poll(double now, const std::string& portPref) {
    if (portPref != pref_) { // preference changed: reconnect right away
        pref_ = portPref;
        nextScan_ = 0;
        if (connected_) {
            Close();
            if (portPref == "off") return Event::Disconnected;
        }
    }
    if (now < nextScan_ || portPref == "off") return Event::None;
    nextScan_ = now + 2.0;

    std::vector<std::string> ports = ListPorts();
    if (connected_) {
        // Still plugged in?
        std::string name = PortName();
        if (std::find(ports.begin(), ports.end(), name) != ports.end()) return Event::None;
        Close();
        return Event::Disconnected;
    }
    int pick = -1;
    for (size_t i = 0; i < ports.size() && pick < 0; ++i) {
        if (portPref == "auto" ? Lower(ports[i]).find("scratchpad") != std::string::npos : ports[i] == portPref)
            pick = int(i);
    }
    if (pick < 0) return Event::None;
    try {
        in_ = std::make_unique<RtMidiIn>(RtMidi::UNSPECIFIED, "ScratchPad", 4096);
        in_->setErrorCallback(&SilentError, nullptr);
        in_->ignoreTypes(true, true, true);
        in_->setCallback(&OnMidi, this);
        in_->openPort(unsigned(pick), "ScratchPad In");
        if (!in_->isPortOpen()) throw 0;
    } catch (...) {
        in_.reset();
        return Event::None;
    }
    {
        std::lock_guard<std::mutex> lock(m_);
        portName_ = ports[pick];
        presses_.clear();
    }
    held = 0;
    connected_ = true;
    return Event::Connected;
}
