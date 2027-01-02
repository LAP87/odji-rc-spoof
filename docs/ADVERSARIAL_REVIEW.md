# Adversarial review and safety case — FPV RC3 Spoofer

**Date:** 2026-12-27 (historical review; product renamed/refactored 2027-01-01)
**Scope:** rooted DJI Goggles N3/G3 (`e3t_zv300`) + USB-HID radio (Bumblebee)
+ `fpv-rc3-spoof` (legacy id `neo2-rc-spoof`) → DUSS `0x01/0x02` (13 B) to
host `0x0e00` (Sparrow2/vt_gnd:0 `HIGH_TRA`) → DJI Neo 2 O4 (`neo2_n3` target).
Legacy `neo2-rc-*` flag/log filenames remain compatibility aliases.

## 0. Bottom line (adversarial conclusion)

**There is no “100% safe flight” method in this repo or in the current
evidence.** Any claim otherwise would be false. The only literally 100% safe
use of this work is **offline/bench with propellers removed and no motor arm
path**; even a powered grounded test can only be made “as safe as practical,”
not proven 100% safe against firmware/runtime faults.

The reason is structural, not just incomplete testing:

1. The stock Sparrow2 air path accepts **unauthenticated push**
   `0x01/0x02` to `0x0e00`; it has no cryptographic admission check.
2. There is **no dedicated arm/start-stop DUML command**; arm/CSC and
   Start/Stop are encoded in raw stick/button state. A wrong bit or stale
   frame can therefore be a motor command.
3. The stock `gfsk_stick_fwd` path has **no timeout/neutral frame**; if the
   goggles UI or mod dies, the aircraft’s behavior is not proven.
4. The spoof mod runs inside a large vendor UI (`dji_glasses`) and fakes
   `isRCTypeValid`, `getRcLinkStatus`, `getGfskState`, etc. Crash, hang, UI
   restart, multiple UI instances, cgroup throttling, or USB/HID loss can all
   break the assumption that a safe frame was delivered.
5. Physical isolation is the only hard guarantee: **props off** for bench, or
   an actual stock controller (RC-N3 / DJI Fly / real FPV RC3) for flight.
   No software kill on N3 is proven to stop motors mid-air.

Therefore this repo keeps **air injection off by default** (`neo2-rc-air`
must be explicitly created), clamps Manual to Normal unless
`neo2-rc-allow-manual` exists, and documents every remaining hazard.

## 1. Evidence ledger — what is proven vs assumed

