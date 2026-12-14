# EUC Stabilized Headlight

An open-hardware, self-levelling headlight for electric unicycles. Two mirrors, each tilted by servos on two axes, keep the beam level while the wheel pitches and swing it into turns (layout v4). The project covers the ESP32-S3 firmware, a 3D-printed housing and a bill of materials.

- `docs/design.md` is the source of truth for the hardware. `docs/firmware-spec.md` is the source of truth for firmware behaviour. Read the relevant section before changing anything.
- `docs/build-plan.md` lists the phases in order. Work on the current phase only, and tick items as they pass.
- `docs/test-plan.md` lists every test by ID: automated firmware tests, bench tests, enclosure tests and ride tests.

## Firm constraints

The owner decided these (2026-11-20). Ask before trading one away.

- **Mirror steering.** The LEDs and heatsinks never move. Only the mirrors tilt to steer the beams.
- **External power only.** The head has no battery. USB-C PD is negotiated at the power bank, in its pouch, and only plain DC reaches the head.
- **Material cost ≤ $450 per unit, with the optional lidar fitted** (raised from $350 on 2026-11-20). This excludes the power bank, tools, and packs left over after one unit. The current estimate is about $414 for layout v4 with the TFS20-L lidar (2026-12-07, with the LED failsafe foldback).
- **Head weight ≤ 400 g, with the optional lidar fitted** (raised from 350 g on 2026-11-21).
- **The lidar stays optional.** The firmware and housing must work fully without it.
- **No personal data in the repository:** no real names, hostnames, accounts or locations in code, docs, tests or commit messages. Personal build or ride notes go in `*.local.md`, which git ignores. The one approved exception is the repository's GitHub handle, in repository links and `CODEOWNERS`.

Current choices that are not firm constraints (change them through the design doc): XIAO ESP32-S3, Arduino-ESP32 3.x under PlatformIO, NimBLE, BuckBlock drivers, four hobby servos, ASA housing with thermoformed polycarbonate sides, layout v4 (adopted 2026-11-21).

## Commands

`firmware/` is a PlatformIO project. Both environments build; the board one uses the pinned pioarduino platform (design §7) and needs PlatformIO Core 6.2 or later:

```bash
pio test -e native          # automated firmware tests on the host, including the test-plan ID check
pio run -e xiao_esp32s3     # build for the board
pio run -e xiao_esp32s3 -t upload && pio device monitor   # flash and watch the serial log
```

