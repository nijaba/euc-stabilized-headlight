// Mirror and servo command for one mirror's pitch axis (firmware-spec §2).
//
// The mirror doubles the angle, so it moves by half the pitch error, the other way.
// Pure logic: angles in degrees (servo angle in servo degrees, after the linkage).
#pragma once

namespace hl {

// Highest calibrated aim any parameter set may use (AIM_MAX, firmware-spec §2): the cutoff stays
// at least 0.5 deg below the reference.
constexpr float kAimCeilingDeg = -0.5f;

struct MirrorParams {
    float mirror_max_deg = 7.5f;   // mechanical mirror travel, each way
    float linkage_ratio = 4.0f;    // servo degrees per mirror degree (~4:1)
    float servo_min_deg = 0.0f;    // servo's mechanical limits
    float servo_max_deg = 180.0f;
    // Calibrated aim, aim_deg (firmware-spec §2): up positive, never above the reference.
    float aim_min_deg = -4.0f;       // AIM_MIN
    float aim_max_deg = -0.5f;       // AIM_MAX; never above kAimCeilingDeg
    float aim_default_deg = -1.2f;   // used when the stored aim isn't a finite number
    float level_offset_max_deg = 2.0f;   // level_offset bound, each way (provisional)
};
// Build-time check for a parameter set: every field finite and in range, bounds in order, and
// the aim under the ceiling (NaN fails every comparison, so it fails here).
constexpr bool mirror_params_valid(const MirrorParams& p) {
    return p.aim_min_deg <= p.aim_default_deg && p.aim_default_deg <= p.aim_max_deg &&
           p.aim_max_deg <= kAimCeilingDeg && p.aim_min_deg > -90.0f &&
           p.level_offset_max_deg >= 0.0f && p.level_offset_max_deg < 90.0f &&
           p.mirror_max_deg > 0.0f && p.mirror_max_deg < 90.0f &&
           p.linkage_ratio > 0.0f && p.linkage_ratio < 100.0f &&
           p.servo_min_deg >= 0.0f && p.servo_min_deg < p.servo_max_deg && p.servo_max_deg <= 360.0f;
}
static_assert(mirror_params_valid(MirrorParams{}), "default mirror parameters out of range");

// Pitch error the mirror corrects: against the road when follow_road is on (default),
// otherwise against gravity level plus level_offset.
// level_offset is clamped to +/-level_offset_max_deg; a non-finite value (or bound) gives 0.
float mirror_pitch_error(const MirrorParams& p, float pitch_deg, float road_deg, bool follow_road,
                         float level_offset_deg);

// Calibrated aim clamped to aim_min_deg..aim_max_deg, with aim_max_deg capped at kAimCeilingDeg;
// a non-finite value gives aim_default_deg (itself clamped to the same range). A non-finite bound
// falls back to the ceiling; whatever the bounds, the result never rises above the ceiling.
float aim_clamp(const MirrorParams& p, float aim_deg);

// Mirror angle from nominal: -err/2 + aim/2 with the aim clamped (aim_clamp), then clamped
// to the mirror's travel. A non-finite error counts as 0 (the mirror at the clamped aim).
float mirror_command(const MirrorParams& p, float err_deg, float aim_deg);

// Servo angle: trim + mirror * linkage ratio, clamped to the servo's limits.
float servo_command(const MirrorParams& p, float trim_deg, float mirror_deg);

}  // namespace hl
