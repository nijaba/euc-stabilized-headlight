#include "mirror_cmd.h"

#include <algorithm>
#include <cmath>

namespace hl {

float mirror_pitch_error(const MirrorParams& p, float pitch_deg, float road_deg, bool follow_road,
                         float level_offset_deg) {
    if (follow_road) return pitch_deg - road_deg;
    const float offset = std::isfinite(level_offset_deg)
                             ? std::clamp(level_offset_deg, -std::fabs(p.level_offset_max_deg), std::fabs(p.level_offset_max_deg))
                             : 0.0f;
    return pitch_deg - offset;
}

float aim_clamp(const MirrorParams& p, float aim_deg) {
    const float aim = std::isfinite(aim_deg) ? aim_deg : p.aim_default_deg;
    return std::clamp(aim, p.aim_min_deg, std::max(p.aim_min_deg, p.aim_max_deg));
}

float mirror_command(const MirrorParams& p, float err_deg, float aim_deg) {
    return std::clamp(-err_deg / 2.0f + aim_clamp(p, aim_deg) / 2.0f, -p.mirror_max_deg, p.mirror_max_deg);
}

float servo_command(const MirrorParams& p, float trim_deg, float mirror_deg) {
    return std::clamp(trim_deg + mirror_deg * p.linkage_ratio, p.servo_min_deg, p.servo_max_deg);
}

}  // namespace hl
