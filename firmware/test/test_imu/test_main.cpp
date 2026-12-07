// IMU conversion and loss detection (firmware-spec §2, §1.3; design §7), test plan U-IMU.
#include <unity.h>

#include <cmath>

#include "imu_convert.h"
#include "imu_watch.h"

using namespace hl;

namespace {
constexpr float kDeg = 3.14159265358979f / 180.0f;

ImuSample sample(Vec3 acc_g, Vec3 gyro_dps) { return {acc_g, gyro_dps, 25.0f}; }
}  // namespace

void setUp() {}
void tearDown() {}

void test_U_IMU_01_raw_counts_convert_at_the_configured_full_scales() {
    const ImuRaw raw{512, 1000, -2000, 0, 1025, 0, -1025};   // temp, gyro xyz, accel xyz
    const ImuSample s = imu_convert(raw);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 1.0004f, s.acc_g.x);      // ~1 g at +-32 g full scale
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, s.acc_g.y);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, -1.0004f, s.acc_g.z);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 17.5f, s.gyro_dps.x);     // +-500 dps: 17.5 mdps/LSB
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, -35.0f, s.gyro_dps.y);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 27.0f, s.temp_c);         // 25 C + 512/256
}

void test_U_IMU_02_accelerometer_pitch_follows_the_mounting() {
    const float th = 10.0f;
    // default mount (x forward, z up), head pitched 10 deg nose up, at rest
    {
        const ImuMount m;
        const PitchInputs p = pitch_inputs(sample({std::sin(th * kDeg), 0.0f, std::cos(th * kDeg)}, {0, 0, 0}), m);
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, th, p.acc_pitch_deg);
        TEST_ASSERT_FLOAT_WITHIN(1e-4f, 1.0f, p.acc_norm_g);
    }
    // board mounted on its side: IMU y forward, IMU x up; the same head pitch reads the same
    {
        ImuMount m;
        m.forward = {0.0f, 1.0f, 0.0f};
        m.up = {1.0f, 0.0f, 0.0f};
        const PitchInputs p = pitch_inputs(sample({std::cos(th * kDeg), std::sin(th * kDeg), 0.0f}, {0, 0, 0}), m);
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, th, p.acc_pitch_deg);
    }
}

void test_U_IMU_03_pitch_rate_is_positive_nose_up_for_any_mounting() {
    // default mount: nose up is a rotation about the head's right axis = -y in IMU axes
    {
        const ImuMount m;
        TEST_ASSERT_FLOAT_WITHIN(1e-5f, 12.0f, pitch_inputs(sample({0, 0, 1}, {0.0f, -12.0f, 0.0f}), m).gyro_rate_dps);
        TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.0f, pitch_inputs(sample({0, 0, 1}, {7.0f, 0.0f, 3.0f}), m).gyro_rate_dps);
    }
    // y forward, x up: right = forward x up = -z
    {
        ImuMount m;
        m.forward = {0.0f, 1.0f, 0.0f};
        m.up = {1.0f, 0.0f, 0.0f};
        TEST_ASSERT_FLOAT_WITHIN(1e-5f, 12.0f, pitch_inputs(sample({1, 0, 0}, {0.0f, 0.0f, -12.0f}), m).gyro_rate_dps);
    }
}

namespace {

// A live sample: about 1 g along z plus the given extra force (counts), with noise that
// changes the gyro x word every read, as a configured sensor's would.
ImuRaw live(int i, int16_t ax = 0, int16_t ay = 0, int16_t az = 1025, int16_t gx = 0) {
    return {static_cast<int16_t>(300 + i % 5), static_cast<int16_t>(gx + i % 2), 0, 0, ax, ay, az};
}

const ImuRaw kZeros{0, 0, 0, 0, 0, 0, 0};   // a powered-down LSM6DSO32 acknowledges and reads this

// Settle after a successful re-initialisation: the caller is told not to read.
void settle(ImuWatch& w, const ImuWatchParams& p) {
    for (int i = 0; i < p.settle_steps; ++i) {
        TEST_ASSERT_FALSE(imu_watch_wants_read(w));
        const ImuWatchOut o = imu_watch_step(w, p, false, kZeros);
        TEST_ASSERT_TRUE(o.lost);
        TEST_ASSERT_FALSE(o.reinit);
    }
    TEST_ASSERT_TRUE(imu_watch_wants_read(w));
}

// Boot to a trusted IMU: begin() succeeds, the outputs settle, 20 good steady reads.
void boot(ImuWatch& w, const ImuWatchParams& p) {
    imu_watch_reinit_done(w, p, true);
    settle(w, p);
    for (int i = 0; i < p.good_to_recover; ++i) imu_watch_step(w, p, true, live(i));
    TEST_ASSERT_FALSE(w.lost);
}

// Feed a recovery run of n reads of the same steady sample pattern; returns the last output.
ImuWatchOut run_live(ImuWatch& w, const ImuWatchParams& p, int n, int16_t ax = 0, int16_t az = 1025,
                     int16_t gx = 0) {
    ImuWatchOut o{};
    for (int i = 0; i < n; ++i) o = imu_watch_step(w, p, true, live(i, ax, 0, az, gx));
    return o;
}

}  // namespace