| Claim | Status | Evidence | Adversarial objection / what could falsify it |
|---|---|---|---|
| Bumblebee HID descriptor/axis map | ✅ host live | `research/bumblebee-hid-live-alioth.md`; 24 buttons, 8 axes 0..2048; `tools/test_bumblebee_hid.py` | Different Bumblebee firmware/EdgeTX version could change descriptor/PID; mod now enforces VID/PID/name and should be re-checked after firmware update |
| EdgeTX profile `Neo2` channel/button map | ✅ host HID + profile loaded | Live host capture 2026-12-27: sticks, SB N/S/M, SF, all 12 buttons, combos, S1/S2 dials; `edgetx/model02.yml` | Profile was verified on host HID; radio screen “Internal RF = OFF” still should be checked visually on the unit; profile does not itself verify air behavior |
| 50 Hz injection | ✅ bench measurement, after cgroup fix | ~48–49 frames/s when UI PIDs moved to `/dev/cpuctl/cgroup.procs`; `findings/FINDINGS_LOG.md`/`research/neo2-rc-spoof-live.md` §6 | `duss_event_send` occasional outlier ~100 ms; jitter, UI cgroup, and N3 CPU load still affect timing; not re-measured with hardened code |
| DUSS `0x01/0x02` to `0x0e00` reaches Neo 2 OSD mode | ✅ live bench | flyc_state 6 Normal / 31 Sport / 0 Manual with `fswitch_selection_2_0=0x00`; props off, motors `b32=0` | Mode switching is not proof of stick air-axis mapping/directions or flight behavior; FC param write is global and must be restored to `0x07` |
| Roll/pitch/yaw air-axis mapping | ⚠️ pilot-visual only | 2026-12-31 cage props-on: pilot visually verified roll/pitch/yaw/throttle response; Normal/Sport attitude telemetry recorded in raw OSD, but not independently mapped axis-by-axis outdoors | Small cage and self-leveling mask small inversions; re-check one axis at a time in open area before Manual acro |
| Arm/Start/Stop/C1/C2/record/shutter bits | ⚠️ partial live | CSC start/stop Normal/Sport (props-off + cage); latching SF→C2 Manual start/stop cycles; arm guards; SW4 pause/RTH short press observed props-off; C1/record/shutter and UI customization bits not all live-verified | Button-bit changes can collide with arm/start-stop; test new bits props-off first; C1 Double still shows "Nothing" |
| Gimbal dial / 5th channel | ❌ unproven | `rc_core` puts CH7/CH8 into a single `aux` → ch4 of 13-byte frame; actual RC3 dial/air semantics unknown; `GimbalManager` is used only as DUSS client | Could be wrong channel/scale or separate gimbal command; P1/P2 both update one `g_aux` (last event wins) |
| C1/C2 customization in goggles | ❌ partial | Goggles show C1 Double = “Nothing”; RC3 button-config DUML `06/2E`/`06/8E` not spoofed | UI configuration only; does not by itself move aircraft; still blocks button UX validation |
| Failsafe on HID loss / stream stop / UI crash | ⚠️ partial | Default safe-neutral burst live: props-off B7 stopped motors; 2026-12-31 HID unplug log shows burst + stop air injection (aircraft not airborne). `neo2-rc-failsafe-release`, FC RTH/Signal Lost, in-flight HID loss and UI-crash failsafe remain unproven | One neutral burst may not equal RTH/land/hover; handoff was not actually triggered because flag was absent; keep physical battery cutoff and test before relying on it |
| Motion 3 / dual-controller fallback | ❌ unproven/conflicting | 2026-12-31 with Motion 3 + spoof active: CSC/AssistedTakeoff started motors but no lift; after Bumblebee USB unplug, Motion 3 took over (pilot-observed). `neo2-rc-handoff` code path was not active (`neo2-rc-handoff` flag absent) | DJI supports one controlling RC at a time; dual GFSK/HIGH_TRA streams can conflict. Keep Motion 3 off while flying Bumblebee; test handoff props-off/cage with flag enabled |
| Hardened source behavior | ✅ live-tested through `0.7.0` (build11) | `sh src/test_host.sh` passes; NDK build succeeds; N3 fw1300 + Neo 2: props-off bench, cage Normal/Sport, HID unplug, latching SF/C2, arm guards. `1.0.0-product` (build13) adds truthful link-offline + auto C2/SF with allow-manual, built/host-tested, staged for deploy | `1.0.0-product` is not yet live-tested; `0.7.0` required separate `neo2-rc-buttons` for Manual SF. Re-test after every firmware/mod change |

## 2. Cross-examination of our own work — bugs found and fixed here

These are concrete issues found by adversarial re-reading of the previous
`0.2.0-sparrow` code; fixes are in `src/` and covered by `src/test_rc_core.c`
where applicable.

1. **Failsafe kept last flight mode.** Old `rc_core_update()` had
   `out->mode = failsafe ? c->mode_stable : c->mode_stable;` — a no-op. If
   HID dropped while SB was Manual, the neutral frame still carried Manual
   mode bits. **Fixed:** failsafe forces `RC_MODE_NORMAL`; test asserts
   Manual→failsafe produces Normal.
2. **Stale stick state after reconnect.** Old `rc_core_set_link(0)` only set
   `link_ok=0`; `have_feed`, raw axes and mode remained. On reconnect before
   fresh evdev events, failsafe could clear using the old deflected axes.
   **Fixed:** link loss clears raw/has/have_feed/mode/arm state; reconnect
   stays failsafe until a fresh event arrives; neutral defaults for missing
   axes; test covers stale roll cleared and mode Normal.
