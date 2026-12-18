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
    if (n == 0) return;
    if (msg[0] == 0xF0) {
        // Hello: F0 7D 'S' 'P' 'T' ver c2 c1 c0 name... F7
        if (n >= 10 && msg[1] == 0x7D && msg[2] == 'S' && msg[3] == 'P' && msg[4] == 'T') {
            int cpr = (msg[6] << 14) | (msg[7] << 7) | msg[8];
            if (cpr >= 16) announcedCpr.store(cpr, std::memory_order_release);
            std::string name;
            for (size_t i = 9; i < n && msg[i] != 0xF7; ++i)
                if (msg[i] >= 0x20 && msg[i] < 0x7F) name += char(msg[i]);
            {
                std::lock_guard<std::mutex> lock(m_);
                deviceName_ = name;
            }
            helloSeen.store(true, std::memory_order_release);
        }
        return;
    }
    if (probing_.load(std::memory_order_acquire)) return; // not ours (yet): ignore everything but hello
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
        bool down = type == 0x90 && msg[2] > 0;
        if (msg[1] == kTurntableTouchNote) {
            touch.store(down, std::memory_order_release);
            if (down) lastMotion.store(now, std::memory_order_release);
            return;
        }
        int idx = msg[1] - kTurntableFirstNote;
        if (idx < 0 || idx >= kTurntableButtons) return;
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

std::string MidiTurntable::DeviceName() const {
    std::lock_guard<std::mutex> lock(m_);
    return deviceName_;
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
    probing_ = false;
    held = 0;
    touch = false;
    announcedCpr = 0;
    helloSeen = false;
    std::lock_guard<std::mutex> lock(m_);
    portName_.clear();
    deviceName_.clear();
    probeName_.clear();
}

bool MidiTurntable::OpenPort(unsigned index, const std::string&) {
    try {
        in_ = std::make_unique<RtMidiIn>(RtMidi::UNSPECIFIED, "ScratchPad", 4096);
        in_->setErrorCallback(&SilentError, nullptr);
        in_->ignoreTypes(false, true, true); // SysEx on: the phone app says hello with it
        in_->setCallback(&OnMidi, this);
        in_->openPort(index, "ScratchPad In");
        if (!in_->isPortOpen()) throw 0;
    } catch (...) {
        in_.reset();
        return false;
    }
    return true;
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
    auto connect = [&](const std::string& name) {
        {
            std::lock_guard<std::mutex> lock(m_);
            portName_ = name;
            presses_.clear();
        }
        held = 0;
        touch = false;
        probing_ = false;
        connected_ = true;
        return Event::Connected;
    };
    // A port we were listening to said hello: it's a ScratchPad Touch phone
    if (probing_) {
        std::string probed;
        {
            std::lock_guard<std::mutex> lock(m_);
            probed = probeName_;
        }
        bool stillThere = std::find(ports.begin(), ports.end(), probed) != ports.end();
        if (helloSeen.load() && stillThere) return connect(probed);
        Close();
    }
    int pick = -1;
    for (size_t i = 0; i < ports.size() && pick < 0; ++i) {
        if (portPref == "auto" ? Lower(ports[i]).find("scratchpad") != std::string::npos : ports[i] == portPref)
            pick = int(i);
    }
    if (pick >= 0) {
        if (!OpenPort(unsigned(pick), ports[pick])) return Event::None;
        return connect(ports[pick]);
    }
    if (portPref != "auto" || ports.empty()) return Event::None;
    // Auto: listen to the next other port for a hello (one port per scan, in turn)
    std::vector<size_t> cands;
    for (size_t i = 0; i < ports.size(); ++i) {
        std::string l = Lower(ports[i]);
        if (l.find("through") != std::string::npos || l.find("rtmidi") != std::string::npos) continue;
        cands.push_back(i);
    }
    if (cands.empty()) return Event::None;
    size_t i = cands[probeNext_++ % cands.size()];
    helloSeen = false;
    announcedCpr = 0;
    probing_ = true;
    if (!OpenPort(unsigned(i), ports[i])) {
        probing_ = false;
        return Event::None;
    }
    std::lock_guard<std::mutex> lock(m_);
    probeName_ = ports[i];
    nextScan_ = now + 1.5; // long enough for two hellos
    return Event::None;
}