Packaging model (needs OpenSCAD; set `OPENSCAD` if it isn't on the PATH):

```bash
cad/render.sh               # renders to cad/renders/, runs C-PKG and C-MASS checks
```

## Layout

```
README.md            overview, goals, key figures
docs/design.md       hardware design: optics, mirror, power, housing, thermal, electronics, lidar
docs/firmware-spec.md firmware behaviour: control loop, calibration, auto-off, derating, remote, lidar
docs/index.html      project site home (GitHub Pages serves docs/); keep its figures in step with the docs
docs/v4-ride-demo.html animated simulation of the v4 levelling and turn steering (keep in step with firmware-spec §2)
docs/build-plan.md   phases in order, with checkboxes
docs/test-plan.md    every test by ID, with its status
hardware/BOM.md/.csv bill of materials (keep the two in sync)
firmware/            ESP32-S3 firmware (to do)
cad/                 OpenSCAD packaging model, render script, mass budget
```

## Rules that must always hold

These are the safety invariants from firmware-spec.md §1. Each one has tests in the test plan.

- The beam is never switched fully off by the remote or by heat while the wheel is moving.
- An obstacle detected by the lidar can never raise the beam.
- Losing a sensor or the remote falls back to a safe state (lidar → IMU only; IMU → fixed mirror at the calibrated aim, reduced brightness; remote → keep the current mode).
- All brightness changes are rate-limited, except the off transitions of trolley mode and crash, which are immediate (owner, 2026-12-07).
- If the MCU dies, the BuckBlock DIM inputs float and the light runs at full current, folding back smoothly above about 68 °C to a fixed floor, never off (hardware failsafe).
- The cornering lights only add light: they never dim or move the main beam, and any fault turns them off.

## How to work here

1. Read the matching part of the design doc or firmware spec. If it's silent or wrong, ask. When the owner decides, update the doc in the same change, with the date of the decision. A high-level design passes the Fable design check (below) before anything is built on it.
2. Keep pure logic (filter, mirror maths, state machines, derating tables, lidar rules) in modules with no hardware I/O, so it runs under `pio test -e native`. Pass `now` and sensor readings in; never read the clock or hardware inside them.
3. Every automated test's name starts with its test-plan ID, for example `test_U_FILT_02_braking_does_not_tilt`. Add the row to `docs/test-plan.md` in the same change. Bench, enclosure and ride tests are recorded in the plan with a date and result.
4. A bug fix's test must fail without the fix: remove the fix once and watch it fail.
5. When a part changes, update `hardware/BOM.md`, `hardware/BOM.csv` and the cost summary together, and check the cost and weight limits.
6. One branch and one PR per task, including docs and a `CHANGELOG.md` line. After the Fable review (below), ask before merging each PR, and merge with a merge commit. A security-advisory fix follows Fable reviews rule 5. Commits are signed; never bypass signing.
7. Say plainly what wasn't verified, for example "logic tested on the host only, not on the board".

## Fable reviews

The owner set these rules on 2026-12-06. "Fable" means the current Claude Fable model (`claude-fable-5-2` on 2026-12-06), run as a subagent or a separate session with a fresh context, never by the session that wrote the work. If Fable can't be run, stop and ask the owner.

1. **Designs before implementation.** Fable checks every high-level design before any further implementation is built on it: a new section of `docs/design.md` or `docs/firmware-spec.md`, a change to what a section decides, or a change to the layout, power path or safety invariants. Typo and wording fixes don't need it. Implementation waits until Fable's findings are fixed or the owner has set them aside.
2. **Every commit before merge.** Fable reviews every commit in a PR before the PR is merged. Commits pushed after the review, fixes for its findings included, are reviewed too: the review must cover the PR's final head. Report the result in the PR (for a security-advisory fix, the private fork's PR description: rule 5) and fix what it finds. When asking the owner to merge, list anything not fixed and why; the owner decides.
3. **Periodic fresh-context reviews.** Fable reviews the whole repository with a fresh context when it judges that the volume of change since the last one justifies it. Each commit review (rule 2) also says whether one is due. The report goes in `review-<date>.local.md` (git ignores it), written so each finding can be filed as it stands: a short issue-style title, then a body that makes sense on its own (severity, file and line, what's wrong, how it fails, suggested fix). Closely related findings that one PR would fix go together, and the text carries no personal data, since the repository is public. Its findings are filed as GitHub issues, and each issue is fixed in a PR of its own. A finding of the kind `SECURITY.md` says to report privately (the beam turned fully off while moving or raised into oncoming traffic, thermal protection defeated, unknown Bluetooth pairing or commands, overheating, fire or battery damage) is filed instead as a private draft security advisory (GHSA) in the repository's Security tab (owner, 2026-12-06). Its fix follows rule 5. Update the "Last fresh-context review" line below when a fresh-context review is done, in the first PR that acts on its findings, or in a PR of its own if there are none.
4. **At most five review loops.** A worker (the session or subagent doing the task) gets at most five Fable review loops on a given issue or task, design checks and commit reviews counted together; a loop is one review and the fixes that follow it (owner, 2026-12-06). After the fifth, stop fixing: push what there is, open the PR if there isn't one (in the advisory's private fork for a security fix), and list the findings still open for the owner to decide. The commits from the fifth loop's fixes are still reviewed (rule 2), but that review's findings go to the owner rather than into a sixth round.
5. **Security-advisory fixes.** No public issue or PR mentions a private advisory until the owner approves its fix for merging. The fix is prepared in the advisory's temporary private fork and reviewed there like any PR. GitHub allows no comments in the private fork, so Fable's result and findings go in the private fork's PR description, edited after each review, never anywhere public. CI doesn't run in the private fork, so run `pio test -e native`, the board build and, if the CAD changed, `cad/render.sh` locally before asking to merge. Once the owner approves, the fix lands through a public PR, not the advisory's merge button, so that the required CI check runs and Claude can merge it (owner, 2026-12-07). Push the reviewed branch unchanged to the public repository and open a PR that points to the advisory and only says the review was done. Nothing public may describe how to trigger the fault before the advisory is published: not the public PR's title, body or comments, the branch name, commit messages or the CHANGELOG line. The branch name, commit messages and CHANGELOG line travel unchanged, so write them that way in the private fork from the start. The diff itself (code, tests and test-plan rows) is unavoidably public: keep test names, test-plan rows and code comments to what the behaviour must be, not a recipe for the fault. The owner's approval covers the public PR while its head is the reviewed commit. If the branch conflicts with main, before or after approval, bring it up to date in the private fork, have Fable review the result (rule 2; it counts as one of rule 4's loops) and ask the owner again. If CI fails, fix it on the public branch and push the same commits to the private fork: Fable reviews them there (rule 2), that review is one of rule 4's loops (if the five are spent, hand the failing PR to the owner), and the owner is asked again before merging. Merge with a merge commit once CI passes. After the merge, close the private fork's PR and ask the owner before publishing the advisory.

Last fresh-context review: 2026-12-06, on `main` at `a6d6548`: issues #44 to #56 and six private advisories.
