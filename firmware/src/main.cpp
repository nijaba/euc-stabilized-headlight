// Board entry point: the phase 2 bench loop (build plan phase 2, firmware-spec §2).
//
// Each 5 ms: read the IMU, run the pitch filter and the hill follower, and drive both mirrors'
// pitch servos. The yaw servos hold their trim: turn steering waits for the owner's decision
// (build plan phase 5). If the IMU is lost, both mirrors hold the calibrated aim (safety
// invariant 3) while the IMU is re-initialised; boot goes through the same recovery
// (firmware-spec §2, IMU lost). LEDs, auto-off, derating and the remote come in later phases.
//
// All the logic is in lib/headlight_core and tested on the host; this file only wires the
// hardware to it and keeps time.
#include <Arduino.h>
#include <Wire.h>

#include "board.h"
#include "imu_convert.h"
#include "imu_lsm6dso32.h"
#include "imu_watch.h"
#include "mirror_cmd.h"
#include "pitch_filter.h"
#include "road_follow.h"
#include "servo_out.h"
#include "telemetry.h"

namespace {

const hl::PitchFilterParams kFilterParams;
const hl::RoadFollowParams kRoadParams;
constexpr hl::MirrorParams kMirrorParams;
static_assert(hl::mirror_params_valid(kMirrorParams), "mirror parameters out of range");
static_assert(board::kAimDeg >= kMirrorParams.aim_min_deg && board::kAimDeg <= kMirrorParams.aim_max_deg,
              "bench aim outside AIM_MIN..AIM_MAX");
const hl::ImuWatchParams kWatchParams;
const hl::ServoPwmParams kServoParams;
const hl::ImuMount kMount;   // bench default: board flat, x forward, z up

constexpr uint32_t kLoopUs = 1000000UL / board::kLoopHz;
constexpr uint32_t kReportEvery = board::kLoopHz / board::kTelemetryHz;

Lsm6dso32 imu;
constexpr int kServoCount = 4;
ServoOut servos[kServoCount];   // left pitch, left yaw, right pitch, right yaw
ServoOut& servo_lp = servos[0];
ServoOut& servo_ly = servos[1];
ServoOut& servo_rp = servos[2];
ServoOut& servo_ry = servos[3];
const char* const kServoNames[kServoCount] = {"left pitch", "left yaw", "right pitch", "right yaw"};
hl::PitchFilter filter;
hl::RoadFollow road;
hl::ImuWatch watch;
hl::ImuSample last_sample{{0, 0, 1}, {0, 0, 0}, 25.0f};
bool follow_road = true;
bool was_lost = true;
uint32_t unsteady_log_ms = 0;   // rate limits for the recovery log lines (1 s)
uint32_t reinit_log_ms = 0;
uint32_t reinit_max_us = 0;     // slowest re-initialisation since the last log line (B-IMU-02)
uint32_t next_us = 0;
uint32_t ticks = 0;

// Re-initialise the IMU (firmware-spec §2, IMU lost): free the bus, restart Wire with a short
// timeout, then reset and configure the IMU and read the configuration back.
bool imu_reinit() {
    Wire.end();
    i2c_bus_clear(board::kSda, board::kScl);
    Wire.begin(board::kSda, board::kScl, board::kI2cHz);
    Wire.setTimeOut(board::kI2cTimeoutMs);
    return imu.begin(Wire, board::kImuAddr);
}

void drive_mirrors(float mirror_deg, float& servo_l, float& servo_r) {
    servo_l = hl::servo_command(kMirrorParams, board::kTrimDeg, board::kLeftPitchDir * mirror_deg);
    servo_r = hl::servo_command(kMirrorParams, board::kTrimDeg, board::kRightPitchDir * mirror_deg);
    servo_lp.write_deg(servo_l);
    servo_rp.write_deg(servo_r);
}

}  // namespace

