#include "mirror_cmd.h"

#include <algorithm>
#include <cmath>

namespace hl {

float mirror_pitch_error(const MirrorParams& p, float pitch_deg, float road_deg, bool follow_road,
                         float level_offset_deg) {
    if (follow_road) return pitch_deg - road_deg;
    const float lim = std::isfinite(p.level_offset_max_deg) ? std::fabs(p.level_offset_max_deg) : 0.0f;
    const float offset = std::isfinite(level_offset_deg) ? std::clamp(level_offset_deg, -lim, lim) : 0.0f;
    return pitch_deg - offset;
}

float aim_clamp(const MirrorParams& p, float aim_deg) {
    // A non-finite or out-of-order bound falls back to the ceiling.
    const float hi = (std::isfinite(p.aim_max_deg) && p.aim_max_deg <= kAimCeilingDeg) ? p.aim_max_deg : kAimCeilingDeg;
    const float lo = (std::isfinite(p.aim_min_deg) && p.aim_min_deg <= hi) ? p.aim_min_deg : hi;
    float aim = std::isfinite(aim_deg) ? aim_deg : p.aim_default_deg;
    if (!std::isfinite(aim)) aim = hi;
    return std::clamp(aim, lo, hi);
}

float mirror_command(const MirrorParams& p, float err_deg, float aim_deg) {
    // A non-finite error counts as 0: the mirror holds the clamped aim, as when the IMU is lost.
    const float err = std::isfinite(err_deg) ? err_deg : 0.0f;
    return std::clamp(-err / 2.0f + aim_clamp(p, aim_deg) / 2.0f, -p.mirror_max_deg, p.mirror_max_deg);
}

float servo_command(const MirrorParams& p, float trim_deg, float mirror_deg) {
    return std::clamp(trim_deg + mirror_deg * p.linkage_ratio, p.servo_min_deg, p.servo_max_deg);
}

}  // namespace hl
