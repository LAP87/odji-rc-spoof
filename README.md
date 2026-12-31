# odji-rc-spoof

Standalone research snapshot for the **DJI Goggles N3/G3 + Jumper Bumblebee
USB-HID → FPV Remote Controller 3 (`rc171`) spoof → Neo 2 O4 stick/mode path**.

**Status: bench-only research. Hardened code is built and host-tested, but is
NOT yet live-tested on goggles/aircraft. It is NOT flight-safe.** Read
[`docs/ADVERSARIAL_REVIEW.md`](docs/ADVERSARIAL_REVIEW.md) and
[`docs/SAFETY.md`](docs/SAFETY.md) before touching hardware.

![Bumblebee → Neo 2 photo map](images/bumblebee_neo2_photo_map_en.png)

## What this repo is

- **`src/`** — the `neo2-rc-spoof` LD_PRELOAD mod for `dji_glasses` plus the
  pure-C `rc_core` mapper/FSM, host tests and standalone build script.
- **`edgetx/`** — Bumblebee EdgeTX 2.12.2 profile `Neo2` (internal RF off),
  channel/button/combos map and a reference `radio.yml`.
- **`profiles/`** — config-driven controller/target profiles (`neo2-rc.conf`)
  and templates for other ELRS/EdgeTX USB-HID radios, other drones/goggles.
  Runtime safety flags cannot be bypassed by a profile; malformed profile
  fails closed.
- **`docs/ARCHITECTURE.md`** — extension points for new controllers,
  goggles, drones and payload codecs.
- **`docs/NEW_TARGET_MAPPING.md`** — step-by-step runbook for mapping a new
  drone/goggles/controller with evidence template.
- **`docs/OPEN_DJI_HINTS.md`** — index of relevant OpenDJI findings/tools and
  grep seeds for each protocol/telemetry question.
- **`tools/`** — host-side Bumblebee HID capture parser and tests.
- **`docs/`** — adversarial review, safety case, gate checklist, flexible
  architecture / adapter guide.
- **`research/`** — live findings, workplan and Bumblebee capture notes.
- **`images/`** — annotated Bumblebee map (photo-based English map plus
  vector map).

## What was live-verified (2026-12-27, props off, unarmed)

- Bumblebee USB HID appears as `OpenTX Jumper Bumblebee Joystick`:
  CH1=roll, CH2=pitch, CH3=throttle, CH4=yaw, CH5=SF arm switch,
  CH6=SB 3-position mode switch, CH7/CH8=P1/P2 scroll dials.
- EdgeTX profile `Neo2`: internal RF off (`moduleData[0].type = TYPE_NONE`),
  named channels, 15 HID buttons/combos. Verified on host HID: sticks, SB
  Normal/Sport/Manual, SF, all button channels, combos, and both scroll dials.
- DUSS `0x01/0x02` (13-byte stick frame) sent to host **`0x0e00`**
  (Sparrow2/vt_gnd:0 `HIGH_TRA`) changes Neo 2 OSD flight mode:
  `payload[12] bits 2..3 = 2` Normal (flyc_state 6), `3` Sport (31),
  `1` Manual (0) — Manual required FC `fswitch_selection_2_0 = 0x00`
  (restored to `0x07` after tests).
- UI started outside the 10% `sys_perf` cgroup measured ~48–49 frames/s
  (50 Hz loop). Starting UI from `sys_perf` caps it at ~10–12 Hz.

## Not yet proven — do not treat as safe for flight

- Air-axis ordering/directions for roll/pitch/yaw (throttle/UI path was
  observed; full O4 air mapping needs Gate B4).
- Arm/Start/Stop, C1/C2, record/shutter, and gimbal-dial bits in the air frame.
- Aircraft failsafe when the frame stream stops / UI dies / HID unplugs.
- `C1/C2` button-configuration DUML (`06/2E`/`06/8E`) in goggles.
- Any “100% safe flight” claim: **impossible with current evidence**;
  software-only kill is not proven, no dedicated arm DUML exists, and the
  stock air path accepts unauthenticated `0x01/0x02` push frames.

## Hardened mod flags (state dir `/data/local/tmp/odji/` by default)

The hardened mod is **fail-closed by default**:

