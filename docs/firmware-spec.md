# Firmware Specification

- **Target:** Seeed XIAO ESP32-S3.
- **Framework:** Arduino-ESP32 core 3.x under PlatformIO, through the pinned pioarduino platform (design §7).
- **BLE:** NimBLE-Arduino, acting as an HID host.
- **Pin map:** see [`design.md` §7](design.md#7-electronics).

## 1. Safety invariants (always true)

1. The beam is **never switched fully off by the remote or by heat while the wheel is moving.**
2. An obstacle detected by the lidar can **never raise** the beam.
3. Losing a sensor or the remote falls back to a safe state:
   - lidar → IMU only
   - IMU → fixed mirror at the calibrated aim, reduced brightness
   - remote → keep the current mode
4. All brightness changes are rate-limited, so there are no visible steps or flicker.
5. If the MCU dies, the BuckBlock DIM inputs float and the light runs at full current (hardware failsafe).
6. The cornering lights only add light. They never dim or move the main beam, and any fault turns them off.

## 2. Control loop (200–400 Hz)

```c
// gated complementary filter: trust the accelerometer only when not accelerating
pitch += gyro_pitch_rate * dt;                       // rate about the learned pitch axis
bool steady = fabsf(norm(acc)/G - 1) < 0.03f && fabsf(gyro_pitch_rate) < 5.0f;
if (steady) pitch += (dt / TAU_ACC) * (acc_pitch - pitch);   // slow absolute correction, TAU_ACC = 0.25 s

// hill following: remove the pitch the acceleration explains, then follow fast
float a_long = G * (sinf(acc_pitch) - sinf(pitch));  // longitudinal acceleration
float raw    = pitch + K_TILT * atan2f(a_long, G);   // ≈ road grade; K_TILT ≈ 1, learned
bool  jolt   = fabsf(a_long) > 1.0f || fabsf(norm(acc)/G - 1) > 0.2f;
hold = jolt ? 0.3f : fmaxf(0, hold - dt);            // 0.3 s hold-off after hard acceleration or a bump
if (hold == 0) road_imu += (raw - road_imu) * dt / TAU_ROAD;   // TAU_ROAD = 0.3 s
road      = lidar_ok ? blend(road_imu, lidar_grade) : road_imu;

float err    = pitch - (follow_road ? road : level_offset);
float mirror = clamp(-err / 2 + aim_down / 2, -7.5f, 7.5f);   // mirror doubles the angle
servo_write_deg(trim + mirror * LINKAGE_RATIO);                // ≈ 4:1
```

- **Why the gate:** the accelerometer can't tell braking from tilting. 0.5 g of braking reads as about 27° of false tilt.
- **Loop rate and the correction's time constant (2026-11-22):** the loop runs at **200 Hz**. The accelerometer correction is set as a time constant, `TAU_ACC` = 0.25 s, rather than a per-step gain: the earlier 0.02 per step was the same speed at 200 Hz but twice as fast at 100 Hz and half as fast at 400 Hz. U-FILT-05 checks the speed doesn't depend on the loop rate.
- **IMU (design §7):** read at the loop rate, configured for ±32 g and ±500 dps at 416 Hz. Pitch is the rate about the head's right axis (forward × up) and `atan2(acc·forward, acc·up)`. Until calibration (§3 B and C) learns the axes, the bench firmware assumes the breakout lies flat with its x axis forward and z up.
- **IMU lost (invariant 3, revised 2026-12-06):** an IMU that answers on the bus is not necessarily working. One that lost power comes back powered down with its default registers: it acknowledges every read and returns zeros or stale data. So the IMU is trusted only after it has been configured and has since produced live, steady data.
  - **A failed read** is a bus error or an implausible sample: an accelerometer norm above 16 g (half the full scale; real impacts reach it only for a sample or two), or a sample that is the 10th or later of identical raw samples in a row (temperature, gyro and accelerometer words all equal; 9 identical comparisons, 45 ms at 200 Hz). A bus error carries no sample and leaves the repeat count as it is, so a powered-down IMU on an intermittent cable is still caught (a live sensor never repeats anyway). A live sensor's noise (about 2 LSB rms per accelerometer axis, 3 LSB per gyro axis) changes at least one of the six axis words between fresh samples. The rule needs the output data rate (416 Hz) above the loop rate, so each read sees a new sample. A powered-down or unconfigured LSM6DSO32 repeats one sample, so it is caught within about 70 ms. There is no lower norm bound: free fall over a kerb drop or a jump reads near 0 g for over 100 ms and must not trip the fallback.
  - **Implausible samples are never fed to the filter.** The first 9 identical samples are fed in: a frozen live value only holds the filter for 45 ms, and zeros (norm 0) shut both the filter's gate and the hill follower.
  - **Trip:** 5 failed reads in a row (25 ms) switch both mirrors to the calibrated aim. A single failed read, or a shorter run, reuses the last good sample.
  - **Re-initialisation:** on the trip, and then every 100 ms until it succeeds: clear the bus (9 SCL pulses, then a STOP), check `WHO_AM_I`, software-reset the IMU, write the configuration and read it back. It succeeds only if every step does. While the IMU is unconfigured, no reads are made, only these attempts.
  - **Recovery:** after a successful re-initialisation, the IMU is not read for 100 ms while its outputs settle (the gyro takes tens of ms to start). Then it takes a run of good reads: 20 (100 ms), or 200 (1 s) if the trip came within 10 s of the previous recovery, so an intermittent cable doesn't flap the beam. The run must also be steady: the mean accelerometer vector's norm within 1 ± 0.06 g and the mean gyro vector's norm under 5 °/s over the run. A steady run switches back. A run that isn't steady starts again without re-initialising, so the head stays in the fallback while braking, in free fall or turning hard, and the serial log says the IMU is answering but not steady, so a stuck recovery can be told from a dead IMU. The ±0.06 g allows for the accelerometer's offset and sensitivity errors (a unit reading 1.03 g at rest must still recover, at boot above all); once calibration (§3 B) learns the at-rest norm, the check can use the norm scaled by it with a tighter tolerance. B-IMU-02 measures the at-rest norm. A failed read during the run marks the IMU unconfigured, and the next re-initialisation follows 100 ms later. Recovery takes at least 200 ms. Because the run (20) is longer than the repeat limit (10), a powered-down IMU can never pass it.
  - **Re-seed:** on recovery, the filter pitch and the hill follower's road estimate are set to the accelerometer pitch of the mean accelerometer vector over the run, rather than kept at their values from before the loss. The steady check keeps braking (0.5 g reads as about 27° of false pitch) or free fall out of the seed; gentler acceleration within the 0.06 g tolerance (up to about 0.35 g, about 20° of seed error) can still bias it; the filter's gate then corrects it at rest.
  - **Boot is a recovery:** the firmware starts with the IMU counted as lost and unconfigured, so a missing IMU at power-on is retried every 100 ms, the first reads wait out the settle time, and the filter starts from the same re-seed instead of a single sample read before data was ready. Telemetry reports `IMU_LOST` until then (at least 200 ms after boot), which is accurate: the IMU isn't trusted yet.
  - **Bus timeout:** the I²C timeout is 2 ms, not the Arduino default of 50 ms (a 14-byte read at 400 kHz takes about 0.4 ms). A step with a read on a stuck bus takes at most about 2 ms more. A re-initialisation step on a stuck bus takes up to about 20 ms; it happens at most every 100 ms, only while in the fallback, and the loop doesn't try to catch up afterwards.
  - Brightness is reduced on the trip and restored on recovery through the rate limiter (invariant 4), with the LED control (phase 3). The limiter must work on elapsed time, not a fixed 5 ms step, since a re-initialisation step can take up to 20 ms. Tests: U-IMU-04 to 07, B-IMU-02, R-IMU-01.
- **Road reference:** `follow_road` (on by default) aims the beam at the road. When off, the beam holds pure gravity level.
- **Response time (owner requirement, 2026-11-21).** The wheel pitches up to **±10°** when accelerating or braking, and the beam must adapt in **under 1 s**.
  - **Pitch from accelerating or braking:** the mirror cancels it directly. A 10° change needs 5° of mirror, and the servo moves that in under 50 ms (design §2, B-MIR-01), so the beam is corrected within about 0.1 s.
  - **A change of road grade:** the hill follower settles to 95% in 0.9 s (τ = 0.3 s). The earlier follower, with τ = 4 s, took about 12 s.
- **Hill follower (adopted 2026-11-21, owner decision; replaces `road_imu += (pitch − road_imu)·dt / 4 s`).** The v4 ride demo, run with ±10° of pitch, showed three faults in the old follower:
  - **Acceleration reads as a hill.** After 3 s of acceleration at 10° of pitch, the cutoff creeps from 38 m to about 7 m; after braking it overshoots to about 79 m.
  - **Even a gentle speed-up of 0.15 m/s² does it.** That tilts the wheel only 0.9°, but the follower soon treats it as a downhill and the cutoff falls to about 18–24 m.
  - **Slow over a crest.** Going from +8% to −8%, the estimate keeps the climb, so the cutoff points above the falling road for about 4 s after the top (IMU only).

  The fix, now in the loop above: before following, remove the pitch that the measured acceleration explains, then follow fast. Freeze only during hard acceleration or a jolt.
  - **Why it can be fast:** the old follower had to be slow because the only signal it had was pitch, which mixes hills and acceleration. Removing the acceleration's share first leaves mostly the road grade, so a 0.3 s time constant is safe. A grade change settles within 0.9 s, inside the 1 s requirement.
  - **`K_TILT`:** how much the wheel pitches per unit of `atan(a/g)`. 1.0 means the wheel pitches by the balance angle, so 10° at about 1.7 m/s². The default is 1.0. It is learned from steady accelerations on flat ground, or set from the calibration page (§11).
  - **Why freeze at all:** above 1 m/s² (about 6° of tilt), an error in `K_TILT` would matter. A bump's jolt corrupts both the pitch and `a_long` for a moment. Holding 0.3 s covers both.
  - **Simulated result** (perfect IMU, servo 150°/s at the mirror, same ride with ±10° of pitch):

    | Part of the ride | Old follower | Adopted |
    |---|---|---|
    | Accelerating, 10° nose-down | cutoff 38 → 7 m | 38 m |
    | Braking, 10° nose-up | up to 79 m | ≤ 38 m |
    | Gentle 0.15 m/s² speed-up | 18–24 m | 38 m |
    | Time above the road after an 8% crest | ~4.1 s | ~1.9 s |
    | Pitch correction for accelerating or braking | ~0.05 s (servo) | ~0.05 s (servo) |
    | Grade change, 95% settled | ~12 s | ~0.9 s |

  - **If the wheel pitches 20% more or less than `K_TILT` assumes:** the cutoff stays between 31 and 50 m through hard acceleration and braking.
  - **Not fixable by the IMU:** before a crest, a beam parallel to the climbing road passes over the top; at the bottom of a hill, the rising road ahead catches the beam short (about 11 m). Only the lidar, which sees the road ahead, removes these.
  - **Tests:** U-ROAD-01 and U-ROAD-03 to 06, B-MIR-01, R-AIM-02 and R-ROAD-01 to 02 in the test plan. The thresholds (1 m/s², 0.2 g, 0.3 s) and `K_TILT` are starting values to tune with bench and ride logs.
- **Servo output (v4: four servos, pitch and yaw for each mirror, each with its own trim):** 50–333 Hz PWM from the ESP32's LEDC peripheral, clamped to the mechanical limits. The bench firmware starts at 50 Hz with 14-bit duty and a 500–2500 µs pulse for 0–180° (check each servo's range in B-MIR-03), and a direction sign per servo, since the right side is mirror-image. Until the turn rule is decided (build plan phase 5), the yaw servos hold their trim.

