// Mirror and servo command (firmware-spec §2), test plan U-MIR.
#include <unity.h>

#include <limits>

#include "mirror_cmd.h"

using namespace hl;

void setUp() {}
void tearDown() {}

void test_U_MIR_01_mirror_moves_half_the_error_the_other_way() {
    MirrorParams p;   // aim -1 deg adds -0.5 deg of mirror
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -2.5f, mirror_command(p, 4.0f, -1.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 2.5f, mirror_command(p, -6.0f, -1.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -0.6f, mirror_command(p, 0.0f, -1.2f));   // aim/2
}

void test_U_MIR_02_mirror_command_is_clamped_to_7_5_deg() {
    MirrorParams p;
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -7.5f, mirror_command(p, 30.0f, -1.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 7.5f, mirror_command(p, -30.0f, -1.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 7.5f, mirror_command(p, -16.0f, -1.0f));   // exactly at the limit
    // A non-finite error counts as 0: the mirror sits at the clamped aim.
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -0.5f, mirror_command(p, nan, -1.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -0.5f, mirror_command(p, inf, -1.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -0.5f, mirror_command(p, -inf, -1.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -0.6f, mirror_command(p, nan, nan));   // default aim
}

void test_U_MIR_03_servo_is_trim_plus_mirror_times_linkage_clamped() {
    MirrorParams p;   // 4:1, servo 0..180
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 110.0f, servo_command(p, 90.0f, 5.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 60.0f, servo_command(p, 90.0f, -7.5f));
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 180.0f, servo_command(p, 170.0f, 7.5f));   // mechanical limit
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.0f, servo_command(p, 5.0f, -7.5f));
}

void test_U_MIR_04_aim_is_up_positive_and_clamped_below_the_reference() {
    MirrorParams p;   // aim -4..-0.5 deg, default -1.2
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    // The beam (with zero pitch error) sits at twice the mirror angle from the reference.
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, -1.2f, 2.0f * mirror_command(p, 0.0f, -1.2f));   // 1.2 deg down
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, -3.0f, 2.0f * mirror_command(p, 0.0f, -3.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, -0.5f, 2.0f * mirror_command(p, 0.0f, -0.5f));   // AIM_MAX
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, -0.5f, 2.0f * mirror_command(p, 0.0f, 0.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, -0.5f, 2.0f * mirror_command(p, 0.0f, 1.2f));
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, -4.0f, 2.0f * mirror_command(p, 0.0f, -4.0f));   // AIM_MIN
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, -4.0f, 2.0f * mirror_command(p, 0.0f, -9.0f));
    // A non-finite aim uses the default.
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, -1.2f, 2.0f * mirror_command(p, 0.0f, nan));
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, -1.2f, 2.0f * mirror_command(p, 0.0f, inf));
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, -1.2f, 2.0f * mirror_command(p, 0.0f, -inf));
    // The clamp is on the aim alone: a pitch error is still corrected in full.
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, -2.25f, mirror_command(p, 4.0f, 1.2f));
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 1.4f, mirror_command(p, -4.0f, -1.2f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -1.2f, aim_clamp(p, nan));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -0.5f, aim_clamp(p, 0.5f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -4.0f, aim_clamp(p, -4.5f));
    // Whatever the parameters, the aim never rises above the ceiling.
    MirrorParams odd;
    odd.aim_default_deg = 3.0f;   // a default outside the range is clamped too
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -0.5f, aim_clamp(odd, nan));
    odd.aim_max_deg = 2.0f;       // a maximum above the ceiling is capped
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -0.5f, aim_clamp(odd, 1.0f));
    odd.aim_min_deg = 1.0f;       // so is a minimum above it
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -0.5f, aim_clamp(odd, 1.0f));
    odd = MirrorParams{};
    odd.aim_max_deg = -5.0f;      // min above max can't raise the aim
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -5.0f, aim_clamp(odd, 1.0f));
    MirrorParams bad;             // non-finite bounds and default fall back to the ceiling
    bad.aim_max_deg = nan;
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -0.5f, aim_clamp(bad, 1.0f));
    bad = MirrorParams{};
    bad.aim_min_deg = nan;
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -0.5f, aim_clamp(bad, 1.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -0.5f, aim_clamp(bad, -2.0f));
    bad = MirrorParams{};
    bad.aim_max_deg = -inf;
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -0.5f, aim_clamp(bad, 1.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -1.2f, aim_clamp(bad, -1.2f));
    bad = MirrorParams{};
    bad.aim_min_deg = -inf;
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -0.5f, aim_clamp(bad, -9.0f));
    bad = MirrorParams{};
    bad.aim_default_deg = nan;
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -0.5f, aim_clamp(bad, nan));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -0.5f, 2.0f * mirror_command(bad, 0.0f, inf));
    // The build-time check rejects the same parameter sets.
    TEST_ASSERT_TRUE(mirror_params_valid(MirrorParams{}));
    TEST_ASSERT_FALSE(mirror_params_valid(bad));
    bad = MirrorParams{};
    bad.aim_max_deg = 0.0f;
    TEST_ASSERT_FALSE(mirror_params_valid(bad));
    bad = MirrorParams{};
    bad.level_offset_max_deg = nan;
    TEST_ASSERT_FALSE(mirror_params_valid(bad));
    bad = MirrorParams{};
    bad.aim_min_deg = -inf;
    TEST_ASSERT_FALSE(mirror_params_valid(bad));
    bad = MirrorParams{};
    bad.mirror_max_deg = nan;
    TEST_ASSERT_FALSE(mirror_params_valid(bad));
    bad = MirrorParams{};
    bad.linkage_ratio = nan;
    TEST_ASSERT_FALSE(mirror_params_valid(bad));
    bad = MirrorParams{};
    bad.linkage_ratio = -4.0f;
    TEST_ASSERT_FALSE(mirror_params_valid(bad));
    bad = MirrorParams{};
    bad.servo_min_deg = nan;
    TEST_ASSERT_FALSE(mirror_params_valid(bad));
    bad = MirrorParams{};
    bad.servo_max_deg = inf;
    TEST_ASSERT_FALSE(mirror_params_valid(bad));
    bad = MirrorParams{};
    bad.servo_min_deg = 180.0f;
    bad.servo_max_deg = 0.0f;
    TEST_ASSERT_FALSE(mirror_params_valid(bad));
    // One condition at a time, each just outside its bound.
    bad = MirrorParams{};
    bad.aim_default_deg = -4.5f;          // below aim_min_deg
    TEST_ASSERT_FALSE(mirror_params_valid(bad));
    bad = MirrorParams{};
    bad.aim_max_deg = -0.6f;
    bad.aim_default_deg = -0.55f;         // above aim_max_deg, still under the ceiling
    TEST_ASSERT_FALSE(mirror_params_valid(bad));
    bad = MirrorParams{};
    bad.level_offset_max_deg = -1.0f;
    TEST_ASSERT_FALSE(mirror_params_valid(bad));
    bad = MirrorParams{};
    bad.level_offset_max_deg = 90.0f;
    TEST_ASSERT_FALSE(mirror_params_valid(bad));
    bad = MirrorParams{};
    bad.mirror_max_deg = 0.0f;
    TEST_ASSERT_FALSE(mirror_params_valid(bad));
    bad = MirrorParams{};
    bad.mirror_max_deg = 90.0f;
    TEST_ASSERT_FALSE(mirror_params_valid(bad));
    bad = MirrorParams{};
    bad.linkage_ratio = 100.0f;
    TEST_ASSERT_FALSE(mirror_params_valid(bad));
    bad = MirrorParams{};
    bad.servo_min_deg = -1.0f;
    TEST_ASSERT_FALSE(mirror_params_valid(bad));
}

