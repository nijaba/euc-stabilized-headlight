#include "imu_watch.h"

#include <cmath>

namespace hl {

namespace {

float norm(const Vec3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

bool same(const ImuRaw& a, const ImuRaw& b) {
    return a.temp == b.temp && a.gx == b.gx && a.gy == b.gy && a.gz == b.gz && a.ax == b.ax &&
           a.ay == b.ay && a.az == b.az;
}

void clear_run(ImuWatch& w) {
    w.run = 0;
    w.acc_sum = {0, 0, 0};
    w.gyro_sum = {0, 0, 0};
}

void forget_samples(ImuWatch& w) {
    w.repeats = 0;
    w.have_prev = false;
}

// Classifies one read and updates the repeat count. A bus error carries no sample and leaves
// the count alone, so bus errors interleaved with a repeated sample can't hide it.
bool good_read(ImuWatch& w, const ImuWatchParams& p, bool read_ok, const ImuRaw& raw, ImuSample& s) {
    if (!read_ok) return false;
    w.repeats = (w.have_prev && same(raw, w.prev)) ? w.repeats + 1 : 1;
    w.prev = raw;
    w.have_prev = true;
    if (w.repeats >= p.repeat_limit) return false;
    s = imu_convert(raw);
    return norm(s.acc_g) <= p.max_norm_g;
}

}  // namespace

ImuWatchOut imu_watch_step(ImuWatch& w, const ImuWatchParams& p, bool read_ok, const ImuRaw& raw) {
    ImuWatchOut out{w.lost, false, false, false, false, {0, 0, 0}};
    if (w.since_recovery >= 0 && w.since_recovery < p.flap_window) ++w.since_recovery;

    if (!w.configured) {   // no read was made: count down to the next attempt
        if (w.wait > 0) --w.wait;
        out.reinit = w.wait == 0;
        return out;
    }
    if (w.wait > 0) {   // settling after a re-initialisation: no read was made
        --w.wait;
        return out;
    }

    ImuSample s{};
    const bool good = good_read(w, p, read_ok, raw, s);

    if (!w.lost) {
        if (good) {
            w.run = 0;
            out.use_sample = true;
            return out;
        }
        if (++w.run < p.fail_to_trip) return out;   // a glitch: the caller reuses the last sample
        // trip: fall back, and re-initialise now
        w.lost = true;
        w.configured = false;
        w.wait = 0;
        w.need = (w.since_recovery >= 0 && w.since_recovery < p.flap_window) ? p.good_to_recover_flap
                                                                             : p.good_to_recover;
        clear_run(w);
        forget_samples(w);
        out.lost = true;
        out.reinit = true;
        return out;
    }

    if (!good) {   // a failure during the recovery run: not configured any more
        w.configured = false;
        w.wait = p.retry_steps;
        clear_run(w);
        forget_samples(w);
        return out;
    }
    w.acc_sum = {w.acc_sum.x + s.acc_g.x, w.acc_sum.y + s.acc_g.y, w.acc_sum.z + s.acc_g.z};
    w.gyro_sum = {w.gyro_sum.x + s.gyro_dps.x, w.gyro_sum.y + s.gyro_dps.y, w.gyro_sum.z + s.gyro_dps.z};
    const int need = w.need > 0 ? w.need : p.good_to_recover;
    if (++w.run < need) return out;

    const float n = static_cast<float>(w.run);
    const Vec3 acc{w.acc_sum.x / n, w.acc_sum.y / n, w.acc_sum.z / n};
    const Vec3 gyro{w.gyro_sum.x / n, w.gyro_sum.y / n, w.gyro_sum.z / n};
    clear_run(w);
    if (std::fabs(norm(acc) - 1.0f) > p.steady_norm_tol_g || norm(gyro) >= p.steady_gyro_dps) {
        out.unsteady = true;   // braking, free fall or turning: start another run
        return out;
    }
    w.lost = false;
    w.since_recovery = 0;
    out.lost = false;
    out.use_sample = true;
    out.reseed = true;
    out.reseed_acc_g = acc;
    return out;
}

void imu_watch_reinit_done(ImuWatch& w, const ImuWatchParams& p, bool ok) {
    w.configured = ok;
    w.wait = ok ? p.settle_steps : p.retry_steps;
    clear_run(w);
    forget_samples(w);
}

}  // namespace hl