## 3. Calibration (saved in NVS)

| Step | When | Procedure | Stored |
|---|---|---|---|
| A. Mirror trim | Once, at home | Aim at a wall; remote clicks move the hotspot to lamp height | `trim` (servo µs) |
| B. Level | After mounting | Hold the wheel upright with the **pedals level** (phone level app), hold the button 3 s, keep still 2 s | gravity vector in IMU axes; lidar height `h` (if fitted) |
| C. Pitch axis | Right after B | LED blinks: rock the wheel forward and back 3 times by the handle | pitch axis = main axis of the gyro motion |
| D. Aim | At a wall 10 m away, or on the first night ride | Aim mode: remote moves the low-beam cutoff line to about 20 cm below the lamp's height on the wall (about 1.2° down, so it meets the road about 38 m ahead with the head at 0.8 m) | `aim_down` |

- After calibration, pitch is measured as rotation about the learned axis, relative to the learned gravity vector. The head only needs to face forward within about 10°.
- **Optional:** slowly refine `level_offset` from the average steady pitch while cruising on flat road.

## 4. Auto-off state machine

| Condition | Detection | Action |
|---|---|---|
| Picked up / trolley mode | `|pitch − level| > 35°` for > 0.3 s | Beam off at once, mirror parked. Back on when level for 1 s |
| Crash / wheel on its side | Impact > 4 g **or** roll > 60°, then still | Off; button press to restore |
| Parked | Gyro RMS ≈ 0 for 2 min (a ridden EUC always wobbles a little) | Dim to 20% |
| Parked for longer | Same, 10 min | Sleep: IMU wake-on-motion on INT1, ESP32 light sleep. The bank may cut power, which is fine |
| Moving again | IMU interrupt | Restore the last mode |