void test_U_IMU_04_a_run_of_failed_reads_trips_the_fallback_and_asks_for_a_reinit() {
    ImuWatch w;
    const ImuWatchParams p;   // trip after 5 failures
    boot(w, p);
    for (int i = 0; i < 4; ++i) {
        const ImuWatchOut o = imu_watch_step(w, p, false, kZeros);
        TEST_ASSERT_FALSE(o.lost);
        TEST_ASSERT_FALSE(o.use_sample);                       // a glitch reuses the last sample
    }
    TEST_ASSERT_TRUE(imu_watch_step(w, p, true, live(1)).use_sample);   // a good read: reset
    for (int i = 0; i < 4; ++i) TEST_ASSERT_FALSE(imu_watch_step(w, p, false, kZeros).lost);
    const ImuWatchOut o = imu_watch_step(w, p, false, kZeros);          // fifth in a row
    TEST_ASSERT_TRUE(o.lost);
    TEST_ASSERT_TRUE(o.reinit);                                // re-initialise straight away
    TEST_ASSERT_FALSE(imu_watch_wants_read(w));                // and read nothing until then
    // twenty acknowledged reads no longer bring it back without a re-initialisation, and the
    // re-initialisation stays asked for until the caller reports it
    for (int i = 0; i < 40; ++i) {
        const ImuWatchOut o2 = imu_watch_step(w, p, true, live(i));
        TEST_ASSERT_TRUE(o2.lost);
        TEST_ASSERT_TRUE(o2.reinit);
    }
}

void test_U_IMU_05_implausible_samples_count_as_failed_reads() {
    const ImuWatchParams p;
    // a powered-down IMU: acknowledged reads of one repeated sample. The first 9 are used,
    // the 10th and later fail, and the 14th (the 5th failure) trips the fallback.
    {
        ImuWatch w;
        boot(w, p);
        for (int i = 0; i < 9; ++i) TEST_ASSERT_TRUE(imu_watch_step(w, p, true, kZeros).use_sample);
        for (int i = 0; i < 4; ++i) {
            const ImuWatchOut o = imu_watch_step(w, p, true, kZeros);
            TEST_ASSERT_FALSE(o.use_sample);
            TEST_ASSERT_FALSE(o.lost);
        }
        TEST_ASSERT_TRUE(imu_watch_step(w, p, true, kZeros).lost);
    }
    // a frozen live value is caught the same way
    {
        ImuWatch w;
        boot(w, p);
        const ImuRaw frozen = live(3);
        for (int i = 0; i < 13; ++i) TEST_ASSERT_FALSE(imu_watch_step(w, p, true, frozen).lost);
        TEST_ASSERT_TRUE(imu_watch_step(w, p, true, frozen).lost);
    }
    // above 16 g is implausible; 15 g is a hard hit, not a fault
    {
        ImuWatch w;
        boot(w, p);
        TEST_ASSERT_TRUE(imu_watch_step(w, p, true, live(1, 0, 0, 15 * 1025)).use_sample);
        for (int i = 0; i < 4; ++i) TEST_ASSERT_FALSE(imu_watch_step(w, p, true, live(i, 0, 0, 17 * 1025)).use_sample);
        TEST_ASSERT_TRUE(imu_watch_step(w, p, true, live(5, 0, 0, 17 * 1025)).lost);
    }
    // free fall (about 0 g, noisy) is plausible: no lower norm bound
    {
        ImuWatch w;
        boot(w, p);
        for (int i = 0; i < 100; ++i) TEST_ASSERT_TRUE(imu_watch_step(w, p, true, live(i, 0, 0, 0)).use_sample);
    }
    // bus errors between repeated samples don't restart the repeat count: a powered-down IMU
    // on an intermittent cable (one bus error every few reads) still trips
    {
        ImuWatch w;
        boot(w, p);
        bool lost = false;
        for (int i = 0; i < 40 && !lost; ++i) {
            lost = imu_watch_step(w, p, i % 4 != 3, kZeros).lost;   // every 4th read is a bus error
        }
        TEST_ASSERT_TRUE(lost);
    }
}

