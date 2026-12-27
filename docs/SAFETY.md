# Safety rules and gate checklist — `odji-rc-spoof`

**Read this before touching goggles or aircraft.** This project is bench
research on software-only spoofing of a DJI FPV RC3 via rooted goggles. It is
not approved for flight, and no software-only method here can be called 100%
safe for flight (see `ADVERSARIAL_REVIEW.md`).

## Hard rules

- **Props off** for all bench work. No motor arm/start; no arm/start/CSC
  patterns injected. Do not create/use button-bit injection until Gate 3
  evidence exists.
- **Air injection is off by default.** Hardened mod sends no frames to
  `0x0e00` unless `neo2-rc-air` exists in the state dir. Keep it absent for
  identity/UI/observer work.
- **Manual is clamped to Normal by default.** Only create
  `neo2-rc-allow-manual` for a props-off Manual mode test after confirming
  FC `fswitch_selection_2_0=0x00` and ability to restore `0x07`.
- **Profile file is not a safety bypass:** `neo2-rc.conf` can remap
  controller/target fields but cannot enable air/Manual or bypass `rc-kill`,
  `neo2-rc-air`, or `neo2-rc-allow-manual`. Malformed profile fails closed.
  Use `profiles/templates/observer_only_generic_hid.conf` (`backend=none`,
  `identity=none`) for new-controller bring-up.
- **Never rely on software kill for flight.** `rc-kill` / neutral frames are
  not proven to stop motors; physical aircraft battery disconnect/power button
  is the last-resort stop. Keep physical cutoff ready on any powered test.
- **Single `dji_glasses` instance**; move UI PIDs to
  `/dev/cpuctl/cgroup.procs` after launch from service/sys_perf hooks.
- **N3 hygiene:** mute all sounds (`mod_sounds.so` / sounds.mode=all), keep
  N3 awake/charged, keep tests short (low battery), only touch N3 when no
  other OpenCode session holds it, and clean up hooks, agent daemon, DCS
  files, test flags/state/logs when done.
- **Do not overwrite/delete `/vendor/tg_*`**; back up original
  `/vendor/mod_neo2_rc_spoof.so` and restore it; leave `/vendor` read-only.
- **Restore FC parameters after every test:** `fswitch_selection_2_0=0x07`
  (read back via `0x03/F8`), `fpv_mode_type_0=0x00`,
  `manual_limit_enable_0=0x01` unless a bench test explicitly says otherwise.
- **No hardware modification**, no extra receiver/FC inside Neo 2, no
  soldering; only software on goggles and Bumblebee USB HID/EdgeTX profile.

## Status snapshot (2026-12-27)

| Area | Status | Notes |
|---|---|---|
| Offline rc_core / payload host tests | ✅ | `src/test_host.sh`; includes adversarial fixes |
| Bumblebee HID + EdgeTX profile | ✅ host | Profile `Neo2`, RF off; all sticks/buttons/combos/dials verified on host HID |
| Hardened mod live validation | ⚠️ not yet | Built with NDK r27c; old `0.2.0` was live bench-tested; hardened `0.3.0` must be props-off tested before trusting |
| Mode switch over O4 | ✅ props off | Normal/Sport/Manual OSD verified with old code; FC `fswitch=0x00` then restored `0x07` |
| Stick axes/directions on O4 | ❌ | Needs props-off/motors-blocked Gate B4 |
| Arm/Start/Stop/C1/C2/REC bits | ❌ | No stock RC3 capture; button bits currently zero |
| Gimbal dial over O4 | ❌ | CH7/CH8 mapped to single aux; air semantics unknown |
| Failsafe on HID loss/UI crash/stop | ⚠️ partial | Old HID-loss neutral seen; hardened safe-neutral burst not live-tested; aircraft failsafe unproven |
| Flight safety | ⛔ NO-GO | Use stock controller for real flight |

## “100% safe” options

1. **Offline/simulator only** — Bumblebee → host parser/core/simulator; no
   aircraft path. Literally safe.
2. **Goggles UI identity/observer only** — create `neo2-rc-spoof-spoof` but
   **not** `neo2-rc-air`; props off. No air frames leave the mod.
3. **Grounded experimental test** — props off + motors blocked/restrained +
   physical battery cutoff; explicit flags; still not 100% against firmware
   bugs. Only for Gate B4/B5 evidence.
4. **Flight** — no-go until Gate 0–4 evidence and explicit risk acceptance;
   otherwise use RC-N3/DJI Fly or a real FPV RC3.

## End-of-session cleanup checklist

1. Remove `neo2-rc-air` and `neo2-rc-allow-manual`; touch `rc-kill`; stop air
   injection; verify log shows neutral/stop.
2. Restore `/vendor/mod_neo2_rc_spoof.so` original, md5 check, remount
   `/vendor` `ro`; verify `/vendor/tg_*` intact.
3. Restore FC params and read back (`fswitch_selection_2_0=0x07` etc).
4. Stop/remove any agent daemon, DCS/sys_perf hooks, temp flags/state/logs,
   test mods; confirm `hooks=0`; keep only mute-only `mod_sounds` UI if
   desired, single instance.
5. Ensure Bumblebee profile/backup remains intact; N3 left in known state.
6. Record findings and deviations in the repo docs before next session.