All transitions have hysteresis.

## 5. Thermal derating

Inputs:
- the heatsink NTC (D1)
- the IMU's on-chip temperature sensor (internal temperature)

| Heatsink | Action |
|---|---|
| < 60 °C | Full power |
| 60–80 °C | Spot dims first, then flood, linearly down to 40% |
| > 80 °C | Flood only at 25%, ring LED amber pattern |
| > 90 °C or NTC open/short | 10% failsafe |
| Internal > 65 °C | Cap total power |

- Ramp at most 2% per second, with 5 °C hysteresis.
- Minimum brightness while moving (see invariant 1).
- Boost mode (2.1 A) is allowed only below 60 °C and for at most 60 s at a time.

## 6. Input-voltage handling

| Input voltage | Action |
|---|---|
| ≥ 13 V | Normal |
| 10–13 V (bank fell back to 12 V or 9 V) | Cap brightness; warn with the ring LED |
| < 10 V | Flood only at 30%, warn |

## 7. BLE remote

- The head is a NimBLE HID host and bonds only to the whitelisted remote.

**Remote options:**
- **Cheap:** a BLE camera shutter or page-turner ring (HID consumer keys).
  - These sleep, and the first press after sleeping can take 1–3 s or be lost.
- **Recommended:** DIY XIAO nRF52840 with 2 buttons.
  - Stays connected at about 100 ms intervals, so presses arrive in roughly 100 ms or less.
  - Lasts days on 150 mAh.