void test_U_IMU_06_recovery_needs_a_reinit_a_settle_time_and_a_run_of_good_reads_then_reseeds() {
    const ImuWatchParams p;
    // boot with the IMU absent: lost, no reads, begin() retried every 100 ms
    ImuWatch w;
    TEST_ASSERT_TRUE(w.lost);
    TEST_ASSERT_FALSE(imu_watch_wants_read(w));
    imu_watch_reinit_done(w, p, false);   // setup()'s begin() failed
    for (int k = 0; k < 3; ++k) {
        for (int i = 0; i < p.retry_steps - 1; ++i) {
            const ImuWatchOut o = imu_watch_step(w, p, false, kZeros);
            TEST_ASSERT_TRUE(o.lost);
            TEST_ASSERT_FALSE(o.reinit);
            TEST_ASSERT_FALSE(imu_watch_wants_read(w));
        }
        TEST_ASSERT_TRUE(imu_watch_step(w, p, false, kZeros).reinit);
        imu_watch_reinit_done(w, p, false);
    }
    // plugged in: begin() succeeds, the outputs settle, then 20 good reads
    TEST_ASSERT_FALSE(imu_watch_step(w, p, false, kZeros).reinit);
    for (int i = 0; i < p.retry_steps - 2; ++i) imu_watch_step(w, p, false, kZeros);
    TEST_ASSERT_TRUE(imu_watch_step(w, p, false, kZeros).reinit);
    imu_watch_reinit_done(w, p, true);
    settle(w, p);
    // the run alternates between 5 and 15 deg nose up (rocking), ending on 15: the seed is the
    // mean (about 10 deg), not the last sample
    auto tilted = [](int i) {
        const float th = (i % 2 == 0 ? 5.0f : 15.0f) * kDeg;
        return live(i, static_cast<int16_t>(1025 * std::sin(th)), 0, static_cast<int16_t>(1025 * std::cos(th)));
    };
    ImuWatchOut o{};
    for (int i = 0; i < p.good_to_recover - 1; ++i) o = imu_watch_step(w, p, true, tilted(i));
    TEST_ASSERT_TRUE(o.lost);
    TEST_ASSERT_FALSE(o.reseed);
    o = imu_watch_step(w, p, true, tilted(p.good_to_recover - 1));
    TEST_ASSERT_FALSE(o.lost);
    TEST_ASSERT_TRUE(o.reseed);
    TEST_ASSERT_TRUE(o.use_sample);
    const ImuSample seed{o.reseed_acc_g, {0, 0, 0}, 25.0f};
    TEST_ASSERT_FLOAT_WITHIN(0.2f, 10.0f, pitch_inputs(seed, ImuMount{}).acc_pitch_deg);
    TEST_ASSERT_FALSE(imu_watch_step(w, p, true, live(20)).reseed);   // once only

    // a failure during the recovery run: unconfigured again, re-initialised 100 ms later
    for (int i = 0; i < p.fail_to_trip; ++i) imu_watch_step(w, p, false, kZeros);
    TEST_ASSERT_TRUE(w.lost);
    imu_watch_reinit_done(w, p, true);
    settle(w, p);
    run_live(w, p, 10);
    TEST_ASSERT_FALSE(imu_watch_step(w, p, false, kZeros).reinit);
    TEST_ASSERT_FALSE(imu_watch_wants_read(w));
    for (int i = 0; i < p.retry_steps - 1; ++i) TEST_ASSERT_FALSE(imu_watch_step(w, p, false, kZeros).reinit);
    TEST_ASSERT_TRUE(imu_watch_step(w, p, false, kZeros).reinit);

    // re-initialised but still reading one repeated sample: never trusted
    imu_watch_reinit_done(w, p, true);
    settle(w, p);
    for (int i = 0; i < 9; ++i) TEST_ASSERT_TRUE(imu_watch_step(w, p, true, kZeros).lost);
    TEST_ASSERT_TRUE(imu_watch_step(w, p, true, kZeros).lost);
    TEST_ASSERT_FALSE(imu_watch_wants_read(w));   // the 10th failed: unconfigured again
}

