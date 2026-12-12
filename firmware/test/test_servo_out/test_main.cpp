// Servo attach (firmware-spec §2), test plan U-SRV-03. Builds the real src/servo_out.cpp
// against the fake LEDC calls in this folder's Arduino.h.
#include <unity.h>

#include "Arduino.h"

#include "../../src/servo_out.cpp"

namespace {
const hl::ServoPwmParams kParams;
}

void setUp() { fake_ledc::reset(); }
void tearDown() {}

void test_U_SRV_03_failed_attach_is_never_written_and_spares_the_others() {
    ServoOut servos[4];
    const int pins[4] = {9, 4, 41, 42};
    fake_ledc::fail_pin = pins[0];   // the first servo's pin refuses to attach

    bool ok[4];
    TEST_ASSERT_FALSE(servo_begin_all(servos, pins, 4, kParams, ok));
    TEST_ASSERT_FALSE(ok[0]);
    TEST_ASSERT_TRUE(ok[1]);
    TEST_ASSERT_TRUE(ok[2]);
    TEST_ASSERT_TRUE(ok[3]);
    TEST_ASSERT_EQUAL_size_t(3, fake_ledc::attached.size());   // the other three were attached

    for (auto& s : servos) s.write_deg(90.0f);
    TEST_ASSERT_EQUAL_size_t(3, fake_ledc::writes.size());
    for (int pin : fake_ledc::writes) TEST_ASSERT_NOT_EQUAL(pins[0], pin);

    // A servo that attached and is then re-attached without success stops being written too.
    fake_ledc::fail_pin = pins[1];
    TEST_ASSERT_FALSE(servos[1].begin(pins[1], kParams));
    fake_ledc::writes.clear();
    servos[1].write_deg(90.0f);
    TEST_ASSERT_EQUAL_size_t(0, fake_ledc::writes.size());

    // With every pin fine, all four attach and the result is true.
    fake_ledc::reset();
    ServoOut fine[4];
    TEST_ASSERT_TRUE(servo_begin_all(fine, pins, 4, kParams, ok));
    TEST_ASSERT_EQUAL_size_t(4, fake_ledc::attached.size());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_U_SRV_03_failed_attach_is_never_written_and_spares_the_others);
    return UNITY_END();
}