void setup() {
    Serial.begin(115200);

    // Attach all four whatever happens to one of them, and say which failed (U-SRV-03).
    const int servo_pins[kServoCount] = {board::kServoLeftPitch, board::kServoLeftYaw,
                                         board::kServoRightPitch, board::kServoRightYaw};
    bool servo_ok[kServoCount];
    const bool servos_ok = servo_begin_all(servos, servo_pins, kServoCount, kServoParams, servo_ok);
    servo_ly.write_deg(board::kTrimDeg);
    servo_ry.write_deg(board::kTrimDeg);

    // The watch starts lost; this is its first re-initialisation. If it fails, the loop retries
    // every 100 ms. The filter is seeded on recovery, from a steady run of settled reads.
    const bool imu_ok = imu_reinit();
    hl::imu_watch_reinit_done(watch, kWatchParams, imu_ok);
    Serial.printf("headlight: Arduino-ESP32 %d.%d.%d, servos %s, IMU %s\n", ESP_ARDUINO_VERSION_MAJOR,
                  ESP_ARDUINO_VERSION_MINOR, ESP_ARDUINO_VERSION_PATCH, servos_ok ? "ok" : "FAILED",
                  imu_ok ? "ok" : "NOT FOUND, retrying");
    for (int i = 0; i < kServoCount; ++i)
        if (!servo_ok[i])
            Serial.printf("headlight: %s servo (GPIO %d) did not attach\n", kServoNames[i], servo_pins[i]);
    next_us = micros();
}

void loop() {
    const uint32_t now = micros();
    if (static_cast<int32_t>(now - next_us) < 0) return;
    next_us += kLoopUs;
    const float dt = 1.0f / board::kLoopHz;

    hl::ImuRaw raw{};
    const bool read_ok = hl::imu_watch_wants_read(watch) && imu.read(raw);
    const hl::ImuWatchOut w = hl::imu_watch_step(watch, kWatchParams, read_ok, raw);
    if (w.unsteady && millis() - unsteady_log_ms >= 1000) {
        unsteady_log_ms = millis();
        Serial.println("headlight: IMU answering but not steady, holding the aim");
    }
    if (w.lost != was_lost) Serial.println(w.lost ? "headlight: IMU lost, holding the aim" : "headlight: IMU trusted");
    was_lost = w.lost;
    const bool lost = w.lost;

    if (w.reseed) {   // start from the recovery run's mean, not from before the loss
        last_sample.acc_g = w.reseed_acc_g;
        filter.pitch_deg = hl::pitch_inputs(last_sample, kMount).acc_pitch_deg;
        road.road_imu_deg = filter.pitch_deg;
        road.hold_s = 0.0f;   // a hold-off from before the loss doesn't apply to the new estimate
    }

    float mirror = 0.0f;
    if (lost) {
        mirror = hl::mirror_command(kMirrorParams, 0.0f, board::kAimDeg);   // fixed at the aim
    } else {
        if (w.use_sample) last_sample = hl::imu_convert(raw);   // a glitch reuses the last sample
        const hl::PitchInputs in = hl::pitch_inputs(last_sample, kMount);
        hl::pitch_filter_step(filter, kFilterParams, in.gyro_rate_dps, in.acc_pitch_deg, in.acc_norm_g, dt);
        hl::road_follow_step(road, kRoadParams, filter.pitch_deg, in.acc_pitch_deg, in.acc_norm_g, dt);
        const float err = hl::mirror_pitch_error(kMirrorParams, filter.pitch_deg, road.road_imu_deg, follow_road, 0.0f);
        mirror = hl::mirror_command(kMirrorParams, err, board::kAimDeg);
    }
    float servo_l = 0.0f, servo_r = 0.0f;
    drive_mirrors(mirror, servo_l, servo_r);
    // Re-initialise after the mirrors are at the aim: on a stuck bus it can take ~20 ms.
    if (w.reinit) {
        const uint32_t t0 = micros();
        const bool ok = imu_reinit();
        const uint32_t took_us = micros() - t0;
        hl::imu_watch_reinit_done(watch, kWatchParams, ok);
        if (took_us > reinit_max_us) reinit_max_us = took_us;
        if (ok || millis() - reinit_log_ms >= 1000) {   // every success, failures once a second
            reinit_log_ms = millis();
            Serial.printf("headlight: IMU re-init %s, slowest %lu us, free heap %lu\n", ok ? "ok" : "failed",
                          static_cast<unsigned long>(reinit_max_us), static_cast<unsigned long>(ESP.getFreeHeap()));
            reinit_max_us = 0;
        }
    }

    if (++ticks % kReportEvery == 0) {
        const hl::TelemetryFrame f{millis(), filter.pitch_deg, road.road_imu_deg, mirror, servo_l, servo_r,
                                   last_sample.temp_c, lost ? hl::HeadState::ImuLost : hl::HeadState::Run};
        char line[128];
        if (hl::telemetry_format(line, sizeof line, f) > 0) Serial.println(line);
    }

    // If a step overran (e.g. the bus hung), don't try to catch up with a burst of steps.
    if (static_cast<int32_t>(micros() - next_us) > static_cast<int32_t>(kLoopUs)) next_us = micros();
}