| Input | Action |
|---|---|
| Click | Low ↔ high |
| Hold | Flash-to-pass (high while held) |
| Double-click | Low-beam level 50 / 75 / 100% |
| Hold 3 s, **stationary only** | On / off |
| Triple-click then hold 2 s, **stationary only** | Start the Wi-Fi calibration page (§11) |
| Combos (TBD) | Enter trim mode (A) / aim mode (D), boost |

If the remote disconnects, the light keeps its current mode. The button on the head mirrors the remote's actions.

## 8. Lidar road-slope fusion (optional TFS20-L)

- **Input:** range `d` and signal strength at 100 Hz, over I²C (TFS20-L at its default address 0x10; TF02-Pro until 2026-11-21). In sunlight the TFS20-L reaches only about 9 m on dark asphalt, so "no return" will be more frequent than with the TF02-Pro. The crest rule below already answers it in the safe direction (a small downward bias, then the IMU estimate); B-LID-01 will show how often it happens.
- **Grade:** `φ = atan2(h − d·sin β, d·cos β)`, where `β` is the ray's true depression angle from the IMU.
- **Filtering:** median over about 100 ms, then rate-limited.

**Rejection rules:**

| Situation | Signature | Response |
|---|---|---|
| Obstacle (car, person, kerb) | Implied grade > +12% or a sudden range drop | Ignore; hold the last good value, decaying to `road_imu`. **Never lift.** |
| Crest / road falls away | No return or range at the maximum | Small downward bias, then decay to `road_imu` |
| Wet / specular road, spray | Low signal strength or dropouts | Lower weight → `road_imu` |
| Healthy | Consistent returns, plausible grade | Blend: `road = road_imu + k·(lidar_grade − road_imu)` |