3. **Arm could engage on first sample.** `arm_prev` initialized to 0; if SF
   was held ON at boot, the first sample looked like a rising edge and set
   `armed=1` (local state; not currently sent to air). **Fixed:** first
   sample captures held switch without arming; arming requires off→on,
   throttle low, not failsafe; test covers SF held ON at boot.
4. **HID button mask alias.** `key_to_mask()` mapped `0x2c0` (HID button 17)
   to `1 << 15`, colliding with `0x13f` (HID button 16). **Fixed:** moved to
   `rc_key_to_mask()` with bits 16..23 for `0x2c0..0x2c7`; tests cover
   `0x13f`, `0x2c0`, `0x2c7`, out-of-range codes.
5. **False “injection started” log.** Old worker set `g_injected=1` even if
   `inject_stick()` returned `-1` (GimbalManager client not ready). **Fixed:**
   only logs/starts on `ret==0`; failed sends do not claim active injection.
6. **Neutral on HID loss reused last mode and sent one frame.** **Fixed:**
   `inject_safe_neutral()` sends 5 frames at 20 ms spacing with mode Normal
   and throttle low; used for HID loss, air-flag removal and spoof/kill
   disable. NOTE: this is built/host-tested only, not live-tested yet.
7. **No air-enable gate.** Old mod injected to `0x0e00` whenever the single
   spoof flag existed. **Fixed:** identity spoof (`neo2-rc-spoof-spoof`) is
   separate from air injection; hardened mod requires `neo2-rc-air` as well.
   Forgetting the air flag leaves only UI identity spoof active (no air
   frames) — fail-closed.
8. **No Manual gate.** Old mod forwarded SB Manual whenever spoof was active.
   **Fixed:** hardened mod clamps Manual→Normal unless
   `neo2-rc-allow-manual` exists. This mirrors workplan S10; remove the flag
   after Manual tests.
9. **Weak device allowlist.** Old `open_bumblebee()` accepted any evdev name
   containing `Bumblebee`. **Fixed:** also requires `EVIOCGID` vendor
   `0x1209` product `0x4f54`; skips all goggle event0..3.
10. **EOF not handled.** Added `nr==0` close path; HID loss then clears
    state and triggers safe-neutral burst.
11. **README/mod metadata drift.** Old README claimed SpecialManager UI
    injection; hardened README/mod.json describe the actual `0x0e00` air path
    and new flags.
12. **`rc_build_neutral_payload()` is UI-neutral (all 5 channels at 1024),
    not air failsafe.** Air failsafe uses mode Normal + throttle low
    (364) via `inject_safe_neutral()`; docs now distinguish them.
13. **State path mismatch.** Repo default `/data/local/tmp/odji` did not match
    the live `/data/local/odji` override used because ADB `su` cannot traverse
    `/data/local/tmp/odji`. Hardened source supports `-DN2_STATE_DIR=...`;
    deployment must pick one consistent path.
14. **`mod.json` version/note updated** to `0.3.0-hardened`; binary build
    output is not committed as “verified” — it is an untested snapshot build.
15. **Hard-coded controller/target assumptions:** old code hardcoded
    `Bumblebee`, VID/PID, axis roles, DUSS host `0x0e00`, stick mode 3 and
    mode bytes 1/2/3. **Fixed:** optional strict `neo2-rc.conf` profile
    (`src/rc_profile.c/h`) selects controller VID/PID/name, axis map,
    threshold/deadband/invert, payload mode map, DUSS host, backend and
    identity. Unknown/malformed keys fail closed (spoof/air disabled). Safety
    flags remain hard-coded and cannot be bypassed by profile. See
    `docs/ARCHITECTURE.md` and `profiles/README.md`.
16. **Profile file is not an auth boundary:** it can point the mod at another
    host/bytes only if someone deliberately edits it; keep the state dir
    controlled, remove test profiles/flags after sessions, and never load
    profiles from untrusted locations.
