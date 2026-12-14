# Test Plan

Every test has an ID. This file is the full list of what's covered.

| Prefix | Level | How it runs | Where results go |
|---|---|---|---|
| `U-` | Automated firmware tests | `pio test -e native` on the host, against pure modules with no hardware I/O | CI and the test run |
| `B-` | Bench tests | By hand, on the bench | The Status column here: date and result |
| `E-` | Enclosure and mount tests | By hand | The Status column here |
| `R-` | Ride tests | On the wheel, with serial or flash logs | The Status column here |
| `C-` | Packaging checks | `cad/render.sh`, against the OpenSCAD model | `cad/renders/checks.txt` and the Status column here |

**Naming.** An automated test's function name starts with its ID, with `-` replaced by `_`. For example, `U-FILT-02` is `test_U_FILT_02_braking_does_not_tilt`. U-PLAN-01 checks that every `U-` ID in this file has a test, every test's ID is in this file, and every test function has a `RUN_TEST` call in its file.

**Rules.**
- Pure modules take `now` and sensor readings as inputs. No test depends on the date or the wall clock.
- A bug fix's test must fail without the fix.
- Ride tests start only after the matching bench tests pass, and always with a backup light.

Status is "–" until a test exists or has been run.

## Automated firmware tests (`U-`)

### Test infrastructure

| ID | What it checks | Spec | Status |
|---|---|---|---|
| U-PLAN-01 | Every test name's ID has a row in this plan; every test function has a `RUN_TEST` call in its file, outside comments and strings (one with none fails the check; a text scan, so it does not see `#if 0`); and every `U-` row whose status isn't "–" (not automated yet) has a test with a `RUN_TEST` call (`firmware/test/test_plan`) | — | Pass (host), 2026-12-07 |
| U-PLAN-02 | The U-PLAN-01 scanner counts a test only when a `RUN_TEST` call for it sits outside comments, string literals (raw ones included) and character literals, ignores test-like text inside them (escaped quotes, prefixed literals, and strings and `//` comments continued by a backslash, LF or CRLF, included), and isn't thrown off by digit separators (`firmware/test/test_plan`) | — | Pass (host), 2026-12-07 |

### Pitch filter

| ID | What it checks | Spec | Status |
|---|---|---|---|
| U-FILT-01 | Gyro integration tracks a known pitch rate | FW §2 | Pass (host), 2026-11-22 |
| U-FILT-02 | 0.5 g of braking with the wheel level produces no tilt correction (accelerometer gated off) | FW §2 | Pass (host), 2026-11-22 |
| U-FILT-03 | The gate rejects accelerometer correction when the pitch rate is above 5°/s | FW §2 | Pass (host), 2026-11-22 |
| U-FILT-04 | When steady, pitch converges to the accelerometer pitch | FW §2 | Pass (host), 2026-11-22 |
| U-FILT-05 | The accelerometer correction has the same speed at any loop rate (time constant 0.25 s: error ≈ 1/e after 0.25 s at 100, 200 and 400 Hz) | FW §2 | Pass (host), 2026-11-22 |

### Road follow

| ID | What it checks | Spec | Status |
|---|---|---|---|
| U-ROAD-01 | A step in road grade at steady speed settles to 95% within 1 s (τ = 0.3 s) | FW §2 | Pass (host), 2026-11-22 |
| U-ROAD-02 | With `follow_road` off, the cutoff holds gravity level plus `level_offset`, plus the aim | FW §2 | Pass (host), 2026-12-07 |
| U-ROAD-03 | A 10° acceleration lean (1.7 m/s², `K_TILT` correct) moves `road_imu` by under 0.3° | FW §2 | Pass (host), 2026-11-22 |
| U-ROAD-04 | A gentle 0.15 m/s² acceleration for 8 s moves `road_imu` by under 0.3° | FW §2 | Pass (host), 2026-11-22 |
| U-ROAD-05 | `a_long` over 1 m/s² or a 0.2 g jolt freezes the follower; it resumes 0.3 s after | FW §2 | Pass (host), 2026-11-22 |
| U-ROAD-06 | `a_long` from `G·(sin acc_pitch − sin pitch)` matches a known acceleration on a tilted IMU (within 5% for ±1.7 m/s² with the head pitched up to ±10°) | FW §2 | Pass (host), 2026-11-22 |

### Mirror command