| File in state dir | Purpose |
|---|---|
| `neo2-rc-spoof-spoof` | Enable RC3 identity/UI spoof (`rc171`). No air frames without it. |
| `neo2-rc-air` | **Required in addition** to send `0x01/0x02` to host `0x0e00`. Absent = no aircraft stick/mode injection. |
| `neo2-rc-allow-manual` | Allow Manual mode value `1`. Absent = Manual is clamped to Normal. **Also auto-enables the C2/SF and button-bit path** (same as `neo2-rc-buttons`), so SF start/stop works in Manual without a second flag. |
| `neo2-rc-buttons` | **Gate 3 bench / Normal+Sport only.** Enable mode-3 S13 button bits: SW1=C1, SW3 photo/start (short=bit0, long>=600ms=bit5), SW4 pause/stop (short=bit4, long>=600ms=bit7). C2 (`S10` bits7-6) is driven by the latching **SF/ARM** switch: mid `0x40` = stop, down `0x80` = start/run. SF must be cycled off→on with throttle low while already in Manual; arming in Normal then switching to Manual does not start; HID loss/kill/flag removal forces C2 mid. SW2 is unused (Bumblebee SW1–SW4 are momentary clicky buttons, not the real RC3 3-position C2 switch). Absent = zero button bytes unless `neo2-rc-allow-manual` is present. |
| `rc-kill` | Immediate disable: force Normal/throttle-low safe-neutral burst, stop air injection. |
| `neo2-rc-failsafe-release` | **Cage/RTH test only.** On HID loss stop air injection immediately *without* the safe-neutral burst, so the FC sees RC stream loss and its own failsafe (RTH/Hover/Landing per goggles Signal Lost Action) can be tested. Default absent = existing safe-neutral burst. |
| `neo2-rc-handoff` | **Bench/cage test only; untested in flight.** On Bumblebee HID loss stop air/UI injection *without* a safe-neutral burst and release the RC3 identity/link/fake-signal hooks (`rc_link=0`, cached RC type reset to unknown) so stock goggles detection can fall back to a real paired controller such as Motion 3. Latched until the spoof flag is removed/re-added or `dji_glasses` restarts. Configure FC failsafe (Signal Lost Action) as fallback; dual-controller arbitration is unverified. |
| `neo2-rc.conf` | Optional strict profile (VID/PID/name, axes, payload mode map, backend, identity). Invalid profile = fail closed. |
| `neo2-rc-spoof.log` / `.state` | Status/log (log is still append-only in this snapshot). |

Safety hardening added in this snapshot:

- HID loss/kill/spoof-disable sends a short safe-neutral burst in **Normal**
  with throttle low (not the previous Manual mode). Opt-in `neo2-rc-handoff`
  instead skips the burst and releases spoof hooks for a real controller;
  test props-off/cage first.
- HID link loss clears inputs; reconnect cannot reuse stale stick deflections
  and stays fail-safe until fresh events arrive.
- Initial SF state is captured without arming; arming requires off→on with
  throttle low and no failsafe.
- Strict Bumblebee allowlist: `VID 0x1209`, `PID 0x4f54`, name contains
  `Bumblebee`.
- Button mask no longer aliases HID button 16 (`0x13f`) and 17 (`0x2c0`).
- `air injection started` is logged only after a successful `duss_event_send`.

See [`docs/ADVERSARIAL_REVIEW.md`](docs/ADVERSARIAL_REVIEW.md) for the complete
list, remaining risks, and the ranked “safe ways to do this”.

## Quick host checks

```sh
sh src/test_host.sh
python3 -m pytest tools/test_bumblebee_hid.py   # if pytest available
OUT=../build sh src/build.sh                    # needs NDK aarch64-linux-android28-clang
```

## Deploy notes (do not skip)

- **Single `dji_glasses` instance** is required; extra old UI instances leave
  GimbalManager client unresolved and no frames are sent.
- If launching UI from a `sys_perf`/DCS hook, move the `dji_glasses` PID to
  `/dev/cpuctl/cgroup.procs` (full CPU) or injection is capped at ~10 Hz.
- `N2_STATE_DIR` can be overridden at compile time (`-DN2_STATE_DIR=...`);
  the repo default is `/data/local/tmp/odji`. On the live N3 test,
  `/data/local/odji` was used because ADB `su` could not traverse
  `/data/local/tmp/odji`; keep deployment and state paths consistent.
- Keep `/vendor` read-only after restoring the original mod; backup the
  original `mod_neo2_rc_spoof.so` before any overwrite.
- Keep N3 audio muted (`mod_sounds.so` / sounds.mode=all) and restore FC
  `fswitch_selection_2_0=0x07` after any Manual bench test.

## License / attribution

MIT for original code (`LICENSE`, `NOTICE`). No DJI vendor binaries or source
are included. Product photos in the annotated map are from Jumper's public
Bumblebee product/manual pages, used for identification/annotation only; see
`images/README.md`.