void test_U_MIR_05_level_offset_is_bounded() {
    MirrorParams p;   // level_offset within +/-2 deg
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.5f, mirror_pitch_error(p, 3.0f, 9.0f, false, 1.5f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.0f, mirror_pitch_error(p, 3.0f, 9.0f, false, 2.0f));    // at the bound
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 5.0f, mirror_pitch_error(p, 3.0f, 9.0f, false, -2.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.0f, mirror_pitch_error(p, 3.0f, 9.0f, false, 5.0f));    // clamped
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 5.0f, mirror_pitch_error(p, 3.0f, 9.0f, false, -5.0f));
    // A non-finite offset counts as 0.
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 3.0f, mirror_pitch_error(p, 3.0f, 9.0f, false, nan));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 3.0f, mirror_pitch_error(p, 3.0f, 9.0f, false, inf));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 3.0f, mirror_pitch_error(p, 3.0f, 9.0f, false, -inf));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -6.0f, mirror_pitch_error(p, 3.0f, 9.0f, true, 5.0f));   // road
    MirrorParams neg;   // the bound is a magnitude
    neg.level_offset_max_deg = -2.0f;
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.0f, mirror_pitch_error(neg, 3.0f, 9.0f, false, 5.0f));
    MirrorParams bad;   // a non-finite bound allows no offset
    bad.level_offset_max_deg = nan;
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 3.0f, mirror_pitch_error(bad, 3.0f, 9.0f, false, 5.0f));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_U_MIR_01_mirror_moves_half_the_error_the_other_way);
    RUN_TEST(test_U_MIR_02_mirror_command_is_clamped_to_7_5_deg);
    RUN_TEST(test_U_MIR_03_servo_is_trim_plus_mirror_times_linkage_clamped);
    RUN_TEST(test_U_MIR_04_aim_is_up_positive_and_clamped_below_the_reference);
    RUN_TEST(test_U_MIR_05_level_offset_is_bounded);
    return UNITY_END();
}