## 9. Telemetry and debugging

- Serial log over the XIAO's USB-C: pitch, mirror command, temperatures, input voltage, state.
- **Format (2026-11-22):** one line of key=value pairs at 20 Hz, 115200 baud, for example `t=12345 pitch=+1.23 road=+0.40 mirror=-0.42 sl=88.3 sr=91.7 timu=31.5 st=RUN` (time in ms, filtered pitch, road grade, pitch mirror command, left and right pitch servo angles, IMU temperature, state). Input voltage and the heatsink temperature join it with the phase 3 hardware.
- Optional: log to flash at 50 Hz for analysing rides afterwards.

## 10. Cornering lights (v3 only)

Layout v4 (adopted 2026-11-21) has no cornering lights: the beam on the turn side swings into the curve instead and the other stays straight (design §5). The yaw rule for v4 is still to be written here. This section and its tests (U-CRN) apply to v3.

**Constraint on the v4 yaw rule (finding, 2026-11-22; design §5, cutoff roll in turns):** swinging a beam sideways rolls its cutoff by the swing angle, against the lean. The rule must keep the swung cutoff near level, so the proposal is `swing = min(look-ahead swing, |lean| + 3°)`, and the mirror pitch must level the cutoff traced through the mirror rather than a level line. Planned test: U-TURN-01. The outside beam's full-lean tilt is an open decision.

Two fixed lights aimed 30° outward and 10° down (design §3). Left on D3, right on a back-pad GPIO, each through a 700 mA driver's PWM input.

- **Inputs:** lean angle (roll about the learned forward axis, from the same gated filter as pitch) and yaw rate (gyro about the learned vertical axis). `now` is passed in.
- **Side:** the side the wheel turns toward: the sign of the yaw rate, which must agree with the lean direction.
- **On:** while moving, when |lean| > 8° **or** |yaw rate| > 20°/s for 150 ms.
- **Off:** when |lean| < 5° **and** |yaw rate| < 12°/s for 400 ms, when stationary or parked, or on any sensor fault.
- **Brightness:** 40% at the threshold, rising linearly to 100% at 20° of lean.
- **Fades:** in over 0.2 s, out over 0.6 s.
- **Thermal cap:** after 20 s continuously at full power on one side, that side falls to 50% until it has been off for 20 s.
- Only one side is lit at a time. If the inputs flip side, the old side fades out as the new one fades in.

## 11. Calibration and settings: how they're controlled (decided 2026-11-21)

**Decision (owner, 2026-11-21): option B, the Wi-Fi calibration page, with the button and remote (A) kept as a full fallback.** Every calibration step and the everyday controls stay usable without a phone; the page adds feedback, settings and logs.