17. **C2 mid/stop on Manual→Normal/Sport mode change (fixed in 1.3.1):**
    `buttons_update()` cleared C2 whenever `mode_manual` became false, so
    switching SB out of Manual while SF stayed armed emitted the Normal mode
    bits together with `S10` C2 mid (`0x40`, stop) in the same frame. A live
    G3 flight reproduced this: the aircraft leveled in Normal and then fell
    from ~30 m after motor stop; it survived thanks to soft ground. **Fixed:**
    pure `rc_c2_update()`/`rc_c2_state_t` in `rc_core` latches C2 down only on
    an SF off→on edge in Manual, then holds it down across all SB mode changes
    while SF remains armed; only SF off/disarm, HID loss, kill or disable
    forces C2 mid. Arming in Normal then switching to Manual still cannot
    start. Regression test: `test_c2_latched_across_mode_change`.
18. **HID-loss fallback changed to explicit RTH (1.3.2, host-tested only):**
    the old default safe-neutral burst set Normal + throttle low + C2 mid and
    could stop the motors/fall instead of returning home. **Fixed:** default
    HID-loss fallback now sends `rc_build_rth_payload_ex()` for ~2.5 s:
    centered sticks, Normal mode, Pause/RTH long-press bit7 held, and C2 down preserved
    if it was latched before HID loss (so Manual flight is not motor-stopped);
    it then sends release frames and stops injection. `rth_fallback=0` or
    legacy `neo2-rc-safe-neutral` restores the old safe-neutral burst;
    kill/air-off/spoof-disable still safe-neutral; `failsafe_release` skips
    all fallback. **Not live-verified:** props-off/ground tests only cover
    injected frames/logging; FC RTH acceptance needs GNSS lock/Home Point,
    separation/altitude from home and Signal Lost Action=RTH in a controlled
    flight. Regression test: `test_rth_payload`.
19. **Pre-test audit gaps fixed in 1.3.3:**
    - **Safe-neutral omitted S13 idle bits when buttons/air/spoof were off:**
      on TG builds `inject_safe_neutral()` only set C2 mid/S11 idle when
      `buttons_active()` was true, so kill/air-off/spoof-off could emit C2 up
      (`S10=0`) and `S11=0` instead of C2 mid/idle. **Fixed:** always apply
      C2 mid/S11 idle for `buttons.layout=rc3_s13` targets.
    - **Stale aux dial across HID loss:** `g_aux` was not cleared with the
      other inputs; a reconnect plus non-aux stick event could send the old
      dial value. **Fixed:** clear `g_aux` while `fd < 0`.
    - **Early startup/reconnect frame:** previously air injection sent a
      failsafe Normal/throttle-low/C2-mid frame as soon as the evdev fd opened,
      before any fresh HID events (at process start or after a HID-loss/RTH
      fallback); during RTH or UI restart this could cancel RTH or stop motors.
      **Fixed:** air injection starts paused until `prev.valid` (fresh input)
      on startup and after every HID loss; logs waiting/enabled.
    - **Missing arm axis treated as observed off:** evdev may not emit held
      axes on open; the first update with no arm-axis value set `arm_prev=0`,
      so a later first SF-high event could look like off→on. **Fixed:**
      `rc_core_update()` keeps `arm_prev=-1` until the arm axis is actually
      present; regression test `test_arm_requires_observed_sf_off`.
    - **RTH send failure/exit handling:** `inject_rth_fallback()` now counts
      accepted frames (returns failure instead of logging a false “sent”) and
      checks `g_run` during release.
    - **Handoff clear on TG builds:** handoff used to check only the legacy
      `neo2-rc-spoof-spoof` file, so on TG it either never cleared or cleared
      immediately depending on that file's presence. **Fixed:** clear when
      `spoof_flag_present()` becomes false (enabled off or kill).
20. **Remaining pre-flight risks (not fixed in 1.3.3):** RTH bit7 long-press
    semantics and 2.5 s hold are protocol-derived/host-tested but not
    live-verified; the HID-loss fallback blocks the worker for ~2.5 s so a
    reconnect during the hold is handled after the burst (fresh input is then
    still required); SW4 long-press maps to bit7 after 600 ms (assumed
    Pause/RTH long); Manual↔Normal in flight still changes self-leveling and
    throttle response even though C2 no longer stops motors; a hung evdev fd
    that never errors/EOF cannot be distinguished from a quiet controller (no
    event-timeout failsafe); UI/tg live setting changes can alter behavior
    mid-flight; RTH acceptance cannot be proven props-off on the ground (GNSS/
    Home Point/altitude/separation required). Keep physical battery cutoff and
    test frame/log behavior props-off, then RTH only in controlled low-altitude
    flight with GPS lock.