| ID | What it checks | Spec | Status |
|---|---|---|---|
| U-MIR-01 | The mirror moves by half the pitch error, in the opposite direction | FW §2, design §2 | Pass (host), 2026-12-07 |
| U-MIR-02 | The mirror command is clamped to ±7.5° | FW §2 | Pass (host), 2026-12-07 |
| U-MIR-03 | Servo command = trim + mirror × linkage ratio, clamped to the mechanical limits | FW §2 | Pass (host), 2026-11-22 |
| U-MIR-04 | The calibrated aim `aim_deg` is up positive: −1.2 puts the cutoff 1.2° below the reference; the mirror command clamps the aim to −4…−0.5°, so with zero error and the default parameters the cutoff is at least 0.5° and at most 4° below the reference; with a non-finite or out-of-order bound it is still never less than 0.5° below; a non-finite aim uses the default −1.2; the build-time parameter check rejects non-finite or out-of-order mirror, aim, offset, linkage and servo parameters | FW §2, §3 D | Pass (host), 2026-12-07 |
| U-MIR-05 | `level_offset` is clamped to ±2° when the mirror uses it, a non-finite value counts as 0, and it has no effect with `follow_road` on | FW §2 | Pass (host), 2026-12-07 |

### IMU conversion and loss

| ID | What it checks | Spec | Status |
|---|---|---|---|
| U-IMU-01 | Raw LSM6DSO32 counts convert at the configured full scales (±32 g, ±500 dps, temperature 256 LSB/°C from 25 °C) | design §7 | Pass (host), 2026-11-22 |
| U-IMU-02 | The accelerometer pitch is the same head pitch whichever way the IMU is mounted (mount given as forward and up axes) | FW §2, §3 | Pass (host), 2026-11-22 |
| U-IMU-03 | The pitch rate is the gyro rate about the head's right axis, positive nose up, for any mounting | FW §2 | Pass (host), 2026-11-22 |
| U-IMU-04 | From a trusted IMU, 5 failed reads in a row trip the IMU-lost fallback and ask for a re-initialisation at once; a shorter run is ridden through, reusing the last sample; after the trip, acknowledged reads alone never bring it back | FW §2, §1.3 | Pass (host), 2026-12-06 |
| U-IMU-05 | A read also fails when the sample is implausible: the 10th or later identical raw sample in a row (the first 9 are used), or an accelerometer norm above 16 g; free fall near 0 g is plausible; bus errors between repeated samples don't restart the repeat count | FW §2 | Pass (host), 2026-12-06 |
| U-IMU-06 | Boot starts lost; a failed re-initialisation is retried every 100 ms with no reads in between; a successful one is followed by 100 ms without reads, then 20 good reads recover and re-seed from their mean accelerometer (a run spread over 5° to 15° of tilt gives 10°); a failure during the run unconfigures it; a re-initialised IMU that repeats one sample is never trusted | FW §2 | Pass (host), 2026-12-06 |
| U-IMU-07 | A recovery run counts only if steady (mean norm within 1 ± 0.06 g, mean gyro under 5 °/s): braking, free fall and turning keep the fallback and are reported as unsteady; a unit reading 1.04 g at rest still recovers; a trip within 10 s of the last recovery (checked at 2 s and just under 10 s) needs 200 good reads, one after it 20 | FW §2 | Pass (host), 2026-12-06 |

### Servo output

| ID | What it checks | Spec | Status |
|---|---|---|---|
| U-SRV-01 | Servo angle maps linearly to a 500–2500 µs pulse over 0–180° and is clamped | FW §2 | Pass (host), 2026-11-22 |
| U-SRV-02 | The pulse converts to LEDC duty counts at the frame rate and resolution (50 Hz and 200 Hz, 14 bit), never past a full frame | FW §2 | Pass (host), 2026-11-22 |

### Telemetry

| ID | What it checks | Spec | Status |
|---|---|---|---|
| U-TEL-01 | The serial line carries time, pitch, road, mirror command, both pitch servos, IMU temperature and state, as key=value pairs | FW §9 | Pass (host), 2026-11-22 |
| U-TEL-02 | A buffer too small for the line gives an empty line, never a truncated one | FW §9 | Pass (host), 2026-11-22 |

### Calibration

