# Firmware Specification

- **Target:** Seeed XIAO ESP32-S3.
- **Framework:** Arduino-ESP32 core 3.x under PlatformIO, through the pinned pioarduino platform (design §7).
- **BLE:** NimBLE-Arduino, acting as an HID host.
- **Pin map:** see [`design.md` §7](design.md#7-electronics).

## 1. Safety invariants (always true)

1. The beam is **never switched fully off by the remote or by heat while the wheel is moving** (`moving`, §13; unknown counts as moving). While moving, neither lowers it below `B_MOVE_MIN` (§13). The one exception is trolley mode (§4), guarded by a cross-check on the accelerometer's own pitch (owner, 2026-12-07).
2. An obstacle detected by the lidar can **never raise** the beam.
3. Losing a sensor or the remote falls back to a safe state:
   - lidar → IMU only
   - IMU → fixed mirror at the calibrated aim, reduced brightness
   - remote → keep the current mode
4. All brightness changes are rate-limited, so there are no visible steps or flicker. Exception (owner, 2026-12-07): the off transitions of trolley mode and crash are immediate (§4, LED output in off and sleep).
5. If the MCU dies, the BuckBlock DIM inputs float and the light runs at full current, folding back smoothly above about 68 °C to a fixed floor, never off (hardware failsafe).
   - Wording approved by the owner on 2026-12-07 (design §7 "LED failsafe and DIM states": an analog thermal foldback, provisional until the phase 3 bench measurements).
   - "Never off" holds for every single fault but one, a short across the floor's reference, which the owner accepted for the bench phase (2026-12-07); the custom PCB adds a second, independent floor (design §7, failure modes; §10).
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

float err    = pitch - (follow_road ? road : clamp(isfinite(level_offset) ? level_offset : 0.0f, -LEVEL_OFFSET_MAX, LEVEL_OFFSET_MAX));
float aim    = clamp(isfinite(aim_deg) ? aim_deg : -1.2f, AIM_MIN, AIM_MAX);   // up positive; always below the reference
float mirror = clamp(-err / 2 + aim / 2, -7.5f, 7.5f);        // mirror doubles the angle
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
- **Calibrated aim, `aim_deg` (2026-12-07):** the low-beam cutoff's elevation above the reference the mirror holds, in degrees, **up positive**, like pitch: −1.2 puts the cutoff 1.2° below it. The reference is the road with `follow_road` on, level plus `level_offset` with it off, and the trimmed zero (step A, §3) while the IMU is lost, where the mirror runs with no pitch error. It is the value calibration step D stores (§3), the page's aim slider writes (§11) and the IMU-lost fallback holds (invariant 3).
  - **Range (owner, 2026-12-07; `AIM_MIN` provisional, `AIM_MAX` fixed; §13):** `AIM_MIN`…`AIM_MAX`, with `AIM_MIN` = −4° (a cutoff from 0.8 m meets the road about 11 m ahead; at −4° the aim uses 2° of the mirror's ±7.5°, leaving 11° of nose-up pitch correction and 19° nose-down) and `AIM_MAX` = −0.5°. With step A trimming the cutoff itself to lamp height, the calibrated aim always keeps the cutoff at least 0.5° below the reference, a margin for trim error, servo backlash and mirror flutter. `AIM_MAX` is a ceiling in the code as well: no parameter set can lift the aim above it.
  - **Where it is clamped:** in the mirror command, every time it is used, whatever set it (NVS, the page, the remote or the bench default); a non-finite value uses the default, −1.2. The bounds and the default are compile-time constants, checked at build time to be finite and in order, with the bench default inside the range; in the clamp, a non-finite bound falls back to the ceiling, and whatever the bounds, the aim never rises above `AIM_MAX`. The aim is also clamped when loaded from NVS and when written by the page or by the remote in aim mode (U-CFG-01), so telemetry and the page show the value in use, and aim mode stops at the limits instead of counting clicks past them. (The firmware has no NVS, page or remote yet; the clamp at use is implemented.)
  - **The one exception is trim mode** (step A, owner, 2026-12-07): it holds the mirror at the trim with no pitch correction and an aim of 0, so the cutoff sits at the reference. It is allowed only while the wheel is still and ends, back to the clamped calibrated aim, as soon as it moves (§13), from the remote or from the page's trim slider alike; `trim` writes are refused outside trim mode. Until step B has learned the gyro bias, "still" here uses only signals that don't depend on the bias (`gyro_spread`, `acc_rms` and kicks about the gyro's 1 s mean, §13), so an uncalibrated gyro offset can't lock the builder out of step A.
  - **Not covered by this clamp:** `level_offset` (with `follow_road` off) and the road estimate move the reference itself. `level_offset` has its own bound, ±2° (provisional), applied the same way: at use (a non-finite value counts as 0), on load, on write and on its refinement (§3). With `follow_road` off, the cutoff then sits at `level_offset + aim` above the IMU's level, so up to 0.8° above it at the default aim and 1.5° at worst (aim −0.5°, offset +2°), if `level_offset` corrects a level calibration (step B) that sits that far off. The ±2° bound is provisional (owner, 2026-12-07; §13): R-AIM-03 logs how far `level_offset` drifts. Tests: U-MIR-04, U-MIR-05, U-CFG-01, R-AIM-03.
- **Road reference:** `follow_road` (on by default) aims the beam at the road. When off, the reference is gravity level plus `level_offset`, and the cutoff sits at that plus the aim.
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
  - **Non-finite values (#80):** a non-finite pitch error counts as 0 in the mirror command, so the mirror holds the clamped aim, as when the IMU is lost. A non-finite pulse width gives the duty of the centre pulse (1500 µs by default), never an arbitrary duty. Tests: U-MIR-02, U-SRV-02.

## 3. Calibration (saved in NVS)

| Step | When | Procedure | Stored |
|---|---|---|---|
| A. Mirror trim | Once, at home | Aim at a wall, the wheel upright with the pedals level. Trim mode starts only while the wheel is still and ends as soon as it moves (§13; before step B, judged without the gyro bias); in it the mirror holds the trim with no pitch correction and an aim of 0, the one exception to the aim clamp (§2, U-CAL-05 to U-CAL-07); remote clicks move the low beam's cutoff line to lamp height | `trim` (servo µs) |
| B. Level | After mounting | Hold the wheel upright with the **pedals level** (phone level app), hold the button 3 s, keep still 2 s (its own stillness test, §13) | gravity vector in IMU axes; lidar height `h` (if fitted) |
| C. Pitch axis | Right after B | LED blinks: rock the wheel forward and back 3 times by the handle | pitch axis = main axis of the gyro motion |
| D. Aim | At a wall 10 m away, or on the first night ride | Aim mode: remote moves the low-beam cutoff line to about 20 cm below the lamp's height on the wall (about 1.2° down, so it meets the road about 38 m ahead with the head at 0.8 m) | `aim_deg`, up positive: about −1.2 (§2), clamped to −4…−0.5°. If the cutoff can't be reached within that range, redo step A |

- After calibration, pitch is measured as rotation about the learned axis, relative to the learned gravity vector. The head only needs to face forward within about 10°.
- **Optional:** slowly refine `level_offset` from the average steady pitch while cruising on flat road, within ±2° (§2).

## 4. Auto-off state machine

| Condition | Detection | Action |
|---|---|---|
| Picked up / trolley mode | `|pitch − level| > 35°` for > 0.3 s, and the accelerometer's own pitch also more than 35° from level with `|acc|` within 0.1 g of 1 g (cross-check, §13), both on every fresh sample of the 0.3 s and with the IMU not lost (§2) | Beam off at once, mirror parked. Back on, ramped, when level for 1 s, or when the IMU is lost: then invariant 3's state (calibrated aim, reduced brightness). The one exception to invariant 1 (owner, 2026-12-07) |
| Crash / wheel on its side | Impact > 4 g **or** roll > 60°, then `still` (§13) | Off; button press to restore |
| Parked, tilted | Only once calibration steps B and C have been done, so level and the pitch axis are known (owner, 2026-12-07). `still` (§13), and the accelerometer's pitch more than `PARK_TILT` (10°) from level, forward or back, with `|acc|` within 0.1 g of 1 g and the IMU not lost, continuously for `T_PARK_TILT` (5 s). A ridden or held wheel balances its pedals level, so a still wheel resting at a tilt (on its stand, against a wall or a leg) has no rider (owner, 2026-12-07) | Beam and cornering lights fade off at the rate limit (invariant 4; not an exempt transition, owner 2026-12-07), then the mirror parks. If `moving` returns during the fade, the fade stops at once and the brightness holds; once `moving` has held for `T_RETURN` it returns, ramped, to the mode it had before the fade, as for a light switched off (§13, decision 3), not just to `B_MOVE_MIN`. If the wheel goes `still` again first: tilted, the brightness holds and the fade resumes only after a fresh `T_PARK_TILT`; not tilted (under `PARK_TILT` less its hysteresis), the light returns, ramped, to the mode it had before the fade (owner, 2026-12-07). After a completed fade, the same two ways back: `moving` held for `T_RETURN`, or the wheel set `still` and not tilted, each brings the light back on, ramped, in the previous mode (owner, 2026-12-07). Doesn't apply after a crash: the crash row takes precedence (crash handling is tracked in #61). `PARK_TILT` and `T_PARK_TILT` are provisional until R-MOV-01 and B-MOV-01 |
| Parked, level | `still` (§13) for 2 min (a ridden EUC always wobbles a little) | Dim to 20% |
| Parked for longer | `still` for 10 min, level or tilted | Sleep: IMU wake-on-motion on INT1, ESP32 light sleep. The bank may cut power, which is fine |
| Moving again | `moving` (§13); from sleep, the IMU interrupt wakes it first | Restore the last mode |

All transitions have hysteresis.

**LED output in off and sleep (proposal, 2026-12-06; design §7, LED failsafe and DIM states).** "Off" must not depend on a peripheral that stops or a pin that may float, because a floating DIM pin means 2.1 A.
- **Two output kinds.** The LED module's pure logic emits, per channel, either a level (LEDC PWM at about 20 kHz) or **held off**. Every off state uses held off: trolley mode, crash, parked tilted (once its fade has finished), sleep, remote off while stationary, off after an upload. Off is never an LEDC duty.
- **Held off, on the pin:** detach the LEDC from the DIM pin and drive it as a plain GPIO output, high, which turns the 2N3904 fully on and pulls DIM down, then latch it with `gpio_hold_en()` (and `gpio_sleep_sel_dis()`). Every held-off state is latched, not only sleep: GPIO7 and GPIO8 are RTC pads whose hold survives software, panic and watchdog resets, so off stays off through them. Leaving held off: `gpio_hold_dis()` first, then attach as below. The DIM level held off gives depends on the stage topology (design §7, the DIM stage); B-DRV-02 checks it gives zero output.
- **Boot (proposal; its crash-loop scope and the exit after an upload decided by the owner, 2026-12-07).** DIM floats from a reset until `setup()` runs, so a boot after power-on, chip enable or a reset from a lit state starts at full; after a reset from a held-off state the latched pads keep the light off (except in the crash-loop case below). The proposal keeps the beam lit through a reset while riding and keeps it off when the head was off or asleep:
  - **First, in a constructor function** (owner, 2026-12-07): before `setup()`, a C++ constructor in the firmware (`__attribute__((constructor))`) reads the ROM's reset reason (`esp_rom_get_reset_reason(0)`) and a last-state word kept in RTC memory as `RTC_NOINIT_ATTR` (`RTC_DATA_ATTR` is re-initialised on every boot that isn't a deep-sleep wake), with a magic value and a CRC. The word records lit, "leaving off", or which off state (trolley, crash, parked tilted, remote off, asleep, off after an upload; parked tilted is written once its fade has finished, before the hold) with the lit mode before it (beam and level, for the return, §13), and a count of consecutive resets from an off state, cleared as the crash-loop rule below says. After a power-on reason (on the S3 the chip-enable pin also reports power-on) the word is ignored, even if it still validates (RTC memory often survives a short dropout or a RESET press), so the behaviour is deterministic. The constructor then, in this order (owner, 2026-12-07):
      1. a power-on, USB serial or USB JTAG reason zeroes the count; a USB serial or USB JTAG reason also sets the word to "off after an upload" here, so a hang before `setup()` after an upload doesn't boot from the old word;
      2. otherwise an invalid word counts as lit (count zeroed), and a lit or "leaving off" word zeroes the count;
      3. otherwise a word saying a covered state (crash-loop rule below) adds one to the count, saturating at 3; a crash or off-after-an-upload word leaves it as it is;
      4. it stores the word with its new CRC;
      5. only if the count is 3 **and** the word says a covered state, it releases both DIM pins: each set as an output driven low (`gpio_set_direction()`, `gpio_set_level()`), then its hold cleared (`gpio_hold_dis()`), so the 2N3904s are off and DIM is at its open level (full, bounded by design §7). A crash or upload word never releases, whatever its count.
      It touches nothing else: no other peripheral, no flash, no allocation, no logging. `setup()` then decides the branch from the stored word and reason.
    - **Why the ROM reason:** `esp_reset_reason()` is filled in by one of ESP-IDF's own constructors, and on the pinned core constructor order isn't guaranteed (checked on Arduino-ESP32 3.3.12 / ESP-IDF 5.5, 2026-12-07: the linker script places priority constructors among the others in link order, ignoring the priority, and the startup code runs the list from the end). The ROM reason is valid from the first instruction. It distinguishes power-on, USB (serial or JTAG) and the software and watchdog resets, which is all the boot rule needs. A brown-out reads as a software reset on the pinned core (its brown-out interrupt restarts the chip in software), so it follows the word like any other reset.
    - **What runs before it (outside the rule's scope, recorded in B-WDT-01):** the ROM and second-stage bootloaders; the CPU start-up (caches, PSRAM, heap); ESP-IDF's core init functions; and the global constructors that run before the firmware's own, which on the pinned core are every library's and the Arduino core's linked after it, in practice most of them (for example the core's `Esp`, `HWCDC`, `HardwareSerial` and `WString`, ESP-IDF's system and clock constructors, the C++ runtime's). **After it:** constructors linked before it, ESP-IDF's secondary init, `app_main()` and `initArduino()` (with `nvs_flash_init()` and the USB CDC start), and `setup()`. The rule covers a hang there that ends in a reset. Before `setup()` sets up the firmware's own watchdog (below), which watchdog resets a spinning hang, and after how long, depends on the core's defaults and is recorded in B-WDT-01 (the default task watchdog's idle-task check covers CPU0 only, and only once the scheduler runs); after it, within 1 s. A blocked (not spinning) wait before `setup()` reaches the watchdog step, in `initArduino()` or ESP-IDF's secondary init, ends in no reset and is outside the rule's scope, recorded in B-WDT-01. A core or library update can change this order: B-WDT-01 records it from the link map.
  - **Hold off** when the word is valid and says an off state, or the reason is USB or JTAG (an upload or a debugger; the constructor has already written "off after an upload"): drive both DIM pins high, then `gpio_hold_dis()`, then held off as above. The state machine starts in the stored off state: crash still needs a button press; trolley is re-evaluated from the sensors (its own rule); remote off and parked tilted stay off until §13's reset gate returns them, or parked tilted's own rule does (set down not tilted while `still`, §4 table) (after a reset into an off state) or the rider switches it on; asleep resumes awake but still held off (not the lit 20% parked state), and decides from the IMU, since the motion interrupt that woke it may already be spent: the reset gate returns it if the wheel isn't quiet (§13), and `still` held for 10 s re-enters sleep (owner, 2026-12-07); off after an upload waits for a button press (owner's decision, 2026-12-07: safe on the bench; if the head is ever updated in place, for example through a sealed USB-C port, the rider must press the button before riding, since riding off without a press leaves the beam dark).
  - **Crash loop from off (scope decided by the owner, 2026-12-07).** A fault on the path out of off (the watchdog firing on wake, say) would reboot into the stored off state again and again, dark while the rider may already be moving. After 3 consecutive resets from an off state without the count being cleared (below), the boot takes the branch below instead (full, bounded by design §7). It covers trolley, parked tilted, remote off and asleep, but **not crash or off after an upload** (owner, 2026-12-07), which already wait for a button press: otherwise three resets from crash-off would light the head at full with the wheel on its side, and a bench build crash-looping after an upload would go to 2.1 A. While the count is at 3, the stored state is kept but nothing holds the output off, trolley included: it starts at full and ramps to the stored mode (beam and level, from the word; the low beam at its normal level if that isn't valid). It returns to the stored off state only once `still` is reached (§13; owner, 2026-12-07): a parked head about 7–8 s after boot, a trolleyed wheel only once it is set down still; a ridden one stays lit, and the stored off state ends by its own rule (§13's reset gate for remote off, parked tilted and asleep; for trolley, level for 1 s; for parked tilted, also set down not tilted while `still`), so the beam never goes off while `moving` (invariant 1, U-SAFE-01). A wheel in a long trolley session is never `still` and never lit, so three unrelated resets in it light the head at full on the third, bounded by design §7: noted and accepted (owner, 2026-12-07).
    - **What adds to the count:** a reset whose word says trolley, parked tilted, remote off or asleep (the covered states). The count saturates at 3: it never wraps back to a value that would hold off again. A reset from crash-off or off after an upload leaves it unchanged (those wait for a button press). A word saying lit or "leaving off", or a USB, JTAG or power-on reason, zeroes it.
    - **The word during a crash-loop boot** (count at 3): it keeps the stored off state, the mode and the count; the "leaving off" and "lit" writes are not made while the head is lit only because of the count. It changes when `still` is reached (count cleared, the word unchanged otherwise, held off again by the normal off transition; for parked tilted the tilt is checked first: still tilted, the head fades back off at the rate limit, since parked tilted's off isn't an exempt transition; not tilted, the state ends as its own rule says, with "leaving off" and "lit"), or when the stored off state ends by its own rule or the rider switches on (then "leaving off" and "lit" as in the write order below, which zero the count).
    - **Clearing the count (owner, 2026-12-07):** not by time. It clears only once `still` has been reached since that boot (at least `T_HOLD` + `T_STILL`, 7 s, well above the 1 s watchdog timeout), and a "lit" or "leaving off" word (the light coming back on, written as the write order below says; "leaving off" counts because a failed LEDC self-check releases the pins without ever writing "lit"), a USB, JTAG or power-on reason zeroes it. So a fault that recurs before the head is still or lit again keeps counting, whenever it comes, and the third such boot is lit.
    - **Worst-case dark time from a repeating fault while ridden:** about 36 s, under 40 s with the boot times: up to `T_RETURN` (3 s) dark before the first reset, two boots each dark for at most `T_RESET_MAX` (§13, 15 s), and up to the 1 s watchdog timeout before each of the three resets that bring the count to 3; from the third boot the light stays lit until the wheel is still.
    - **Parked, a fault that recurs before `still` (accepted by the owner, 2026-12-07):** the count never clears, so from the third boot on the head lights at full at every boot, ramping to the stored mode, until the fault stops or the supply is switched off. Design §7's heat limit bounds it (LED failsafe and DIM states: in any state where the firmware isn't in control, the heatsinks peak at or below 90 °C and settle at or below 83 °C).
  - **Otherwise** (power-on and chip enable with any word; any other reason with a lit or invalid word, including reasons not listed; and the crash-loop case above, where it applies): drive both DIM pins low (transistors off, DIM at its open level, full), then `gpio_hold_dis()`. The loop then ramps from full to the level it commands. The beam is never dark after such a reset; it is at full, bounded by the design §7 protection, until the loop runs.
  - **Write order:** the word says the off state before the off transition and before `gpio_hold_en()`. Leaving off, it says "leaving off" before `gpio_hold_dis()` (treated as lit at boot, so a reset in between doesn't need a second button press), and "lit" once the LEDC is attached. **From one off state to another** (parked tilted or remote off to asleep, to crash or to trolley, and the reverse ways §4 allows): the word is rewritten to the new off state before the transition, with the stored lit mode carried over and the count unchanged, and the pins stay held throughout.
  - **What it changes:** the power-on flash (design §10, B-DRV-04) becomes "starts at full, then ramps to the commanded level". A supply dropout while riding reads as power-on, so it too comes back at full rather than dark. The alternative, holding off at every boot, gives a flash, then a dark beam until the loop runs, and makes a crash loop strobe.
- **Switching to a level:** the DIM pins use a reserved LEDC timer and channels: `LEDC_TIMER_3` and the two highest channels, 20 kHz at 10-bit resolution. Order at boot: set the LEDC clock source first (`ledcSetClockSource(LEDC_USE_XTAL_CLK)`, 40 MHz, the pinned core's default on the S3; all LEDC timers share one source), then configure the DIM timer and channels with the IDF `ledc_timer_config` and `ledc_channel_config` (same clock source, `flags.output_invert` set, the duty preset for the wanted level), then the Arduino attaches. Duty 0 means the pin is high and the light off. On the pinned core (Arduino-ESP32 3.3.12), `ledcAttach()` takes the lowest free channel and a timer of its own choosing and can't see IDF-configured ones, so the Arduino users (four servos at 50 Hz and the ring LED) are limited to at most 3 distinct frequency and resolution pairs and at most six channels, and `analogWrite()` and `tone()` aren't used. After every attach at boot the firmware reads back the DIM timer's frequency with `ledc_get_freq()`. If the check fails it doesn't drive DIM: it releases both pins low (full, bounded by design §7) and reports on the ring LED and in telemetry, unless the stored state was an off state, when it holds off, except in the crash-loop case (count at 3), where it keeps both pins released low (full, without a ramp, bounded by design §7) until `still`, then holds off as usual (owner, 2026-12-07); leaving that off state (the wheel moving, a button press) then releases both pins low (full, bounded) instead of attaching, so a failed check never leaves the head dark. Entering held off still works after a failed check (it is a static GPIO level and doesn't use the LEDC), so trolley, crash, sleep and remote off behave as usual. `firmware/src/servo_out.cpp` changes with the DIM code. **Leaving a level:** `gpio_set_level()` high, route the pin back to plain GPIO output, then `ledc_stop()`.
- **Entering sleep:** held off on both DIM pins (latched, as above), then light sleep. The sleep request is only issued after the hold is in place; the pure logic orders it and the hardware layer follows. **On wake:** the state machine leaves sleep, `gpio_hold_dis()`, the LEDC is attached as above, and the level ramps up (invariant 4).
- **Only light sleep.** If deep sleep is ever used, the per-pin `gpio_hold_en()` is what holds these RTC pads through it; check it on the bench before relying on it.
- **Watchdog:** Arduino-ESP32 3.x starts the task watchdog at 5 s (panic on, in the pinned core's build) and doesn't subscribe the loop task. The firmware calls `esp_task_wdt_reconfigure()` with a timeout of at most 1 s (the loop runs at 200 Hz) and panic on, then `esp_task_wdt_add()` for the control loop task, as the first step of `setup()` after the boot branch has driven the DIM pins (owner, 2026-12-07); the control loop runs in `loop()`, in the same Arduino task as `setup()`, so `esp_task_wdt_add(NULL)` there subscribes it, so a hang anywhere later in `setup()` resets within 1 s (longer setup steps feed it); the panic action is print and reboot, never halt (with a debugger attached it halts, so bench runs of B-WDT-01 are without one). A hang with interrupts masked is caught by the interrupt watchdog instead. A hang then resets the chip instead of freezing the LEDC at its last level (which could be boost). Not covered: a loop that keeps feeding the watchdog while its output is wrong. Bench test B-WDT-01; B-SLP-01 checks it doesn't fire on wake from a long light sleep.
- **Off at once:** trolley and crash off are immediate (above, unchanged). They are exempt from invariant 4's rate limit (owner's decision, 2026-12-07); every other brightness change, including leaving off, is rate-limited.
- **Before coding:** B-DRV-01 (stage topology) and B-DRV-02 (held off gives zero output) must pass before the auto-off and sleep logic is coded (build plan phase 5). If B-DRV-02 fails, "off" needs a design change first.

## 5. Thermal derating

Inputs:
- the heatsink NTC (D1)
- the IMU's on-chip temperature sensor (internal temperature)

| Heatsink | Action |
|---|---|
| < 60 °C | Full power |
| 60–68 °C | Spot dims first, then flood, linearly down to 40% (to 80 °C until 2026-12-06) |
| 68–80 °C | Hold at 40% |
| > 80 °C | Flood only at 25%, ring LED amber pattern |
| > 90 °C or NTC open/short | 10% failsafe |
| Internal > 65 °C | Cap total power |

The first ramp was steepened on 2026-12-06 to reach 40% by 68 °C, where the hardware foldback starts with the 68–80 °C band (design §7, LED failsafe and DIM states; band chosen by the owner on 2026-12-07). With working firmware the heatsinks rarely reach the band; the 80 °C and 90 °C rows stay as a backstop. Inside the foldback band the hardware can take a channel below the firmware's 40% hold, reaching its floor, below the 25% row, by the top of the band; never off.

- Ramp at most 2% per second, with 5 °C hysteresis.
- Minimum brightness while moving: never below `B_MOVE_MIN` while `moving` (§13, invariant 1).
- Boost mode (2.1 A) is allowed only below 60 °C and for at most 60 s at a time.

## 6. Input-voltage handling

| Input voltage | Action |
|---|---|
| ≥ 13 V | Normal |
| 10–13 V (bank fell back to 12 V or 9 V) | Cap brightness; warn with the ring LED |
| < 10 V | Flood only at 30%, warn |

- While `moving`, no step lowers brightness below `B_MOVE_MIN` (§13); the lowest step, the flood (low beam) at 30%, is above it. This is a §13 design rule, not part of invariant 1 (owner, 2026-12-07).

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
| Hold 3 s | On: always. Off: **stationary only** (`still`, §13); once the wheel has been `moving` for `T_RETURN`, the light comes back on, ramped (§13); after a reset into an off state, §13's reset gate applies instead |
| Triple-click then hold 2 s, **stationary only** (`still`, or step B's test until step B is done; §13) | Start the Wi-Fi calibration page (§11) |
| Combos (TBD) | Enter trim mode (A, **stationary only**, judged by trim mode's own still/moving test, bias-independent before step B; it ends when that test says moving; §3, §13) / aim mode (D), boost |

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
- **On:** while moving (`moving`, §13), when |lean| > 8° **or** |yaw rate| > 20°/s for 150 ms.
- **Off:** when |lean| < 5° **and** |yaw rate| < 12°/s for 400 ms, when `still` (§13) or parked, or on any sensor fault.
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
- **Starting it:** on the head button, triple-click then hold 2 s, **stationary only** (`still`, or step B's test until step B is done; §13); or a remote combo (TBD, §7). A plain hold is avoided because hold 3 s is already on/off. The head starts a hotspot named `EUC-Light-` plus a random 4-character suffix, with a random WPA2 password generated on first boot and shown in the serial log and on a printed label. No personal data.
- **It stops** after 10 min idle, or when the wheel moves (sustained motion for 3 s, or 10 s during a guided step; §13). The hotspot is never on while riding.
- **The page,** served from the ESP32's flash:
  - live pitch and roll
  - guided calibration steps A–D with a mirror-trim slider and an aim slider; step A on the page is trim mode under its own still rule (§2, §13), so the aim returns to the clamped value as soon as the wheel moves, even while the hotspot stays up; the trim slider's writes are refused outside trim mode
  - settings: modes, brightness levels, cornering thresholds or, for v4, yaw limits
  - ride-log download as CSV
  - over-the-air updates possibly later
- **Fallback:** if the phone or the page fails, every step in §3 still works with the button and the remote, exactly as before.
- **Safety:** the firmware validates every setting and clamps it to safe ranges. No setting can break a safety invariant (§1); for example, the minimum brightness while moving has a floor (`B_MOVE_MIN`, §13), and the aim (`aim_deg`, §2) stays below the reference.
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
// speed estimate, m/s: integrate the longitudinal acceleration, reset when quiet (§13), correct in steady turns
speed += a_long * dt;                                        // a_long from §2
float t_reset = (speed > 10 / 3.6f || slow_reset) ? 3.0f : 0.5f; // longer if it still reads fast, trusted or not, or after boot, wake or an IMU return (§13)
if (quiet_time >= t_reset) { speed = 0; last_fix = now; have_fix = true; slow_reset = false; }  // zero-velocity update (`quiet_time`, §13)
if (fabsf(yaw_rate) > 0.15f && fabsf(lean) > 5 && sign(lean) == sign(yaw_rate)) {
    float v_turn = G * tanf(fabsf(lean)) / fabsf(yaw_rate);  // balance in a steady turn: tan(lean) = v·ω / g
    speed += (v_turn - speed) * dt / 1.0f;  last_fix = now;  have_fix = true;  // blend toward it over ~1 s
}
speed = clamp(speed, 0, 70 / 3.6f);
bool speed_ok = have_fix && (now - last_fix) < 60.0f;       // false at boot; otherwise unknown, spread holds at 2.5°
```

- **Why it can work:** drift builds only between corrections. A 0.02 m/s² bias in `a_long` adds ~1.2 m/s (~4 km/h) per minute; every stop resets the estimate, and every steady turn pulls it back to the balance speed.
- **Where it's weak:** long straights with no stops or turns. After 60 s without a correction the estimate counts as unknown, and the spread holds at 2.5°. The high-beam width only needs speed to within a few km/h.
- **Turn steering:** in a turn the balance speed is available directly, so the yaw rule doesn't depend on the integrated estimate.
- **Speed tests:**
  - U-SPD-01: integrating a known acceleration profile gives the right speed.
  - U-SPD-02: the estimate resets to 0 after 0.5 s of `quiet` (§13), or 3 s while it reads above 10 km/h or `slow_reset` is set.
  - U-SPD-03: in a steady turn it converges to g·tan(lean) ÷ yaw rate within about 1 s.
  - U-SPD-04: after 60 s without a correction it reports unknown.
  - R-SPD-01: on a 10-minute mixed ride, the estimate stays within ±5 km/h of the wheel's own speed (from its app) whenever it reports a value.

**Tests if adopted:**
- U-HB-01: the spread follows the table: `SPREAD_MAX` at ≤ `V_WIDE`, 0 at ≥ `V_NARROW`, linear between, rate-limited to 10°/s.
- U-HB-02: the spread is 0 in low-beam mode, and combines with the turn yaw within the yaw limits.
- U-HB-03: with no valid speed, the spread holds at 2.5°.
- B-OPT-09: measured high-beam width and centre intensity at 0°, 2.5° and 5° of spread.
- R-HB-01: on a dark road at 15, 25 and 40 km/h, the rider prefers the spread to a fixed narrow high beam.


## 13. Moving or still (2026-12-06; owner's decisions 2026-12-07, thresholds provisional)

Invariant 1, the stationary-only holds (§7), the brightness floor (§5, §6, §11), the calibration hotspot (§11) and the parked states (§4) all ask one question: is the wheel moving? They all use the one predicate defined here, `moving`. Four places add a test of their own, each stated below: calibration step B, the page gesture before step B has been done, the hotspot's stop rule, and trim mode (step A), which uses its own copy of the rule.

**The default is moving.** `still` must be earned from the sensors; anything unknown counts as moving: the first 5 s after boot, wake or the IMU's return (`T_HOLD`), the IMU lost (§2, which counts a run of identical samples as lost), or the speed estimate unknown (§12). A wrong "moving" only means the rider can't switch the light off or start the calibration page until the wheel settles. A wrong "still" could let the remote or heat put the light out at speed.

**What it can and can't see.** An IMU measures rotation and acceleration, not speed, so a perfectly smooth ride at constant speed would look like rest. The predicate relies on a ridden EUC never being smooth: the wheel balances continuously and the road shakes the head. That has to be shown with ride logs (R-MOV-01) before the thresholds are fixed. Two things limit the harm if it's ever wrong: `still` must hold for seconds before anything uses it, and everything `still` allows is either a deliberate multi-second gesture (§7), a dim to 20% after 2 min, or sleep after 10 min.

**Inputs** (all passed in with `now`; the module reads no hardware):
- each new raw IMU sample, flagged when it is a reused one (§2 reuses the last sample after a failed read);
- the gyro bias, in °/s (below);
- the IMU-lost flag (§2) and the speed estimate's `speed_ok` and `speed` (§12).

Pitch is not an input: a wheel parked against a wall at 20° is still (once calibrated, §4 then decides it is parked and tilted, and fades the light off), and a wheel being pushed is caught by its motion. Trolley mode and picking up are handled by §4 (the exception to invariant 1, decision 1 below).

**Dead data counts as lost.** A sensor that keeps answering with the same numbers would look perfectly quiet. §2 already treats a run of identical samples as failed reads and trips the IMU-lost flag after 5 failed reads in a row, so §13 needs no frozen test of its own; it uses §2's lost flag. Reused samples (§2 reuses the last good sample after a failed read) are not fed into the RMS signals, `gyro_spread` or its 1 s mean, or step B's spread, and `quiet` is false while the IMU is lost, so dead data can't reset the speed. The IMU returns when §2's lost flag clears (after its steady recovery run). Then the filters and `T_HOLD` (`since_start`, the time since boot, wake or that return) restart as at boot. The speed estimate is not zeroed: it keeps its last value with `speed_ok` false, and `slow_reset` is set, so the next reset needs 3 s of quiet whatever the estimate reads (§12), and a glitch at speed can't shortcut it.

**Signals:**
- `gyro_rms`: square root of an exponential mean of `|gyro − bias|²`, time constant `TAU_RMS`. All three axes, so the side-to-side wobble of a rider balancing in place counts as well as pitch. It is not taken about a running mean, because a steady turn at constant yaw rate would then read quiet.
- `acc_rms`: the same over `|acc − acc_slow|²`, where `acc_slow` is the accelerometer vector averaged with a 2 s time constant. This removes gravity in any orientation, so a wheel parked at an angle reads quiet.
- `gyro_kick` = `|gyro − bias|` and `acc_kick` = `| |acc| − 1 g |`, per sample.
- All filters are set as time constants, not per-step gains, so they behave the same at any loop rate (as `TAU_ACC`, §2). At boot, on wake and when the IMU returns, `acc_slow` starts at the first sample and both RMS signals start at twice the move thresholds, so they must decay before anything reads quiet.

**Gyro bias.** It comes from calibration step B (§3), which uses its own test: the gyro's spread about its own mean over the 2 s (each axis's standard deviation below 0.5 °/s, the accelerometer's below 0.01 g), with the IMU not lost, and reused samples left out. That test doesn't depend on the bias, so a large uncalibrated offset can't block the calibration that removes it. Before step B the bias is zero; a large offset then only keeps the wheel `moving`. While parked (`still` for over 2 min), the bias may follow the gyro's mean with a 60 s time constant, to track temperature drift. It stays within ±5 °/s of step B's value and is kept in RAM only; NVS keeps step B's value.

**Rule**, evaluated once per loop step, in this order: §13 signals, then §12's speed update, then §13's state.

```c
bool quiet = gyro_rms < G_QUIET && acc_rms < A_QUIET && !kick      // kick: gyro_kick > G_KICK || acc_kick > A_KICK,
           && !imu_lost;                                         //   except while the head-button latch is set (below)
quiet_time = quiet ? quiet_time + dt : 0;            // raw: used by §12's speed reset
// §12 runs here: speed = 0 when quiet_time >= 0.5 s, or 3 s if speed > 10 km/h (known or not) or slow_reset
bool trust = !imu_lost && speed_ok && speed < V_STILL && since_start >= T_HOLD;
still_time = (quiet && trust) ? still_time + dt : 0; // gated: used only here
if (state == STILL && (kick || gyro_rms > G_MOVE || acc_rms > A_MOVE || !trust)) state = MOVING;
else if (state == MOVING && still_time >= T_STILL)                                state = STILL;
bool moving = (state != STILL);                      // boots and wakes in MOVING; speed = 0, speed_ok false, slow_reset set
```

| Setting | Provisional | Notes |
|---|---|---|
| `TAU_RMS` | 0.5 s | Long enough to smooth one wobble, short enough to react |
| `G_QUIET` / `G_MOVE` | 2 °/s / 4 °/s | Enter still below the first, leave above the second: a 2× band against chatter. **Ride data** |
| `A_QUIET` / `A_MOVE` | 0.02 g / 0.04 g | Same 2× band. **Ride data** |
| `G_KICK` / `A_KICK` | 15 °/s / 0.15 g | One sample above either leaves `still` within one loop step (5 ms) and restarts both timers. **Ride data** |
| `T_STILL` | 2 s | Quiet, with the speed trusted, this long before `still` |
| `V_STILL` | 2 km/h | The speed estimate must be known and below this |
| `T_HOLD` | 5 s | No `still` this soon after boot, wake or the IMU's return |
| `T_RESET_MAX` | 15 s | After a reset into remote off, parked tilted or asleep, the light comes back on this long after boot unless `still` has been reached (above) |
| `T_RETURN` | 3 s | `moving` this long before a light switched off or dimmed below `B_MOVE_MIN` comes back on (decision 3). Long enough that a short nudge of a parked wheel doesn't turn it on: one kick leaves `still`, and getting back takes at least `T_STILL` plus the filters' decay. **Ride data** (R-MOV-01, B-MOV-01) |
| `T_TRIM` | 0.5 s | After each accepted trim step, the kick and RMS-move terms of trim mode's own test are not applied for this long, so the servo's own movement doesn't end trim mode; never the global `moving`, and never `!trust` or a lost IMU. A step is refused while a window runs, while the test fails, or if its window would bring the windows' total above 1 s in any 3 s, so the kick and RMS-move terms run at least 2 s in any 3 s (`!trust` and a lost IMU are tested always) (owner, 2026-12-07). Provisional: **bench data** (B-MIR-06) |
| `AIM_MIN` (§2) | −4° | Lowest calibrated aim `aim_deg` (owner, 2026-12-07). Provisional: confirmed when step D's aim at the wall lands inside the range (B-OPT-07); U-MIR-04 checks the clamp |
| `AIM_MAX` (§2) | −0.5° | **Fixed, not provisional** (owner, 2026-12-07): the highest calibrated aim, a ceiling in the code; the cutoff stays at least 0.5° below the reference. U-MIR-04 |
| `LEVEL_OFFSET_MAX` (§2, §3) | ±2° | Bound on `level_offset` at use, load, write and refinement (owner, 2026-12-07). Provisional: **ride data** (R-AIM-03); U-MIR-05 checks the clamp |

- **Leaving still is immediate; entering it takes time.** Moving is the safe side, so there is no delay going back to it. From a stop, `still` comes about 2.5 s after the wheel goes quiet (0.5 s to the speed reset, then `T_STILL`; 2 s if the estimate is already trusted and reads below 2 km/h), and the quiet itself takes a few seconds after the last movement while the filters decay: expect about 5–8 s in all.
- **The speed estimate is a weak cross-check, not a second sensor.** Its zero comes from the same `quiet` signal, so on its own it proves nothing. What it adds: if the integrator still reads above 10 km/h when the IMU goes quiet, the reset needs 3 s of quiet instead of 0.5 s, whether or not the estimate is still trusted (`speed_ok` lapses after 60 s on a straight, which is just where a false quiet is most likely). So a short false quiet at speed neither zeroes the speed (which would also spread the high beam wide, §12) nor leads to `still`. A real stop brakes the estimate down first, so it resets quickly. After boot, wake or an IMU return, nothing is known about the speed, so `slow_reset` asks for 3 s of quiet for the first reset; `T_HOLD` already delays `still` that long. `slow_reset` clears only at a reset, so after riding off straight from boot the first stop also takes 3 s: slower, on the safe side.
- **In the hysteresis band** (between the quiet and move thresholds) nothing resets the speed, so after 60 s `speed_ok` lapses and the state returns to `moving`. That's on the safe side, and it restarts the parked count.
- **The IMU lost:** `moving` is true, so the light can't be switched off from the remote until the IMU returns. Switching on still works (below). The rider can always unplug the cable.
- **After a reset into an off state** (§4 boot rule: remote off, parked tilted or asleep restored from the last-state word; owner, 2026-12-07). Every boot starts `moving`, which says nothing about the wheel, so until `still` has been reached once since that boot (the **reset gate**), the return works differently:
  - **What counts toward `T_RETURN`:** any time the wheel isn't `quiet` with `since_start ≥ T_HOLD` (§13's time since boot, wake or the IMU's return), and any time the IMU is lost (from boot, without waiting for `T_HOLD`). The time adds up; a quiet moment pauses it but doesn't reset it. The RMS signals' start values (twice the move thresholds) decay below the quiet thresholds within about 1–2 s on a parked head, well inside `T_HOLD`, so the `T_HOLD` gate alone keeps them from counting.
  - **Hard limit, `T_RESET_MAX` (15 s after boot):** if `still` hasn't been reached by then, the light comes back on, whatever the count.
  - **Parked:** a parked head is quiet before `T_HOLD`, so it stays off and reaches `still` at about 7–8 s after boot (`T_HOLD` + `T_STILL` at the earliest); the gate then ends and the normal return rule applies (asleep goes back to sleep once `still` has held 10 s, about 17–18 s after boot, §4). If the head stays not quiet while parked (servo jitter, say), it comes back on: the safe side.
  - **IMU lost:** it counts toward the return, so a parked head with a lost IMU comes back on after 3 s of loss, ramped, in invariant 3's state. When the IMU returns, `since_start` restarts (so `T_HOLD` gates the count again), but the gate, the count so far and the hard limit carry on from the boot; only `still` ends the gate.
  - **Worst-case dark time after such a reset:** about `T_HOLD` + `T_RETURN` (8 s) for a wheel ridden from the reset, and never more than `T_RESET_MAX` (15 s) after boot unless `still` was reached first, after which the normal rule applies (3 s of `moving`). Without a reset, it is `T_RETURN` (3 s). Across repeated resets, §4's crash-loop count bounds it (about 36 s, §4).
  - **The mode it returns to:** the mode recorded in the last-state word with the off state (§4); if that field isn't valid, the low beam at its normal level.
  - **In a crash-loop boot** (§4, count at 3) the head is already lit; the gate runs the same way, but its return only ends the stored off state (the "leaving off" and "lit" writes, which zero the count). Reaching `still` instead clears the count and returns the head to the stored off state, except parked tilted with the wheel not tilted, which ends the state and stays lit (§4).
  - Crash-off and off after an upload are unaffected: they wait for a button press.
- **Wake from sleep** (§4): the state starts in `MOVING`, the filters restart as at boot, and the speed estimate restarts at 0 with `speed_ok` false and `slow_reset` set, rather than integrating across the long sleep step. Boot does the same, so a cable plugged in at speed gets the 3 s reset too.
- **Sleep's wake threshold:** at ±32 g one step of the wake-on-motion threshold is coarse, so a gentle ride-off might not wake the head. Before sleeping, the IMU switches to ±4 g for the wake interrupt, and back to ±32 g on waking (B-SLP-01).
- **Head-button latch:** pressing the head's own button jolts the head. While the head button is pressed, and for 200 ms after each release, kicks are ignored: they neither leave `still` nor restart the timers. The RMS thresholds still apply. The latch lasts at most 3.5 s per press (the longest gesture), the 200 ms after release included, and at most 4 s in any 10 s, so a stuck, shorted or chattering button can't disable kick detection. A triple-click and hold uses most of that, so a retry within 10 s of a triple-click or a hold-3 s off may be cancelled by its own jolts: wait 10 s and try again. The remote has no latch, since it doesn't touch the head.

**What uses it:**

| User | Rule |
|---|---|
| Invariant 1 (§1) | While `moving`, neither the remote nor heat lowers the beam below `B_MOVE_MIN`, and neither switches it off. Exception: trolley mode (decision 1). The IMU-lost "reduced brightness" (invariant 3) is at or above `B_MOVE_MIN` |
| Brightness floor (§5, §6, §11) | While `moving`, nothing lowers brightness below `B_MOVE_MIN`, whatever the derating table, voltage table or calibration page asks. If it is below the floor when `moving` begins (switched off or dimmed while `still`), it never decreases; once `moving` has held for `T_RETURN` it comes back on, ramped at the rate limit (invariant 4): a light switched off returns to the mode it had before, and a dimmed one rises to `B_MOVE_MIN` (decision 3). A parked-tilted fade (§4), complete or interrupted at any level, counts as switched off. Crash-off, off after an upload and trolley mode keep their own rules (§4); after a reset into an off state, the reset gate (above) decides the return. `B_MOVE_MIN` (provisional): the low beam at 10% of its full current. §5's 10% failsafe must leave the low beam at or above it, so the two never conflict |
| Hold 3 s on/off (§7) | Switching **on** is always accepted. Switching **off** needs `still` from the first press to the end of the hold; otherwise it is cancelled. The head-button latch (above) keeps the press itself from breaking `still` |
| Triple-click then hold 2 s (§7, §11) | Same as switching off. Until step B has been done once, step B's own stillness test replaces `still` here, applied to the last 1.5 s of the 2 s hold (after the clicks' jolts), at least `T_HOLD` after boot, wake or the IMU's return, and with the IMU not lost (the speed is not required: it can't be trusted before the bias is known). So a large uncalibrated gyro offset can't lock the rider out of the page that calibrates it |
| Calibration hotspot (§11) | Starts with the gesture above. Stops once `gyro_rms` or `acc_rms` has stayed above its move threshold, or the IMU has been lost, for 3 s, counted from the hotspot's start at the earliest (kicks alone don't count), so a click, a servo moving under a slider or a brief touch doesn't drop it, but riding off does. While a guided step B, C or D runs from the page (the wheel held, rocked or aimed by hand), that time is 10 s instead: still short of a ride, which never stays below the move thresholds. Motion and a lost IMU feed one counter. A guided step starts only after the RMS has stayed below the move thresholds for 1 s (and the counter is zero), and the counter restarts when the step ends, so the longest a hotspot can stay up while riding off is 13 s. Until step B has been done, the bias is unknown, so the gyro part of this rule uses `gyro_spread` instead of `gyro_rms`: the RMS, with the same `TAU_RMS`, of the gyro vector minus its own 1 s mean, against `G_MOVE`. The 1 s mean is exponential (τ = 1 s) and starts at the first sample, like `acc_slow`; `gyro_spread` starts at 2× `G_MOVE`, like the RMS signals; both restart at boot, wake and the IMU's return. A large offset then doesn't drop the hotspot before step B can run. A steady turn reads low on `gyro_spread`, so riding off before step B relies on `acc_rms` and on the turn's changes; R-MOV-01 logs `gyro_spread` to check it |
| Calibration step B (§3) | Its own stillness test, above (it learns the bias that `still` needs) |
| Trim mode, step A (§3, §2), from the remote or the page | Judged by **trim mode's own still/moving test**, a copy of this section's rule that only trim mode uses; the global `moving` / `still` is never changed by it, so invariant 1 and every other user above see the servo's movement as usual (owner, 2026-12-07). **After step B** the copy is the full rule above (`quiet` and `trust` for `T_STILL` to start; a kick, `G_MOVE`, `A_MOVE` or `!trust` to end). **Before step B** every gyro signal in it is bias-independent: `gyro_spread` replaces `gyro_rms`, and the gyro kick is the gyro's difference from `gyro_spread`'s 1 s mean above `G_KICK` (not from the zero bias); `trust` is the IMU not lost and at least `T_HOLD` after boot, wake or the IMU's return (the speed is not required). So an uncalibrated gyro offset can't lock the builder out of step A or end it. Trim mode ends, back to the clamped calibrated aim, as soon as its test says moving. **Trim steps** (a remote click or a slider write): an accepted step opens a `T_TRIM` window, during which the copy's kick and RMS-move terms (`G_MOVE`, `A_MOVE`) are not applied; `!trust` and a lost IMU still end trim mode at once, and the RMS signals keep integrating through the window. A step is accepted only when no window is running, the copy currently passes, and its window would not bring the windows' total above 1 s in any 3 s; otherwise it is refused. On the loop step a window ends, the copy is evaluated first (ending trim mode if it fails) and only then is a new step considered. So however fast steps arrive, the kick and RMS-move terms run at least 2 s in any 3 s (`!trust` and a lost IMU always), and riding off ends trim mode within about 3 s. The head-button latch (§7) also applies to presses in trim mode. Outside trim mode, `trim` writes are refused |
| Parked and sleep (§4) | Once steps B and C have set level and the pitch axis, `still` and tilted more than `PARK_TILT` forward or back for `T_PARK_TILT` fades the light off; otherwise `still` for 2 min dims to 20%; `still` for 10 min sleeps. `moving` restores the last mode, after `T_RETURN` for the tilted off, and so does setting a tilted-off wheel level |
| Speed reset (§12) | `quiet_time` (raw quiet, not `still`) reaching 0.5 s, or 3 s above 10 km/h or while `slow_reset` is set (after boot, wake or an IMU return) |
| Cornering lights, v3 (§10) | "While moving" and "when stationary" mean `moving` and `still` |

**Owner's decisions (2026-12-07):**
1. **Trolley mode is the one exception to invariant 1.** §4 turns the beam off when the pitch is more than 35° from level for 0.3 s, even while the wheel is pushed or carried, which is `moving`. It does so only if the accelerometer's own pitch is also more than 35° from level with `|acc|` within 0.1 g of 1 g, so a filter error at speed can't trigger it. The cross-check holds on every fresh sample of the 0.3 s, and needs the IMU not lost; if the IMU is lost while the beam is off in trolley mode, it comes back on, ramped, in invariant 3's state (owner, 2026-12-07). Riding can't reach 35° (the wheel pitches ±10°, §2), the rider is walking, and a beam at that angle shines into the sky or at the rider's feet.
2. **Stopped at a light counts as moving.** A rider balancing at a stop most likely stays `moving` (the wobble is above `G_QUIET`), so the light can't be switched off there: they must step off. Being seen at a stop is good. Ride data will show whether a foot-down stop reaches `still`.
3. **Riding off with the light off: it comes back on.** Once `moving` has held for `T_RETURN` (3 s, provisional), a light switched off (or dimmed below `B_MOVE_MIN`) while `still` comes back on, ramped at the rate limit, as the brightness-floor row above says. The head has no other way to tell daytime riding from a forgotten switch. Crash-off and off after an upload (§4: off until a button press) and trolley mode (back on when level for 1 s) keep their own rules, and waking from sleep restores the last mode.
4. **Invariant 1 names the remote and heat only,** as before; low input voltage is not added to it. The brightness floor above still covers the §6 voltage table, which never switches the beam off.
5. **The thresholds are provisional:** the settings table (with `T_RETURN`), `B_MOVE_MIN` and the head-button kick tolerance stand until R-MOV-01's logs and B-MOV-01 confirm or change them. The aim rows are the exception: `AIM_MAX` is fixed, and `AIM_MIN` and `LEVEL_OFFSET_MAX` are settled by the tests their rows name.

**Tests:** U-MOV-01 to U-MOV-11, B-MOV-01 and R-MOV-01 in the test plan. U-SAFE-01, U-OFF-01, U-REM-02, U-CFG-02, U-CFG-04, U-OFF-02, U-OFF-03 and U-SPD-02 use `moving`, `still` and `quiet` from here; U-CAL-05 to U-CAL-07 use trim mode's own copy of this rule, and U-CAL-07 also checks the global `moving`.