## 3. Residual hazards and what is still not fixed (important)

| Hazard | Why it matters | Current mitigation / status |
|---|---|---|
| UI/worker crash or hang | No neutral frame if `dji_glasses` dies; aircraft failsafe unproven | Not fixed; no independent service watchdog; research-only flights need physical battery cutoff and observer; test failsafe before relying on it |
| `getRcLinkStatus`/`setRCLinkStatus`/`getGfskState` hooks report synthetic connected state while HID is open | Goggles UI shows connected/100 % while spoof is active even though the RF link is synthetic; could mask link-loss diagnosis | `1.0.0-product` gates this on actual Bumblebee evdev open (`g_hid_online`): HID loss reports link 0, Gfsk 0, signal 0 and stops local UI injection, so UI shows offline; still synthetic 100 % while HID is open, and live cage verification is pending |
| `force_identity()` writes hardcoded offset `+0x12c` | Firmware-specific N3 0900/1000; another firmware could corrupt UI state or fail silently | Documented; verify against target firmware/hash before deploy |
| GimbalManager client pointer | Single UI instance required; multiple UIs cause no frames; client can disappear | Documented; verify single `dji_glasses`; injection failure is logged/counted but no automatic fallback |
| Global FC `fswitch_selection_2_0` | Setting `0x00` changes stock Manual mode selection; affects stock controller/UI assumptions if device is returned to stock | Current Manual research rig keeps `0x00` permanently and verifies readback (`00 28 66 5b fd 00`); restore `0x07` before stock/non-Manual handover. Boot routine auto-writes/verifies `0x00` |
| Profile held buttons at boot | EdgeTX TOGGLE function switches can toggle on first physical transition after boot; button injection could phantom-press START/C1 | Button bits are now live-tested for SF/C2 start-stop and props-off SW4; keep `neo2-rc-air`/buttons off for unrelated bench work and verify no held switches |
| No slew limiting | Sudden stick/mode edges can be harsh | `rc_core` clamps ranges and debounces mode 80 ms; no slew cap currently; consider adding before any flight work |
| Unbounded log | `/data/local/tmp/odji/neo2-rc-spoof.log` grows forever | Not fixed; rotate/trim or bounded logger before long sessions |
| `duss_event_send` timing | Occasional ~100 ms outlier; cgroup 10% quota caps ~10 Hz | Move UI PIDs to `/dev/cpuctl/cgroup.procs`; measure with hardened build |
| `rc-kill` accessibility | File-only kill may be hard to touch if ADB is gone/host mode drops ADB; UI may be frozen | Keep physical Bumblebee unplug/aircraft battery disconnect/physical power button as last resort; on-screen/physical kill not implemented/proven |
| Unauthenticated `0x0e00` push | Any code in goggle service domain could send stick/arm frames; no RF authentication | Research-only; restrict flags/kill files; never run untrusted code while armed; props off |
| C1/C2 config + button bits | RC Bridge/S13 button mapping is used live for SF/C2/SW4, but no stock RC3 capture; C1 Double/UI config is not spoofed | `0.8.0` enables C2/SF/buttons automatically when `allow-manual` is set; test new button functions props-off first; C1 Double shows "Nothing" |
| Profile/RF off verification | `radio.yml internalModule` remains CROSSFIRE globally; profile sets `moduleData[0].type=TYPE_NONE` | Verify on radio UI that Internal RF shows OFF for profile `Neo2`; do not switch to model00/01 and assume off |

## 4. “100% safe ways to do this” — ranked options

### Option A — 100% safe: offline / simulator only (recommended default)

- Bumblebee → USB-HID → `tools/bumblebee_hid.py` / `rc_core` host tests /
  desktop simulator. No goggles, no aircraft, no RF, no air injection.
