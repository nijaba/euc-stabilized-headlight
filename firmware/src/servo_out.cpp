#include "servo_out.h"

#include <Arduino.h>

bool ServoOut::begin(int pin, const hl::ServoPwmParams& p) {
    p_ = p;
    // The pin is kept only once it is attached, so a failed servo is never written.
    pin_ = ledcAttach(pin, p.frame_hz, p.duty_bits) ? pin : -1;
    return pin_ >= 0;
}

void ServoOut::write_deg(float angle_deg) {
    if (pin_ < 0) return;
    ledcWrite(pin_, hl::servo_duty(p_, hl::servo_pulse_us(p_, angle_deg)));
}

bool servo_begin_all(ServoOut* servos, const int* pins, int count, const hl::ServoPwmParams& p,
                     bool* ok) {
    bool all = true;
    for (int i = 0; i < count; ++i) {
        ok[i] = servos[i].begin(pins[i], p);
        all = all && ok[i];
    }
    return all;
}
