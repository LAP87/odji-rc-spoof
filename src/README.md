# `fpv-rc3-spoof` mod — FPV RC3 Spoofer (`1.3.3`)

Strict **FPV Remote Controller 3** (`rc171`, type 6) identity spoofer and
13-byte S13 stick/mode injector for `dji_glasses` on rooted DJI goggles.
Public product/UI name: **FPV RC3 Spoofer**.

Also builds as a Tinkerglass preload mod (`-DN2_TG_MOD`, root `mod.json`):
`TG_MOD("fpv_rc3_spoof")` + `tg_mod_init()`. The first target profile is
`neo2_n3` (Neo 2 + Goggles N3 fw 01.00.1500); its identity offset is `0x134`
(legacy fw1300 target used `0x12c`). The existing N3 installation of the
previous `neo2_rc_spoof` 1.1.0 id is untouched until explicitly reinstalled.

`fpv_rc3_spoof.c` is an `LD_PRELOAD` mod for `dji_glasses` (Android/aarch64
bionic, API 28, NDK r27c) exporting `odji_mod_entry()` from `api.h` when built
without Tinkerglass. It is split into:

- `rc_core.c/h` — controller axes, mode/arm/failsafe FSM, S13 payload builder.
- `rc_profile.c/h` — strict controller profile from `neo2-rc.conf` (legacy
  state filename kept for compatibility): controller VID/PID/name/axes,
  thresholds/deadband/invert, `target.id`.
- `rc_target.c/h` + `targets/*.conf` — strict aircraft/goggles target profiles:
  identity string/type/offset, backend/DUSS host, payload mode map, button
  layout, Manual fswitch requirement. Built-ins `neo2_n3` and `neo2_g3`
  (verified) plus experimental/open `neo2_g2`; additional ids load from
  `/data/local/odji/targets/<id>.conf`. Unknown/invalid target fails closed
  (disables spoof/air).
- `fpv_rc3_spoof.c` — dji_glasses hooking, evdev reader, air/UI injector,
  status/logging. Legacy `N2_*` internal names and state filenames are kept so
  existing N3 flags/log tooling remain compatible.

Runtime safety gates cannot be bypassed by profiles: identity/enabled, air,
Manual allow, `rc-kill`; a controller profile may explicitly force safe
observer mode with `backend=none` / `identity=none`.

## Behavior (built-in `neo2_n3` target)

- Interposes RC identity getters to present **FPV RC3 (`rc171`, type 6)** while
  enabled, not killed, and not in handoff: `RCProductTypeManager::getRCType`
  (6), `isRCTypeValid` (1), `isStandardController` (0), and forces
  `updateRCInfo(6)`. Link/signal report connected/100 only while the configured
  HID evdev is actually open; on HID loss they report offline/0.
- Strictly reads Bumblebee evdev (`VID 0x1209`, `PID 0x4f54`, name contains
  `Bumblebee` by default; controller profile can remap):
  CH1 roll, CH2 pitch, CH3 throttle, CH4 yaw, CH5 SF arm, CH6 SB
  Normal/Sport/Manual, CH7/CH8 aux dials; 24 HID buttons via
  `rc_key_to_mask()`.
- **Air injection** sends 13-byte DUSS `0x01/0x02` to the target's DUSS host
  (default `0x0e00` via GimbalManager client) and requires identity + air
  gates. Target `neo2_n3` maps stick mode 3, Normal/Sport/Manual 2/3/1.
- **Manual** is clamped to Normal unless allowed; target
  `manual.fswitch_selection=0x00` requires FC `fswitch_selection_2_0=0x00`.
- On HID loss, default RTH fallback holds RC3 Pause/RTH long-press
  (`payload[12]` bit7) for 2.5 s with centered sticks, Normal mode and
  preserved C2 run state,
  releases it, then stops air/UI injection and reports truthful offline
  link/signal. `rth_fallback=0` / legacy `neo2-rc-safe-neutral` restores the
  old 5-frame safe-neutral burst (Normal, throttle low, C2 mid). Kill/disable,
  spoof-disable and air-off still send the safe-neutral burst; optional
  `failsafe_release` skips all fallback; `handoff` releases hooks.
- `rc_core` clears inputs on link loss, requires fresh events after reconnect,
  never arms from a held SF at boot, and uses an off→on SF edge with throttle
  low. Once C2 is latched DOWN (SF armed in Manual), it stays DOWN across
  Normal/Sport/Manual changes while SF remains armed; only SF off/disarm,
  HID loss, kill or disable forces C2 mid.

## State files (legacy names; default `/data/local/odji/`, override `-DN2_STATE_DIR=...`)

| File | Meaning |
|---|---|
| `neo2-rc-spoof-spoof` | Legacy non-TG identity/UI enable (TG uses config `enabled`) |
| `neo2-rc-air` | Legacy non-TG air enable (TG uses config `air`) |
| `neo2-rc-allow-manual` | Legacy Manual allow (TG uses config `manual`) |
| `neo2-rc-buttons` | Legacy button/C2 enable (TG uses config `buttons`) |
| `neo2-rc-safe-neutral` | Legacy opt-out: HID loss uses old safe-neutral burst instead of RTH fallback |
| `neo2-rc-failsafe-release` | Cage test: HID loss skips RTH fallback/safe-neutral burst |
| `neo2-rc-handoff` | Experimental HID-loss hook release toward real RC/Motion 3 |
| `rc-kill` | Kill/disable: safe-neutral burst + stop |
| `neo2-rc.conf` | Optional strict controller profile (`target.id` selects target) |
| `targets/<id>.conf` | Optional external target profile; built-in `neo2_n3` needs none |
| `neo2-rc-spoof.log` / `.state` | Diagnostic log / canonical state snapshot |

## Build / test

```sh
sh src/test_host.sh                         # gcc host tests (core + profile + target)
OUT=../build sh src/build.sh                # NDK aarch64-linux-android28-clang
# optional state path override:
# N2_STATE_DIR=/data/local/odji OUT=../build sh src/build.sh
```

Tinkerglass manifest: root `mod.json` (id `fpv_rc3_spoof`, name
`FPV RC3 Spoofer`, config `target` default `neo2_n3`, build includes
`rc_target.c`). Legacy standalone manifest: `src/mod.json`.

## Deployment notes

- The working N3 currently runs the old Tinkerglass mod id `neo2_rc_spoof`
  1.1.0; this rename/refactor is local/offline until deliberately installed.
- Install via Tinkerglass or legacy loader; keep `/vendor` read-only, back up
  any pre-existing vendor mod before overwrite; single `dji_glasses` instance.
- Keep `/data/local/odji` or compile `-DN2_STATE_DIR=/data/local/odji` for the
  live N3 layout (ADB `su` could not traverse `/data/local/tmp/odji`).
- Research/beta: Goggles N3 and Goggles 3 targets are verified working;
  Goggles 2 target is experimental/open. Keep physical battery cutoff,
  props-off/cage for new targets, and treat failsafe/RTH/handoff as unproven.