- Even if every line of code is wrong, motors cannot spin because there is no
  motor/aircraft path. This is the only strictly 100% safe “do this” mode.

### Option B — 100% safe: goggles UI identity/observer, air injection off

- On rooted N3/G3: install loader/mod, create **only**
  `neo2-rc-spoof-spoof` (do **not** create `neo2-rc-air`; optionally do not
  even connect Neo 2).
- Verify profile/RF off, RC3 identity, UI pages, C1/C2 settings, logs; no
  `0x01/0x02` frames go to `0x0e00` because `air_active()` is false.
- Keep props off anyway (defense in depth). No aircraft control path is
  active.

### Option C — “as safe as practical” grounded test, still not 100%

- Props removed, aircraft restrained; motor outputs physically unable to
  spin; battery connected only for OSD/telemetry observation; explicit
  `neo2-rc-air` flag; **`neo2-rc-allow-manual` absent** (Normal/Sport only)
  until Mode gate passes; one axis at a time; physical battery cutoff ready;
  N3 battery charged, audio muted, single UI; restore FC param after.
- Allowed for Gate B4/B5 evidence with props off; still not 100% against a
  firmware bug, wrong axis bit, UI hang, or unexpected arm bit.
- Never touch `neo2-rc-allow-manual` with props on; never send arm/start
  patterns until Gate 3.

### Option D — Flight: NO-GO until all evidence gates pass

No software-only combination is 100% safe for flight. If real flight is the
goal, **use a stock controller (RC-N3 + DJI Fly or a real FPV RC3)** unless the
project explicitly accepts experimental risk after all gates below have
recorded evidence. Even with gates, keep physical battery cutoff and a safety
observer; do not rely on `rc-kill` or neutral frames alone.

## 5. Gates required before any future air work (not yet all passed)

- **G0 (offline, done):** host parser/core tests + payload golden tests.
- **G1 (partly done):** rooted goggles + Bumblebee enumerate; strict device
  allowlist; single UI; cgroup fix; hardened mod live-validated props off.
- **G2 (not complete):** stock RC3 capture or equivalent evidence for all
  button/mode/arm bits; decode `0x01/0x02` bytes 9–12 and `0x06/0x05` flags;
  unit tests for every bit; no arm/start button bits sent.
- **G3 (not started in this snapshot):** motors disabled/blocked or
  restrained; deliberate arm/start-stop only after safety lead sign-off;
  verify stop sequence, HID loss, mod kill, UI crash/hang, watchdog, physical
  cutoff, and aircraft failsafe behavior with props off.
- **G4 (not started):** controlled flight test only after G0–G3 pass and
  documented sign-off; otherwise no-go.

## 6. Safe-by-construction checklist for every bench session

1. Props off; aircraft battery disconnected unless OSD/telemetry test needs
   it; motor path physically blocked/observed.
2. Confirm only **one** `dji_glasses` PID; confirm N3 UI PID is in full CPU
   cgroup (`/dev/cpuctl/cgroup.procs`), not `sys_perf`.
3. Confirm `/vendor/mod_neo2_rc_spoof.so` backup md5 and `/vendor` `ro`;
   do not create new `/vendor/tg_*` files or modify them.
4. Confirm N3 audio muted (`mod_sounds` / sounds.mode=all); keep N3 awake;
   keep battery tests short.
5. Check flags: default **no** `neo2-rc-air`; only add it for a specific
   props-off air-path test; keep `neo2-rc-allow-manual` absent unless the
   test is explicitly Mode-gate with props off. Confirm `rc-kill` path ready.
6. Start with SF off/up, SB up/away from Manual, throttle low, sticks
   centered; verify state log shows `fs=0 valid=1 mode=0`.
7. After test: remove `neo2-rc-air` and `neo2-rc-allow-manual`, trigger
   `rc-kill`, restore `/vendor` original mod, restore FC
   `fswitch_selection_2_0=0x07` + readback, remove test files/hooks/agent,
   verify `/vendor/tg_*` count unchanged.
8. Write down anything that deviated from this checklist; do not fly on
   unrecorded deviations.
