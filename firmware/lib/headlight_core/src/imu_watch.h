// IMU loss detection and recovery (firmware-spec §2 "IMU lost", §1.3): losing the IMU falls
// back to a fixed mirror at the calibrated aim.
//
// An IMU that answers on the bus is not necessarily working: one that lost power comes back
// unconfigured, acknowledging reads and returning zeros. So a read only counts as good if the
// sample is plausible (norm not above 16 g, not the 10th identical sample in a row), and the IMU
// is trusted again only after it has been re-initialised, has settled, and has produced a run
// of good, steady reads. Boot goes through the same path: the watch starts lost and
// unconfigured. On recovery the caller re-seeds the filter from the run's mean accelerometer.
//
// Pure logic: one call per loop step. The caller reads the IMU only when
// imu_watch_wants_read() says so, runs the re-initialisation when a step asks for it, and
// reports the result with imu_watch_reinit_done(). Counts are in loop steps (5 ms at 200 Hz).
#pragma once

#include "imu_convert.h"

namespace hl {

struct ImuWatchParams {
    int fail_to_trip = 5;            // failed reads in a row before the fallback (25 ms)
    int good_to_recover = 20;        // good, steady reads in a row to trust the IMU again (100 ms)
    int good_to_recover_flap = 200;  // the same, if the trip came soon after a recovery (1 s)
    int flap_window = 2000;          // "soon": steps from a recovery to the next trip (10 s)
    int retry_steps = 20;            // between re-initialisation attempts (100 ms)
    int settle_steps = 20;           // no reads after a re-initialisation (100 ms)
    int repeat_limit = 10;           // the 10th identical raw sample in a row is implausible
    float max_norm_g = 16.0f;        // a sample above this is implausible (half the full scale)
    float steady_norm_tol_g = 0.06f; // recovery run: |mean acc| within 1 g +- this (until calibrated)
    float steady_gyro_dps = 5.0f;    // recovery run: |mean gyro| below this
};

struct ImuWatch {
    bool lost = true;          // starts lost: nothing is trusted until a recovery
    bool configured = false;   // a re-initialisation has succeeded since the last failure
    int wait = 0;              // unconfigured: steps to the next attempt; configured: settle steps left
    int run = 0;               // failures in a row (while trusted) or good reads in a row (while lost)
    int need = 0;              // length of the recovery run asked for now
    int since_recovery = -1;   // steps since the last recovery; -1 before the first
    int repeats = 0;           // identical raw samples in a row so far, including the last
    bool have_prev = false;
    ImuRaw prev{};
    Vec3 acc_sum{0, 0, 0};     // over the recovery run
    Vec3 gyro_sum{0, 0, 0};
};

struct ImuWatchOut {
    bool lost;           // hold the mirrors at the calibrated aim
    bool use_sample;     // this step's sample is good: feed it to the filter
    bool reinit;         // run the re-initialisation now and report it with imu_watch_reinit_done
    bool reseed;         // just recovered: set the filter and road estimate from reseed_acc_g
    bool unsteady;       // a recovery run was good but not steady: answering, not trusted yet
    Vec3 reseed_acc_g;   // mean accelerometer vector over the recovery run
};

// Whether the caller should read the IMU this step (configured and settled).
inline bool imu_watch_wants_read(const ImuWatch& w) { return w.configured && w.wait == 0; }

// One loop step. read_ok and raw are this step's read; ignored when no read was wanted.
ImuWatchOut imu_watch_step(ImuWatch& w, const ImuWatchParams& p, bool read_ok, const ImuRaw& raw);

// Result of a re-initialisation the last step asked for.
void imu_watch_reinit_done(ImuWatch& w, const ImuWatchParams& p, bool ok);

}  // namespace hl