void test_U_IMU_07_recovery_waits_for_a_steady_run_and_slows_down_after_a_recent_trip() {
    const ImuWatchParams p;
    ImuWatch w;
    imu_watch_reinit_done(w, p, true);
    settle(w, p);
    // braking at 0.5 g: |acc| = 1.12 g, not steady; stays lost without re-initialising
    ImuWatchOut o = run_live(w, p, p.good_to_recover, 512, 1025);
    TEST_ASSERT_TRUE(o.lost);
    TEST_ASSERT_TRUE(o.unsteady);
    TEST_ASSERT_TRUE(imu_watch_wants_read(w));
    // free fall
    o = run_live(w, p, p.good_to_recover, 0, 0);
    TEST_ASSERT_TRUE(o.lost);
    TEST_ASSERT_TRUE(o.unsteady);
    // turning at 10 deg/s
    o = run_live(w, p, p.good_to_recover, 0, 1025, 571);
    TEST_ASSERT_TRUE(o.lost);
    TEST_ASSERT_TRUE(o.unsteady);
    // an offset unit reading 1.04 g at rest still recovers
    o = run_live(w, p, p.good_to_recover, 0, 1066);
    TEST_ASSERT_FALSE(o.lost);
    TEST_ASSERT_TRUE(o.reseed);

    // tripped again 2 s later: the next recovery needs 200 good reads (1 s), not 20
    run_live(w, p, 400);
    for (int i = 0; i < p.fail_to_trip; ++i) imu_watch_step(w, p, false, kZeros);
    TEST_ASSERT_TRUE(w.lost);
    imu_watch_reinit_done(w, p, true);
    settle(w, p);
    TEST_ASSERT_TRUE(run_live(w, p, p.good_to_recover_flap - 1).lost);
    TEST_ASSERT_TRUE(run_live(w, p, 1).reseed);

    // tripped just under 10 s later: still 200
    run_live(w, p, p.flap_window - 10);
    for (int i = 0; i < p.fail_to_trip; ++i) imu_watch_step(w, p, false, kZeros);
    TEST_ASSERT_TRUE(w.lost);
    imu_watch_reinit_done(w, p, true);
    settle(w, p);
    TEST_ASSERT_TRUE(run_live(w, p, p.good_to_recover_flap - 1).lost);
    TEST_ASSERT_TRUE(run_live(w, p, 1).reseed);

    // tripped after more than 10 s of good running: 20 reads again
    run_live(w, p, p.flap_window + 1);
    for (int i = 0; i < p.fail_to_trip; ++i) imu_watch_step(w, p, false, kZeros);
    imu_watch_reinit_done(w, p, true);
    settle(w, p);
    TEST_ASSERT_TRUE(run_live(w, p, p.good_to_recover).reseed);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_U_IMU_01_raw_counts_convert_at_the_configured_full_scales);
    RUN_TEST(test_U_IMU_02_accelerometer_pitch_follows_the_mounting);
    RUN_TEST(test_U_IMU_03_pitch_rate_is_positive_nose_up_for_any_mounting);
    RUN_TEST(test_U_IMU_04_a_run_of_failed_reads_trips_the_fallback_and_asks_for_a_reinit);
    RUN_TEST(test_U_IMU_05_implausible_samples_count_as_failed_reads);
    RUN_TEST(test_U_IMU_06_recovery_needs_a_reinit_a_settle_time_and_a_run_of_good_reads_then_reseeds);
    RUN_TEST(test_U_IMU_07_recovery_waits_for_a_steady_run_and_slows_down_after_a_recent_trip);
    return UNITY_END();
}