| ID | What it checks | Spec | Status |
|---|---|---|---|
| U-CAL-01 | Level calibration stores the gravity vector in IMU axes | FW §3 B | – |
| U-CAL-02 | Rocking the wheel yields the main axis of the gyro motion as the pitch axis | FW §3 C | – |
| U-CAL-03 | With the head mounted up to 10° off in any direction, pitch is still measured correctly after calibration | FW §3 | – |
| U-CAL-04 | Calibration values survive a save and load round trip | FW §3 | – |
| U-CAL-05 | Trim mode (step A), from the remote or the page's trim slider, starts only while trim mode's own still test passes (FW §13) and ends as soon as it fails, back to the clamped calibrated aim, even while the hotspot stays up; in it the mirror holds the trim: no pitch correction and an aim of 0, whatever the IMU reads; `trim` writes from the remote or the page are refused outside trim mode | FW §3 A, §2, §11, §13 | – |
| U-CAL-06 | Before step B, with a 6 °/s and with a 20 °/s gyro offset, trim mode still starts on a still wheel and stays on (judged on `gyro_spread`, `acc_rms` and kicks about the gyro's 1 s mean), and still ends when the wheel moves | FW §13 | – |
| U-CAL-07 | A trim step's servo movement doesn't end trim mode within `T_TRIM` (0.5 s) after the step, while a lost IMU or `!trust` (after step B: speed unknown or at or above `V_STILL`) does, even inside a window; a step is refused while a window runs, while trim mode's test fails, or if its window would bring the windows' total above 1 s in any 3 s; on the step a window ends, the test runs before a new step is taken; with trim steps sent continuously (every 10 ms, and every 0.4 s), riding signals still end trim mode within 3 s; the global `moving` is never paused by `T_TRIM` (a trim step's kick leaves `still` as usual) | FW §13, §1 | – |

### Auto-off

| ID | What it checks | Spec | Status |
|---|---|---|---|
| U-OFF-01 | Pitch more than 35° from level for over 0.3 s, with the accelerometer's own pitch also beyond 35° and `|acc|` within 0.1 g of 1 g, turns the beam off and parks the mirror, while `moving` too; filter pitch beyond 35° without that agreement on every fresh sample of the 0.3 s, or with the IMU lost, leaves the beam on; level for 1 s turns it back on, ramped; an IMU loss while it is off turns it back on, ramped, at the calibrated aim and reduced brightness | FW §4, §13 | – |
| U-OFF-02 | An impact over 4 g or roll over 60°, then `still` (FW §13), turns the beam off until a button press | FW §4, §13 | – |
| U-OFF-03 | `still` (FW §13) for 2 min dims to 20%; for 10 min goes to sleep; any return to `moving` restarts the count | FW §4, §13 | – |
| U-OFF-04 | `moving` (FW §13) restores the last mode from the dim; from sleep, the motion interrupt wakes the head first | FW §4, §13 | – |
| U-OFF-05 | Inputs held at each threshold don't make the state chatter (hysteresis) | FW §4 | – |
| U-OFF-07 | While `still` (FW §13), the accelerometer's pitch more than 10° from level, forward or back (with `|acc|` within 0.1 g of 1 g and the IMU not lost), for 5 s fades the beam and cornering lights off at the rate limit and then parks the mirror; before calibration steps B and C the rule never fires; `moving` during the fade stops it and the brightness holds, never decreasing, and after `T_RETURN` the previous mode returns, not `B_MOVE_MIN`; `still` and tilted again before `T_RETURN` holds the brightness and resumes the fade only after a fresh 5 s; `still` and not tilted again restores the previous mode, ramped; at 9° it stays on; a tilt held under 5 s doesn't, and a dip under 10° restarts the count; after a completed fade, `moving` for `T_RETURN`, or `still` and not tilted, brings it back on in the previous mode, ramped; after a crash (U-OFF-02) the crash rule applies instead; never while `moving` | FW §4, §13 | – |

### Moving or still

| ID | What it checks | Spec | Status |
|---|---|---|---|
| U-MOV-01 | `moving` is true for the first 5 s after boot, wake and the IMU's return, and throughout while the IMU is lost or the speed unknown, with quiet inputs (small noise, not bit-identical) | FW §13 | – |
| U-MOV-02 | Quiet inputs from a stop after riding (`slow_reset` clear), with the speed estimate unknown or reading 2–10 km/h, give the speed reset after 0.5 s of quiet and `still` 2 s later, not before; any break in the quiet, or one kick, restarts the count; with the head-button latch set, kicks don't, but a latch held over 3.5 s, or over 4 s in 10 s from a chattering button, ends and kicks count again | FW §12, §13 | – |
| U-MOV-03 | From `still`, one sample above 15 °/s or 0.15 g, or the RMS above 4 °/s or 0.04 g, gives `moving` within one loop step | FW §13 | – |
| U-MOV-04 | Inputs held between the quiet and move thresholds don't make the state chatter (hysteresis); after 60 s there `speed_ok` lapses and the state is `moving` | FW §13 | – |
| U-MOV-05 | A wheel parked at any tilt up to 30° reads quiet (gravity removed) | FW §13 | – |
| U-MOV-06 | The RMS filters give the same result at 100, 200 and 400 Hz | FW §13 | – |
| U-MOV-07 | With the IMU lost (FW §2, including a run of identical samples), the state is `moving`; reused samples (after a failed read) don't change the RMS signals, `gyro_spread` or its mean, reset the speed, count as quiet or enter step B's spread; after boot, wake, or the IMU's return at 40 km/h, `speed_ok` is false and the first reset needs 3 s of quiet even once the estimate reads below 10 km/h | FW §2, §13 | – |
| U-MOV-08 | With the speed estimate reading 40 km/h, trusted or not, the reset needs 3 s of quiet; at 5 km/h it needs 0.5 s; a parked wheel still reaches `still` (§12 and §13 run together) | FW §12, §13 | – |
| U-MOV-09 | With a 3 °/s gyro offset: no `still` before step B, but the page gesture is accepted through step B's own test over the hold's last 1.5 s (clicks before it ignored), with the speed unknown, and refused with the IMU lost or within 5 s of boot; with a 6 °/s offset the gesture is accepted and the hotspot isn't dropped before step B; step B learns the bias; `still` is reached afterwards; the parked bias update stays within ±5 °/s of step B's value | FW §3, §13 | – |
| U-MOV-10 | Recorded or synthetic riding signals (straight at 10–40 km/h with the speed unknown, a steady turn) stay `moving` | FW §13 | – |
| U-MOV-11 | A light switched off while `still` comes back on in its previous mode once `moving` has held for `T_RETURN` (3 s), and one dimmed below `B_MOVE_MIN` rises to it, both ramped at the rate limit; under `T_RETURN` of `moving` the brightness stays as it was; crash-off and trolley mode keep their own restore rules | FW §13 | – |

### Thermal derating

| ID | What it checks | Spec | Status |
|---|---|---|---|
| U-THM-01 | Heatsink derating: full below 60 °C; spot dims first, then flood, to 40% at 80 °C; flood only at 25% above 80 °C | FW §5 | – |
| U-THM-02 | Above 90 °C, or with the NTC open or shorted, output drops to 10% | FW §5 | – |
| U-THM-03 | Internal temperature above 65 °C caps total power | FW §5 | – |
| U-THM-04 | Brightness ramps at most 2% per second, with 5 °C hysteresis | FW §5 | – |
| U-THM-05 | Boost is allowed only below 60 °C and for at most 60 s at a time | FW §5 | – |

### Input voltage

| ID | What it checks | Spec | Status |
|---|---|---|---|
| U-VIN-01 | ADC reading converts to input voltage through the 120 k / 15 k divider | design §7 | – |
| U-VIN-02 | Voltage table: normal at ≥ 13 V; capped and warning at 10–13 V; flood only at 30% below 10 V | FW §6 | – |

### Remote and button

| ID | What it checks | Spec | Status |
|---|---|---|---|
| U-REM-01 | Click, hold, double-click and hold-3 s map to the actions in the table | FW §7 | – |
| U-REM-02 | Hold-3 s switches on at any time. It switches off only if `still` (FW §13) from the first press to the end of the hold; otherwise it is cancelled. From the remote, a kick during the hold cancels it; from the head button (latch), it doesn't | FW §7, §13 | – |
| U-REM-03 | A remote disconnect keeps the current mode | FW §7 | – |
| U-REM-04 | The head button produces the same actions as the remote | FW §7 | – |

### Calibration page (Wi-Fi)

| ID | What it checks | Spec | Status |
|---|---|---|---|
| U-CFG-01 | Every setting written from the page is validated and clamped to its safe range; none can break a safety invariant (e.g. the moving brightness floor); the aim `aim_deg` is clamped to −4…−0.5° (below the reference) when written from the page or by the remote in aim mode (which stops at the limits) and when loaded from NVS; `level_offset` is clamped to ±2° on write, on load and on its refinement while riding | FW §11, §1, §2 | – |
| U-CFG-02 | The hotspot starts only with the page gesture's test (FW §13). It stops after 10 min idle, or once the RMS has stayed above a move threshold, or the IMU has been lost, for 3 s (10 s during a guided step B, C or D, which starts only after 1 s below the move thresholds; the count restarts when a step ends); kicks alone don't stop it. Before step B, riding signals with a 6 °/s gyro offset stop it after 3 s above the threshold (within about 4 s) | FW §11, §13 | – |
| U-CFG-03 | A write with a request ID already applied is not applied again | FW §11 | – |
| U-CFG-04 | Triple-click then hold 2 s starts the page only if `still` throughout (step B's own test until step B is first done; FW §13), and doesn't trigger hold-3 s on/off | FW §7, §11, §13 | – |

### Lidar fusion (optional hardware)

| ID | What it checks | Spec | Status |
|---|---|---|---|
| U-LID-01 | The grade formula gives the right slope for known heights, ranges and angles | FW §8 | – |
| U-LID-02 | An implied grade above +12% or a sudden range drop is ignored and never lifts the beam | FW §8 | – |
| U-LID-03 | No return or maximum range gives a small downward bias, then decays to the IMU estimate | FW §8 | – |
| U-LID-04 | Low signal strength or dropouts move the weight toward the IMU estimate | FW §8 | – |
| U-LID-05 | Healthy returns blend as `road_imu + k·(lidar_grade − road_imu)` | FW §8 | – |
| U-LID-06 | With no lidar fitted, the output is identical to IMU-only | FW §8, CLAUDE.md | – |

### Cornering lights

| ID | What it checks | Spec | Status |
|---|---|---|---|
| U-CRN-01 | The lit side is the side the wheel turns toward; lean and yaw rate must agree | FW §10 | – |
| U-CRN-02 | On above 8° lean or 20°/s yaw rate for 150 ms; off below 5° and 12°/s for 400 ms (hysteresis) | FW §10 | – |
| U-CRN-03 | Brightness 40% at the threshold rising to 100% at 20°; fade in 0.2 s, out 0.6 s | FW §10 | – |
| U-CRN-04 | Off when `still` (FW §13), parked or on a sensor fault | FW §10, §13 | – |
| U-CRN-05 | After 20 s at full power, a side drops to 50% until it has been off for 20 s | FW §10 | – |
| U-CRN-06 | Cornering lights never change the main beam's brightness or the mirror command | FW §1.6 | – |

### Safety invariants

These run long randomised input sequences against the whole control and state logic.

| ID | What it checks | Spec | Status |
|---|---|---|---|
| U-SAFE-01 | While `moving` (FW §13), including with the IMU lost or the speed unknown, no remote input, head-button input, temperature or input voltage lowers brightness below `B_MOVE_MIN`; if it was below at the start of `moving`, it never decreases; it rises as U-MOV-11 says. Only trolley mode may switch off (U-OFF-01); a crash-off, which needs `still`, may stay off | FW §1.1, §13 | – |
| U-SAFE-02 | No lidar input raises the beam above where the IMU alone would put it | FW §1.2 | – |
| U-SAFE-03 | Losing the lidar falls back to IMU only; losing the IMU fixes the mirror at the calibrated aim with reduced brightness; losing the remote keeps the mode | FW §1.3 | – |
| U-SAFE-04 | No brightness change, from any cause, steps faster than the rate limit | FW §1.4 | – |
| U-TURN-01 | v4 turn yaw (planned; rule not yet in the firmware spec): over turns from 10 to 80 m radius and 10 to 45 km/h, the swung beam's cutoff, traced through the mirror, tilts no more than 3° the wrong way (inside end up), and no cutoff end of either beam rises above the road's level (design §5, cutoff roll in turns) | All cases hold | – |

## Packaging checks (`C-`)

Each check's message in `cad/headlight.scad` or `cad/weight.py` starts with its ID.

| ID | What it checks | Pass if | Status |
|---|---|---|---|
| C-PKG-01 | The optic row fits along the mirror | Row length ≤ mirror length | Pass (v2), 2026-11-21 |
| C-PKG-02 | The mirror clears the front wall at full tilt | At least 1 mm | Pass (v2), 2026-11-21 |
| C-PKG-03 | The mirror stays out of the electronics slot at full tilt | At least 1 mm | Pass (v2), 2026-11-21 |
| C-PKG-04 | The window aperture stays above the floor, and the mirror clears the optics at full tilt | At least 1 mm each | Pass (v2), 2026-11-21 |
| C-PKG-05 | Every beam fits the window width (FWTM spread, ±15° steering) | Beam reach ≤ half the inner length | Pass (v2), 2026-11-21 |
| C-PKG-06 | The servo fits the back slot, set 4 mm in from the back wall | Servo front ≤ slot depth − 2 mm | Pass (v2), 2026-11-21 |
| C-PKG-07 | The bottom heatsink fits inside the floor | Heatsink depth ≤ inner depth | Pass (v2), 2026-11-21 |
| C-PKG-08 | The window and bezel stay on the flat front, clear of the rounded bottom edge | Bezel bottom ≥ edge radius above the floor | Pass (v2), 2026-11-21 |
| C-PKG-09 | The cornering lights clear the lidar in the top brow | No overlap | Pass (2 FILIPPA + 2 spot); fails with 1 FILIPPA + 1 spot, 2026-11-21 |
| C-PKG-10 | The cornering lights stay within the end of the body | At most 2 mm past the end | Pass, 2026-11-21 |
| C-PKG-11 | The sloping roof leaves the electronics board at least 45 mm tall | Board height ≥ 45 mm | Pass (v3), 2026-11-21 |
| C-PKG-12 | The servo fits inside the rounded, tapered tail | Servo inside the tail's inner wall | Pass (v3), 2026-11-21 |
| C-PKG-13 | The electronics board fits the flat part of the tail | Board width ≥ 55 mm | Pass (v3), 2026-11-21 |
| C-PKG-14 | v4 only: the lidar on its side fits inside the body | Lidar top below the inner roof | Retired 2026-11-21: the lidar moved out of the bay (C-PKG-18 and C-PKG-19 cover it) |
| C-PKG-15 | v4 only: each spot's light column, from LED to mirror, clears the centre post that holds the inner pitch shafts (until 2026-11-21: beam clears the lidar bay) | Inner edge of the column outside the post | Pass at 151 mm, 2026-11-21 |
| C-PKG-16 | v4 only: the gimbal frames clear the lidar bay | No overlap | Retired 2026-11-21: no lidar bay (the frames clear the centre post by construction) |
| C-PKG-17 | v4 with clear wrap: the clear side stops ahead of the servo slot | Wrap ends in front of the back slot | Pass (study), 2026-11-21 |
| C-PKG-18 | v4: no internal part (optics, servos, electronics, lidar in the nose, mirrors at every corner of their pitch and yaw travel) pokes into the wall: checked against the inner skin since 2026-11-21 (the lidar against the outer skin, body plus chin, since its window cuts the wall) | Nothing left outside (`cad/fit-v4.scad`) | Pass at 151 mm (inner skin), 2026-11-21 |
| C-PKG-19 | v4: the lidar in the nose (since 2026-11-21) clears the spot optics, leaves at least 4 mm of wall between its window and the clear piece, and its chin ends ahead of the heatsink fins | All three hold (`cad/headlight-v4.scad` asserts) | Pass at 151 mm, 2026-11-21 |
| C-MASS-01 | Head mass with the lidar, printed parts measured from the model's STL volumes, bought parts from datasheets | ≤ 400 g | See `cad/renders/checks.txt`; ~331 g for v4 at 151 mm with the TFS20-L under the beams, 2026-11-21 (v3: ~401 g) |

## Bench tests (`B-`)

### IMU

| ID | What it checks | Pass if | Status |
|---|---|---|---|
| B-IMU-02 | Unplug and replug the IMU while running, at boot (board powered with the IMU unplugged, then plugged in), and with SDA shorted to ground for 1 s; also log the at-rest accelerometer norm in six orientations | `IMU_LOST` within 0.1 s and mirrors at the calibrated aim; back to `RUN` within 0.5 s of a clean replug (1.5 s if the trip came within 10 s of boot or of the last recovery), with the logged re-initialisation time under 25 ms, with pitch matching the accelerometer (no sweep); the shorted bus recovers once released; the logged free heap doesn't fall over 10 min unplugged; at-rest norm within 1 ± 0.015 g (otherwise add the scale calibration, FW §2) | – |

### Mirror and servo

| ID | What it checks | Pass if | Status |
|---|---|---|---|
| B-MIR-01 | Step response, laser pointer on the mirror, spot on a wall | Settles in under 50 ms | – |
| B-MIR-02 | Jitter and deadband after the 4:1 linkage | Spot jitter below 0.1° of beam at rest | – |
| B-MIR-03 | Full travel | ±7.5° of mirror with no binding | – |
| B-MIR-04 | Balance: shake the assembly at EUC vibration frequencies | No visible ringing of the spot | – |
| B-MIR-05 | v4 only: each gimbal's backlash and ringing on both axes, laser on the mirror, with and without anti-backlash springs | Spot jitter below 0.1° of beam on both axes; settles in under 50 ms | – |
| B-MIR-06 | Trim mode on the head, wheel held still: single trim steps and a run of steps, from the remote and from the page's slider; log `gyro_spread`, `acc_rms` and the kick signals around each step | No trim step ends trim mode; the signals settle below the move thresholds within `T_TRIM` (0.5 s, FW §13) after each step, otherwise the owner revisits `T_TRIM` | – |
| B-VIB-01 | Vibration on the wheel: log the IMU's acceleration spectrum while riding over rough road, with the head mounted | Record the main frequencies and peak g, to set B-MIR-04/05 and E-VIB-01 | – |

### Optics

| ID | What it checks | Pass if | Status |
|---|---|---|---|
| B-OPT-01 | The Nichia 519A dome fits the Carclo 10734 holder | Retired 2026-11-21: the 519A is no longer used | Retired |
| B-OPT-02 | Beam clipping at the mirror and window across ±7.5° | No visible clipping at either end | – |
| B-OPT-03 | Light output (lux at a fixed distance, converted to lumens) | Within 20% of the design estimate | – |
| B-OPT-04 | Peak intensity and beam angles of each channel (lux grid on a wall at 10 m, both modes) | Spot and low beam within 30% of the design §3 beam estimate; record the real beam angles | – |
| B-OPT-05 | FILIPPA flange height above the XP-L HI board, set with printed spacers in 0.1 mm steps | Height recorded where the cutoff is sharpest on a wall at 10 m | – |
| B-OPT-06 | Cutoff orientation with the orienting rib toward the front of the housing (LEDs facing up), through the mirror | Cutoff is at the top of the beam and horizontal within ±0.5° | – |
| B-OPT-07 | Glare above the cutoff, lux on a wall at 10 m, aimed per calibration step D | ≤ 2 lux above 3.4° over the brightest point; ≥ 10 lux at the brightest point; the aim step D stores lies inside −4…−0.5° and not at a limit (otherwise the owner revisits `AIM_MIN` or step A is redone) | – |
| B-OPT-08 | v4: low beam swung across its yaw travel: cutoff roll against the swing angle (design §5, cutoff roll in turns). v3 until 2026-11-22: toed-out low beam (4° wedges), width and cutoff tilt | Roll within 1° of the swing angle at 0, 12.5 and 25° | – |
| B-OPT-09 | Convex low-beam mirror (R ≈ 315 mm, reflective aluminium sheet on a printed former) against the 4° toe-out wedges, same lux grid as B-OPT-04 | Record width, peak and cutoff bow; adopt if as wide and as sharp | – |
| B-OPT-10 | Thermoformed wraparound window: beam through the flat front, the corner and the side; lux grid for haze and distortion | No visible ghost or glare band; peak within 5% of a flat window | – |
| B-CRN-01 | Cornering lights aimed 30° out, 10° down: lux on a wall at 10 m above horizontal | ≤ 2 lux above horizontal; ~10 lux at the peak | – |
| B-CRN-02 | Cornering spreader plate temperature after 20 s at full power, then at 50% | Plate stays below 70 °C | – |

### LED drivers

| ID | What it checks | Pass if | Status |
|---|---|---|---|
| B-DRV-01 | BuckBlock dimming with 20 kHz PWM and 10 µF on DIM | Smooth and monotonic; no visible flicker; minimum level recorded | – |
| B-DRV-02 | DIM held at 0 V | LED output is zero (needed for auto-off) | – |
| B-DRV-03 | MCU unplugged with power on (safety invariant 5) | Both channels run at full current | – |
| B-DRV-04 | Power-on behaviour before firmware takes over | Flash duration recorded; owner decides whether it's acceptable | – |

### Power

| ID | What it checks | Pass if | Status |
|---|---|---|---|
| B-PWR-01 | PTC fuse in boost at about 50 °C ambient for 60 s | No trip | – |
| B-PWR-02 | Reverse polarity, and the 1N5822's temperature at 2 A | No damage; diode temperature recorded | – |
| B-PWR-03 | Overvoltage at the input | TVS protects the drivers | – |
| B-PWR-04 | Bank falling back to 12 V and 9 V | Firmware detects it and caps brightness | – |
| B-PWR-05 | USB plugged into the XIAO while the head is powered | No back-feed, nothing gets hot | – |
| B-PWR-06 | Input power in normal and boost | Within 15% of design §4 | – |

### Thermal, sleep and remote

| ID | What it checks | Pass if | Status |
|---|---|---|---|
| B-THM-01 | Heatsink rise in still air, at walking pace and at 25 km/h, with the airflow along the fins (fore-aft) | Within 25% of design §8 | – |
| B-THM-02 | NTC reading against a thermocouple | Within 3 °C | – |
| B-THM-03 | v4: lidar temperature inside the head (in the nose, near the LED boards and ahead of the heatsinks since 2026-11-21), parked in sun at full power then riding, with a thermocouple on the TFS20-L | Stays below 60 °C (TFS20-L rating) | – |
| B-SLP-01 | Sleep current and wake on motion | Wakes on a nudge and on a gentle ride-off, with the IMU switched to ±4 g for the wake interrupt (FW §13); sleep current recorded | – |
| B-MOV-01 | Parked head with the servos active, the `moving` state logged; head-button presses, triple-clicks and hold-3 s off | Reaches and holds `still`; logs whether button presses exceed the kick thresholds, and whether a triple-click or hold-3 s off retried within 10 s is cancelled; the hotspot stays up through guided steps B to D with the wheel held by hand, and stops within 3 s of the IMU being unplugged, and the page gesture works before step B; a switched-off parked head nudged by hand for 1 s, and for 3 s, logged against `T_RETURN` (FW §13) | – |
| B-REM-01 | DIY nRF52840 remote | Press-to-action latency ≤ 100 ms; battery life estimate recorded | – |
| B-REM-02 | Cheap BLE shutter remote | First-press-after-sleep behaviour recorded | – |
| B-CFG-01 | Calibration page on an iPhone and an Android phone | Joins the hotspot, shows live pitch, runs steps A–D and saves; every step also works with button and remote only | – |
| B-LID-01 | TFS20-L (TF02-Pro until 2026-11-21) on dry and wet asphalt at a grazing angle of about 4°, in the nose behind its window | Usable range and dropout rate recorded | – |
| B-LID-02 | TFS20-L through its polycarbonate window in the nose, with the lens divider, against bare: a 10% target in daylight | Range at least 8 m through the window; no false close returns from the window | – |

## Enclosure and mount tests (`E-`)

| ID | What it checks | Pass if | Status |
|---|---|---|---|
| E-SEAL-01 | Empty housing submerged with a tissue inside | Tissue dry | – |
| E-SEAL-02 | Repeat E-SEAL-01 after 10 hot–cold cycles | Tissue dry | – |
| E-SEAL-03 | Window fogging after cooling from hot, with the vent and desiccant fitted | No fog | – |
| E-SEAL-04 | Hose test, IPX5-style: water jet from all directions for 3 min, empty housing with tissue inside | Tissue dry | – |
| E-SEAL-05 | Wraparound windows: E-SEAL-01 and E-SEAL-04 with the curved pieces bedded in RTV, before and after 10 hot–cold cycles | Tissue dry | – |
| E-VIB-01 | 30 min of vibration on a crude shaker (an orbital sander under the mount works), then a 1 m drop onto grass | No loosened screw, cracked seal, shifted optic or broken joint; E-SEAL-01 still passes | – |
| E-MNT-01 | Head weight, fully assembled with the lidar | ≤ 400 g | – |
| E-MNT-02 | Pull and shake test on each mount option | Mount holds; leash catches the head if it doesn't | – |

## Ride tests (`R-`)

| ID | What it checks | Pass if | Status |
|---|---|---|---|
| R-AIM-01 | Beam position under hard braking and acceleration (camera on the wheel, logs) | Hotspot stays on the road; never rises into oncoming traffic | – |
| R-AIM-02 | Long hills, up and down | Beam follows the road within 1 s of a grade change | – |
| R-AIM-03 | Log `level_offset` and its refinement over several rides on flat road, after step B | The refined value settles and stays within ±2° (FW §2, §13); if not, the owner revisits the bound or step B | – |
| R-ROAD-01 | Riding over a crest (IMU only) | Cutoff above the road for no more than 1.5 s after the top | – |
| R-IMU-01 | After an IMU fault mid-ride (B-IMU-02 passed first), ride straight at a steady speed | Back to `RUN` within 3 s of ordinary straight riding | – |
| R-ROAD-02 | `K_TILT` learned on flat ground; then hard acceleration and a hard stop | Learned value within 20% of a hand measurement; cutoff stays between 30 and 50 m throughout | – |
| R-OFF-01 | Trolley mode and picking the wheel up | Beam goes off and comes back on | – |
| R-OFF-02 | Parking for 2 and 10 min | Dims, then sleeps; wakes when moved | – |
| R-MOV-01 | `moving` and its inputs (with `gyro_spread`) logged over a mixed ride: smooth straights at 10–40 km/h, slow riding on a smooth indoor floor, stops at lights (balancing and foot down), pushing in trolley mode, parked level and parked tilted (on its stand, against a wall) | Never `still` while the wheel turns; `gyro_rms` and `acc_rms` while riding stay at least 2× above `G_MOVE` and `A_MOVE`; parked reaches `still` within 10 s. Results set the §13 thresholds and `T_RETURN` | – |
| R-THM-01 | Hour-long ride at night | Heatsink and internal temperatures stay below derating thresholds in normal mode | – |
| R-RUN-01 | Runtime on a 20 Ah bank in normal mode | ≥ 2 h | – |
| R-CRN-01 | Night ride through left and right turns and roundabouts | Inside of each turn lit; no flicker or false triggers on straights | – |
| R-LID-01 | Crests, dips, and an obstacle ahead, with the lidar fitted | Beam leads crests and dips; an obstacle never lifts it | – |
