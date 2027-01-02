# Safety rules and gate checklist — FPV RC3 Spoofer

**Read this before touching goggles or aircraft.** This project is rooted
research on software-only spoofing of a DJI FPV Remote Controller 3 via
goggles. It has been live-tested on N3 fw1300 + Neo 2 (props-off bench and a
small props-on cage) and on N3 fw1500 (target `neo2_n3`) through Tinkerglass,
but it is not approved as a general flight solution and no software-only method
here can be called 100% safe for flight (see `ADVERSARIAL_REVIEW.md`).

## Hard rules

- **Props off** for all bench work. No motor arm/start; no arm/start/CSC
  patterns injected. Do not create/use button-bit injection until Gate 3
  evidence exists.
- **Air injection is off by default.** Hardened mod sends no frames to
  `0x0e00` unless `neo2-rc-air` exists in the state dir. Keep it absent for
  identity/UI/observer work.
- **Manual is clamped to Normal by default.** Only create
  `neo2-rc-allow-manual` deliberately; with Manual also verify FC
  `fswitch_selection_2_0=0x00` (`0x03/F8` readback `00 28 66 5b fd 00`) and
  know how to restore `0x07`. In `0.8.0-manualflight` allow-manual also enables
  C2/SF button bits; in `0.7.0` the separate `neo2-rc-buttons` flag is needed.
  Keep Motion 3 off while flying with Bumblebee (simultaneous controllers
  prevented lift in the 2026-12-31 test).
- **Profile/target files are not a safety bypass:** the controller profile
  (`neo2-rc.conf` legacy filename) and target profile (`targets/<id>.conf`)
  can remap/select the target but cannot enable air/Manual or bypass
  `rc-kill` or the air/manual gates (Tinkerglass config or legacy flag files).
  Malformed controller profile, malformed/missing target or unknown keys fail
  closed. Use `profiles/templates/observer_only_generic_hid.conf`
  (`backend=none`, `identity=none`) for new-controller bring-up; new targets
  stay observer-only until verified props-off.
- **Never rely on software kill for flight.** `rc-kill` / neutral frames are
  not proven to stop motors; physical aircraft battery disconnect/power button
  is the last-resort stop. Keep physical cutoff ready on any powered test.
- **Single `dji_glasses` instance**; move UI PIDs to
  `/dev/cpuctl/cgroup.procs` after launch from service/sys_perf hooks.
- **N3 hygiene:** mute all sounds (`mod_sounds.so` / sounds.mode=all), keep
  N3 awake/charged, keep tests short (low battery), only touch N3 when no
  other OpenCode session holds it, and clean up hooks, agent daemon, DCS
  files, test flags/state/logs when done.
- **Do not overwrite/delete `/vendor/tg_*`**; back up any pre-existing vendor
  mod (legacy `mod_neo2_rc_spoof.so` or Tinkerglass install) and restore it;
  leave `/vendor` read-only.
- **FC parameters:** the current Manual research rig deliberately keeps
  `fswitch_selection_2_0=0x00` (verified by boot routine); restore `0x07`
  (read back via `0x03/F8`) only when returning to stock/non-Manual use.
  Keep `fpv_mode_type_0=0x00`, `manual_limit_enable_0=0x01` unless a test
  explicitly says otherwise.
- **No hardware modification**, no extra receiver/FC inside Neo 2, no
  soldering; only software on goggles and Bumblebee USB HID/EdgeTX profile.

## Status snapshot (2026-12-31)

| Area | Status | Notes |
|---|---|---|
| Offline rc_core / payload host tests | ✅ | `src/test_host.sh`; includes adversarial fixes |
| Bumblebee HID + EdgeTX profile | ✅ host | Profile `Neo2`, RF off; all sticks/buttons/combos/dials verified on host HID |
| Hardened mod live validation | ✅ through `0.7.0` (build11) | Props-off bench + cage props-on Normal/Sport on N3 fw1300/Neo 2; `0.8.0-manualflight` built/host-tested, staged for deploy |
| Mode switch over O4 | ✅ live | Normal/Sport/Manual OSD verified; Manual requires `fswitch=0x00`; cage Normal/Sport flown |
| Stick axes/directions on O4 | ⚠️ pilot-visual | User visually witnessed directions in cage; not independently log-mapped axis-by-axis outdoors |
| Arm/Start/Stop/CSC/SF/buttons | ⚠️ partial live | Normal/Sport CSC start/stop; SF/C2 latching start/stop props-off; arm guards; SW4 pause/RTH props-off observed; C1/record/customization bits still partial |
| Gimbal dial over O4 | ❌ | CH7/CH8 mapped to single aux; air semantics unknown |
| Failsafe on HID loss/UI crash/stop | ⚠️ partial | `1.3.2` default HID-loss fallback holds RC3 Pause/RTH long-press bit7 ~2.5 s with centered sticks/Normal/C2 preserved (host-tested only); old safe-neutral burst stopped motors props-off; `failsafe-release`, in-flight HID loss, RTH acceptance and UI-crash failsafe unproven |
| Motion 3 handoff / dual controller | ❌ | `neo2-rc-handoff` flag was absent during the 2026-12-31 unplug test (default burst ran); both controllers active prevented lift; do not fly with both |
| Product package / boot / keep-awake | ⚠️ built, staged | `product/` v1.0.0: host install/uninstall, backups, USB-only root ADB (TCP ADB disabled), watchdog service, forced otg_state + shutdown marker, auto fswitch=0x00; still uses exploit DCS/sys_perf bootstrap; not live-deployed/verified yet |
| UI link/signal truthfulness | ⚠️ code change, not live-tested | `1.0.0-product` reports RC link/signal offline on HID loss and stops local UI injection; while HID is open connected/100 % is synthetic; verify in cage |
| Flight safety | ⚠️ research only | Small cage/outdoor low-risk research with physical battery cutoff; not approved as a general/consumer flight solution |

## “100% safe” options

1. **Offline/simulator only** — Bumblebee → host parser/core/simulator; no
   aircraft path. Literally safe.
2. **Goggles UI identity/observer only** — create `neo2-rc-spoof-spoof` but
   **not** `neo2-rc-air`; props off. No air frames leave the mod.
3. **Grounded experimental test** — props off + motors blocked/restrained +
   physical battery cutoff; explicit flags; still not 100% against firmware
   bugs. Only for Gate B4/B5 evidence.
4. **Flight** — only as explicit-risk research with physical cutoff, observer
   and open area after failsafe/RTH/handoff validation; otherwise use RC-N3/DJI
   Fly or a real FPV RC3.

## End-of-session cleanup checklist

1. Remove `neo2-rc-air`, `neo2-rc-allow-manual`, `neo2-rc-buttons`,
   `neo2-rc-handoff`, `neo2-rc-failsafe-release`, `neo2-rc-safe-neutral`;
   touch `rc-kill`; stop air injection; verify log shows neutral/stop.
2. Restore `/vendor/mod_neo2_rc_spoof.so` original, md5 check, remount
   `/vendor` `ro`; verify `/vendor/tg_*` intact.
3. For stock/uninstall restore FC params and read back
   `fswitch_selection_2_0=0x07` (Manual research rig keeps `0x00`), etc.
4. Stop/remove any agent daemon, DCS/sys_perf hooks, temp flags/state/logs,
   test mods; confirm `hooks=0`; keep only mute-only `mod_sounds` UI if
   desired, single instance.
5. Ensure Bumblebee profile/backup remains intact; N3 left in known state.
6. Record findings and deviations in the repo docs before next session.
