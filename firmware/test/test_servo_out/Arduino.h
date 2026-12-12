// Host stand-in for the two LEDC calls src/servo_out.cpp makes, so the real file runs under
// `pio test -e native` (U-SRV-03). Not the Arduino core: it only records what was called.
#pragma once

#include <cstdint>
#include <vector>

namespace fake_ledc {
inline int fail_pin = -1;              // ledcAttach refuses this pin
inline std::vector<int> attached;      // pins ledcAttach accepted
inline std::vector<int> writes;        // pin of every ledcWrite
inline void reset() {
    fail_pin = -1;
    attached.clear();
    writes.clear();
}
}  // namespace fake_ledc

inline bool ledcAttach(uint8_t pin, uint32_t, uint8_t) {
    if (pin == fake_ledc::fail_pin) return false;
    fake_ledc::attached.push_back(pin);
    return true;
}

inline bool ledcWrite(uint8_t pin, uint32_t) {
    fake_ledc::writes.push_back(pin);
    return true;
}
