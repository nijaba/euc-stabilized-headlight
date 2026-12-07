# Build Plan

Phases in order. Work on the current phase only, and tick each item when it passes. Test IDs refer to [`test-plan.md`](test-plan.md).

**Current phase: 2.** Phases 0 and 1 are complete.

## Phase 0: Project setup and budget

- [x] Concept, requirements, mirror-steering approach
- [x] BOM v2 (XIAO ESP32-S3, printed housing, external power, optional lidar)
- [x] `CLAUDE.md`, build plan, test plan, changelog
- [x] `CONTRIBUTING.md` and `SECURITY.md`
- [x] Branch protection on `main` (signed commits, PR required)
- [x] Material cost within the limit: ~$388 with the lidar (~$423 after the FILIPPA low beam, cornering lights and lean package), under the $450 limit set on 2026-11-20; ~$440 for layout v4, ~$401 with the TFS20-L lidar (2026-11-21)

## Phase 1: Packaging study

Goal: a parametric model and renders of the whole head prove it fits, sweeps and stays within the weight limit before parts are bought or firmware is written (owner's decision, 2026-11-21).

- [x] OpenSCAD model in `cad/` with every part at datasheet size: heatsink, optics, mirror and pivot, servo and linkage, electronics, seals, mount, optional lidar
- [x] Clearance checks across the mirror's full sweep and the beam through the window (C-PKG)
- [x] Mass budget from part masses and printed volumes (C-MASS-01): ~556 g with the lidar, over the limit
- [x] Renders: three-quarter, front, side cut-away, exploded, on a generic wheel for scale
- [x] Layout v2: heatsink at the bottom, fins fore-aft, mount on the back, weight savings (owner's requirements, 2026-11-21)
- [x] Owner decision on the weight: limit raised to 400 g, lidar stays on the head, two spots kept (2026-11-21)
- [x] Layout v3: aerodynamic tapered shape and lean package; printed parts measured from the model
- [x] Layout v4 study: two 2-axis mirrors, lidar in the body, no cornering lights or brow (~410 g)
- [x] Owner decision: v4 adopted, with one clear wraparound piece per side (2026-11-21)
- [x] Owner review of the renders (2026-11-21): narrow the body (target ~150 mm), fins fine, sides stay clear, add an exploded view. Done with the TFS20-L lidar, moved low into the nose under the beams: ~151 mm body, design §5 updated

## Phase 2: Firmware core on the bench

**Order the bench kit first** (`hardware/BOM.md`, "Bench kit"). Why a bench kit rather than the final board (2026-11-21):
- There is no final board to order yet. v1 is wired on protoboard (design §7); a custom PCB is phase 9.
- A PCB designed now would freeze choices the bench tests haven't settled: v3 or v4 (one servo or four, cornering drivers or not), the dimming interface and the power-on flash fix (B-DRV), the fuse rating (B-PWR-01), and the extra GPIO on the XIAO's back pads. Each respin costs money and 1–3 weeks.
- Most bench-kit parts are the real parts and go into the final build. The extras are about $45 of tools and test pieces.
- Firmware can start straight away: the pure logic runs on the computer (`pio test -e native`), and the bench kit tests the hardware layer (IMU, servo PWM, LED dimming) and the laser-on-mirror checks.
- On a breadboard, everything can be probed and changed in minutes.


Goal: the IMU filter drives the servo, checked with a laser pointer on the mirror.

- [x] PlatformIO project in `firmware/` with a `native` test environment and a `xiao_esp32s3` board environment, 2026-11-22 (board build not yet flashed). CI runs both on every PR
- [x] Test-plan ID check (U-PLAN-01), 2026-11-22
- [x] Pure modules: pitch filter, road follow, mirror command (U-FILT, U-ROAD, U-MIR), host tests pass 2026-11-22
- [ ] Hardware layer: LSM6DSO32 over I²C, servo PWM on LEDC. Written and building 2026-11-22, with the pure parts tested on the host (U-IMU, U-SRV); tick once it runs on the bench
- [ ] Serial telemetry: pitch, mirror command, state. Written 2026-11-22 (U-TEL); tick once seen on the bench
- [ ] Laser-on-mirror bench: response, jitter, range (B-MIR-01 to B-MIR-03)
- [ ] Decide: hobby servo is good enough, or move to a gimbal BLDC (design.md §10)

## Phase 3: Power and LED drivers on the bench

Goal: the protoboard powers both channels safely and dims them smoothly.

**Order (owner, 2026-12-06):** first the extended B-DRV-01 (the DIM curve, both drivers' turn-on thresholds cold and hot, DIM's open voltage and source current) and B-THM-01 on a real v4 heatsink. They confirm or reset the LED failsafe foldback (design §7, option E, provisional) before it's built.

**Bench safety, before any LED is powered (2026-12-06).** Whenever the XIAO isn't running firmware that holds DIM, both DIM inputs float and both drivers run at their full 2.1 A: during flashing, a reset, the bootloader, a brown-out or a crash loop, as well as with the board unplugged.
- **A jumper from each DIM to ground, fitted by default on the bench.** It holds each channel off or at its minimum (B-DRV-02 settles which; check at the 0.3 A limit on first power-up) whatever the MCU does. Remove it only for a test that needs DIM driven or floating (B-DRV-01 to B-DRV-06, B-SLP-01, B-SLP-02, B-WDT-01), and refit it afterwards. Bench only: in the head it would defeat the dead-MCU failsafe.
- **The LED supply on its own switch:** the bench supply's output button, or an inline switch between the 15 V supply and the BuckBlocks' input. The XIAO keeps its USB power separately, with a common ground between the two.
- **LED supply off before every upload, reset or bootloader entry** (except the deliberate resets below), and whenever nobody is watching.
- **First power-up:** flash a bench build whose first action drives both DIM pins high unconditionally (held off as in firmware-spec §4, not its boot rule). Before the LED supply is switched on for the first time, with the jumpers out and the LED supply off, check with a meter that each 2N3904's base is high (about 0.7 V) and its collector–emitter path reads low.
- **Resets stay dangerous once firmware exists:** under the proposed boot rule (firmware-spec §4) every power-on and RESET press starts at full until the loop runs, so the LED supply stays off for every reset. The one exception is the deliberate resets of B-DRV-04, B-SLP-02 and B-WDT-01, which need it on: watched throughout, with the heatsink thermocouple and the current limit set for the test.
- **Bench builds release holds:** every bench build drives both DIM pins, then releases any leftover hold (`gpio_hold_dis()`) at start, or DIM can stay stuck off after a software reset or an upload.
- **Current limit at the level under test:** about 0.3 A in total for first power-up and low-level dimming; for full-current tests, bring the supply up with DIM held low, then release it, with the limit at about 3.5 A in total. Two buck drivers draw more current at low voltage while the supply ramps up (about 3 A at 10 V), so ramping up at full load against a tighter limit leaves the supply stuck low, which looks like a failure.
- Never connect or disconnect an LED with its driver powered: the charged output can destroy it.
- LEDs always on the heatsink with paste before any power, aimed at a wall or a diffuser, never at eye level. Don't look into them.
- A thermocouple on the heatsink for every powered test; switch the LED supply off at 70 °C, except in the protected run of B-DRV-05, which aborts at 100 °C, and E-THM-01, which has its own limits.
- Fit the LED failsafe foldback (design §7) on the bench before any full-current test once B-DRV-06 has set it up.

- [ ] DIM input and heatsink measurements first (B-DRV-01 extended, B-THM-01 on a v4 heatsink)
- [ ] Protoboard: input protection, 5 V rail, 2N3904 DIM stages, voltage divider, NTC, and the LED failsafe foldback (design §7, B-DRV-06)
- [ ] BuckBlock dimming: linearity, minimum level, zero output (B-DRV-01, B-DRV-02)
- [ ] Dead-MCU failsafe and power-on flash (B-DRV-03, B-DRV-04); decide how to handle the flash
- [ ] MCU not running with the LED supply on: heatsink temperature (B-DRV-05), first as a measurement, then with the foldback (design §7, LED failsafe and DIM states); watchdog reset on a hang (B-WDT-01)
- [ ] Input protection: fuse in boost when hot, reverse polarity, overvoltage (B-PWR-01 to B-PWR-03)
- [ ] Bank fallbacks, USB while powered, input power (B-PWR-04 to B-PWR-06)

## Phase 4: Optics and mirror mechanism

Goal: the mirror size and window height are proven before CAD fixes them.

- [ ] FILIPPA focus height and cutoff with XP-L HI (B-OPT-05, B-OPT-06, B-OPT-07)
- [ ] v4 cutoff roll: the FILIPPA cutoff's roll across the yaw travel against the model, swing = roll (B-OPT-08; design §5, cutoff roll in turns)
- [ ] Beam clipping across ±7.5° of mirror (B-OPT-02)
- [ ] Mirror balance and ringing under vibration (B-MIR-04)
- [ ] Light output, beam intensity and angles, NTC check (B-OPT-03, B-OPT-04, B-THM-02); the heatsink rise (B-THM-01) moved to the front of phase 3 on 2026-12-06

Dropped with layout v4 (2026-11-21), kept in the test plan for v3: toe-out wedges, cornering lights (B-CRN-01, B-CRN-02) and the convex low-beam mirror (B-OPT-09).

## Phase 5: Firmware features

- [ ] Calibration A–D, saved in NVS (U-CAL)
- [ ] `moving` predicate (firmware-spec §13), owner's decisions recorded 2026-12-07, thresholds provisional until R-MOV-01; auto-off, the remote holds, derating's floor and the calibration page all use it (U-MOV)
- [ ] Auto-off state machine and sleep (U-OFF, B-SLP-01), with off as a held, static DIM level (firmware-spec §4). Coded only after B-DRV-01 and B-DRV-02 have passed in phase 3; reset during sleep (B-SLP-02)
- [ ] Thermal derating and boost limits (U-THM)
- [ ] Input-voltage handling (U-VIN)
- [ ] BLE remote, head button (U-REM, B-REM-01, B-REM-02)
- [ ] **Owner decision, gate for turn steering:** the turn-swing cap (proposed: lean + 3°) and what to do about the outside beam's full-lean tilt (design §5, cutoff roll in turns). The turn rule is not written or coded before this.
- [ ] v4 turn steering: the yaw rule and its safety invariant written into firmware-spec §10, then coded (U-TURN-01)
- [ ] Safety invariant tests (U-SAFE)
- [ ] DIY remote firmware (XIAO nRF52840)

## Phase 6: Housing

- [ ] Decide the service cover position, how firmware updates reach the head without opening it, and the power cable entry (gland size or panel connector) (design §10)
- [ ] Parametric CAD: body, bezel, mirror cradle, servo bracket, optic plate, electronics tray, desiccant holder, mount boss, remote case
- [ ] Print in ASA, fit-check every part
- [ ] Leak test empty, then after thermal cycling (E-SEAL-01 to E-SEAL-03)
- [ ] Weight and mount pull test (E-MNT-01, E-MNT-02)

## Phase 7: Integration and ride tests

- [ ] Full assembly, calibration on the wheel
- [ ] Ride tests: aim, hills, auto-off, temperature, runtime, turns (R-AIM, R-OFF, R-MOV, R-THM, R-RUN, R-CRN)
- [ ] Filter tuning from logged rides
- [ ] User guide: mounting, calibration, remote

## Phase 8: Optional road-slope lidar

- [ ] Lidar rules in firmware (U-LID)
- [ ] Range through the nose window, then dropouts on real asphalt (B-LID-02, B-LID-01); lidar temperature inside the head (B-THM-03)
- [ ] Ride test at crests, dips and obstacles (R-LID-01)

## Phase 9: Custom PCB

- [ ] Schematic and layout replacing the protoboard
- [ ] Re-run the phase 2 bench tests on the PCB