Options considered:

| Option | What the rider uses | Works on | Extra parts | Effort | Notes |
|---|---|---|---|---|---|
| A. Button and remote only (current) | Button holds and clicks, ring-LED blinks | — | None | Low | Hard to see what's happening; no logs |
| **B. Calibration page over the head's own Wi-Fi (recommended)** | Any phone's browser, joined to the head's hotspot | iPhone and Android, no install | None (the ESP32-S3 has Wi-Fi) | Medium | Live pitch and aim, guided steps, settings, ride-log download |
| C. Web Bluetooth page | A browser page talking Bluetooth to the head | Android and desktop Chrome only; **not iPhone** | None | Medium | Rules out iPhone riders |
| D. Native phone app | An app from the app stores | iPhone and Android | None | High | Store accounts, reviews and upkeep; overkill |

**How B works:**
- **Starting it:** on the head button, triple-click then hold 2 s, **stationary only**; or a remote combo (TBD, §7). A plain hold is avoided because hold 3 s is already on/off. The head starts a hotspot named `EUC-Light-` plus a random 4-character suffix, with a random WPA2 password generated on first boot and shown in the serial log and on a printed label. No personal data.
- **It stops** after 10 min idle, or as soon as the wheel moves. The hotspot is never on while riding.
- **The page,** served from the ESP32's flash:
  - live pitch and roll
  - guided calibration steps A–D with a mirror-trim slider and an aim slider
  - settings: modes, brightness levels, cornering thresholds or, for v4, yaw limits
  - ride-log download as CSV
  - over-the-air updates possibly later
- **Fallback:** if the phone or the page fails, every step in §3 still works with the button and the remote, exactly as before.
- **Safety:** the firmware validates every setting and clamps it to safe ranges. No setting can break a safety invariant (§1); for example, the minimum brightness while moving has a floor.
- **Security, from the project rules:**
  - a strict Content Security Policy, with no external scripts or fonts
  - every displayed value escaped
  - writes as POST with a JSON body and a request ID applied once
  - a rate limit on writes
  - the password changeable from the page
- **Dependencies:** Arduino-ESP32's built-in Wi-Fi and WebServer, so no new libraries. Wi-Fi draws ~100 mA, only while calibrating.

**Tests:** U-CFG-01 to U-CFG-04 and B-CFG-01 in the test plan. The page itself is designed under the project's web rules when the firmware reaches it.

## 12. High-beam width by speed (proposal, 2026-11-21: owner chose the approach and the IMU speed source; values to confirm)

The high beam is two narrow spots (Carclo 10003, ~8–12°, design §3): about 25,000 cd and ~160 m to 1 lux, but only ~5 m wide at 30 m. Each spot shares a mirror with one low beam, so in high-beam mode the firmware can **swing the two mirrors apart** to widen the high beam with no extra parts, and narrow it again as speed rises: wide when slow, where the rider needs to see the sides; a tight pencil beam when fast, where reach matters.

**Rule (high-beam mode only):**

```c
// spread: outward yaw of each beam, degrees; both modules swing apart symmetrically
float spread = SPREAD_MAX * clamp((V_NARROW - speed_kmh) / (V_NARROW - V_WIDE), 0, 1);
spread = rate_limit(spread, 10.0f, dt);              // degrees per second, so the beam never jumps
yaw_beam_left  = clamp(turn_yaw_left  + spread, 0, YAW_OUT);   // turn yaw: only the turn-side beam (design §5)
yaw_beam_right = clamp(turn_yaw_right - spread, -YAW_OUT, 0);
```

| Setting | Proposed | Notes |
|---|---|---|
| `SPREAD_MAX` | 5° per beam | High beam ~20° wide with a flat top at walking pace; settable from the calibration page (§11). More than about half a spot's width (6° or more) leaves a dark gap in the middle |
| `V_WIDE` | 15 km/h | At or below: full spread |
| `V_NARROW` | 40 km/h | At or above: both spots straight ahead, full reach |
| Rate limit | 10°/s | Spread changes slowly and smoothly |

- **Estimated effect** (two ~10° beams, design §3 figures): at full spread the high beam is ~20° wide with a flat top; the centre drops to about half the peak (~12,500 cd), so ANSI throw ~225 m instead of ~320 m (~110 m instead of ~160 m to 1 lux). At `V_NARROW` and above, unchanged.
- **Low beam:** because each low beam shares its mirror with a spot, the low beams spread by the same angle in high-beam mode (about like v3's 4° toe-out at 29 km/h). The cutoff's centre height is unchanged, but each low-beam cutoff rolls by its spread (up to 5°, outer end up; design §5, cutoff roll in turns). That's in high-beam mode, used without oncoming traffic; B-OPT-08 measures it.
- **Safety:** spreading only swings beams sideways, never up, so invariants 1–4 hold. In low-beam mode the spread is always 0. If the speed is unknown (see the speed source below), the spread holds at a middle value (2.5°) rather than guessing.

**Speed source: estimated from the IMU (owner's decision, 2026-11-21).** The head has no speed sensor, and v4's turn steering needs speed too. Of the options (the wheel's speed over BLE, an IMU estimate, a GPS module), the owner chose the IMU estimate: no pairing with each wheel brand, no extra part or weight.

```c
// speed estimate, m/s: integrate the longitudinal acceleration, reset when still, correct in steady turns
speed += a_long * dt;                                        // a_long from §2
if (still_for(0.5f)) { speed = 0; last_fix = now; }          // zero-velocity update (the auto-off "still" test, §4)
if (fabsf(yaw_rate) > 0.15f && fabsf(lean) > 5 && sign(lean) == sign(yaw_rate)) {
    float v_turn = G * tanf(fabsf(lean)) / fabsf(yaw_rate);  // balance in a steady turn: tan(lean) = v·ω / g
    speed += (v_turn - speed) * dt / 1.0f;  last_fix = now;  // blend toward it over ~1 s
}
speed = clamp(speed, 0, 70 / 3.6f);
bool speed_ok = (now - last_fix) < 60.0f;                    // otherwise: unknown, spread holds at 2.5°
```

- **Why it can work:** drift builds only between corrections. A 0.02 m/s² bias in `a_long` adds ~1.2 m/s (~4 km/h) per minute; every stop resets the estimate, and every steady turn pulls it back to the balance speed.
- **Where it's weak:** long straights with no stops or turns. After 60 s without a correction the estimate counts as unknown, and the spread holds at 2.5°. The high-beam width only needs speed to within a few km/h.
- **Turn steering:** in a turn the balance speed is available directly, so the yaw rule doesn't depend on the integrated estimate.
- **Speed tests:**
  - U-SPD-01: integrating a known acceleration profile gives the right speed.
  - U-SPD-02: the estimate resets to 0 when the wheel is still for 0.5 s.
  - U-SPD-03: in a steady turn it converges to g·tan(lean) ÷ yaw rate within about 1 s.
  - U-SPD-04: after 60 s without a correction it reports unknown.
  - R-SPD-01: on a 10-minute mixed ride, the estimate stays within ±5 km/h of the wheel's own speed (from its app) whenever it reports a value.

**Tests if adopted:**
- U-HB-01: the spread follows the table: `SPREAD_MAX` at ≤ `V_WIDE`, 0 at ≥ `V_NARROW`, linear between, rate-limited to 10°/s.
- U-HB-02: the spread is 0 in low-beam mode, and combines with the turn yaw within the yaw limits.
- U-HB-03: with no valid speed, the spread holds at 2.5°.
- B-OPT-09: measured high-beam width and centre intensity at 0°, 2.5° and 5° of spread.
- R-HB-01: on a dark road at 15, 25 and 40 km/h, the rider prefers the spread to a fixed narrow high beam.

