# Flexible architecture — adding drones, goggles and ELRS controllers

See `NEW_TARGET_MAPPING.md` for the practical discovery/mapping runbook and
`OPEN_DJI_HINTS.md` for OpenDJI reference paths.

`odji-rc-spoof` is intentionally split into small replaceable layers. The
safety FSM is shared; **controller input**, **goggle identity**, **air
transport** and **payload byte map** are profile/adapter concerns.

```text
controller USB-HID/evdev (or future input adapter)
        │  profile: VID/PID/name + axis map + deadband/invert + aux axes
        ▼
   rc_core (pure C, host-tested)
        │  sticks + SB mode debounce + SF arm interlock + failsafe
        │  failsafe = NORMAL, throttle low; reconnect clears stale input
        ▼
   payload codec + target map (profile)
        │  payload.stick_mode, payload.mode.normal/sport/manual
        │  currently verifies Neo2 13-byte RC3-style frame only
        ▼
   air adapter (profile: backend, host id, identity)
        │  backend=duss_0e00 -> DUSS 0x01/0x02 to duss.host via GimbalManager
        │  identity=rc171 -> interpose RCProductTypeManager/RCConnectionHandler
        │  backend=none / identity=none -> safe observer/UI-only
        ▼
   runtime safety flags (hard-coded, cannot be bypassed by profile)
        └─ neo2-rc-spoof-spoof, neo2-rc-air, neo2-rc-allow-manual, rc-kill
```

## Layers and extension points

### 1. Input controller profile (`neo2-rc.conf`)

Currently the mod reads Linux evdev USB-HID directly (EdgeTX/OpenTX classic
USB joystick descriptor: 8 axes 0..2048, 24 buttons). Supported profile keys:

- `device.vid`, `device.pid`, `device.name` — strict allowlist; unknown
  devices are ignored.
- `axis.roll`, `axis.pitch`, `axis.throttle`, `axis.yaw`, `axis.arm`,
  `axis.mode`, `axis.aux1`, `axis.aux2` — evdev ABS codes `0..7`.
- `axis.arm_threshold`, `axis.mode_debounce_ms`, `axis.deadband`,
  `invert.*`.

**Adding another ELRS/EdgeTX controller** (e.g. Radiomaster Boxer/Pocket,
Jumper T-Pro/TX16S etc. in USB-HID joystick mode):

1. Put the controller in USB-HID joystick mode, run
   `python3 tools/probe_evdev.py` on a host (or capture `getevent -lt` on
   adb), note VID/PID/name/axes/button codes.
2. Copy `profiles/templates/observer_only_generic_hid.conf`, fill VID/PID/name
   and axis map, keep `backend=none`, `identity=none`.
3. Verify all axes/switches/buttons on host (`tools/bumblebee_hid.py` or
   evdev capture) with props off; then enable identity/air only after target
   verification.
4. If the controller is not USB-HID (e.g. CRSF serial/BT/ELRS RF module),
   a new **input backend** is needed (read serial/frames and fill the same
   `rc_config_t`/state); this repo does not implement that yet.

### 2. Core safety FSM (`src/rc_core.c/h`)

Shared across all targets; do not fork per drone:

- mode debounce (80 ms default), arm interlock (SF off→on + throttle low +
  not failsafe; first sample never arms), failsafe = Normal/throttle low,
  link loss clears all inputs and requires fresh events, no auto-arm.
- pure payload helpers (`rc_build_stick_payload_ex`) with profile-controlled
  mode bytes; host tests must pass for every target change.

### 3. Goggle / controller identity adapter

`identity=rc171` interposes `RCProductTypeManager`/`RCConnectionHandler`/
`GfskManager` offsets verified on N3 fw 0900/1000. That is **firmware
specific**. For Goggles 3 fw1400 or another build:

- do **not** assume the offsets (`force_identity` uses `+0x12c` state offset);
  re-derive symbols/offsets from that firmware build;
- add a new identity adapter keyed by profile (e.g. `identity=rc171_g3_1400`)
  and test UI-only (`backend=none`, `neo2-rc-air` absent) first;
- keep `identity=none` for observer-only bring-up.

### 4. Air transport + payload codec

Current verified target: **DJI Neo 2 + Goggles N3/Sparrow2** — 13-byte DUSS
`0x01/0x02` push to host `0x0e00`, `payload[9] bits2..4 = stick mode 3`,
`payload[12] bits2..3 = 2 Normal / 3 Sport / 1 Manual`.

For another DJI drone/goggle target:

1. Read `research/workplan.md` gates; capture stock controller frames with a
   real controller (or equivalent bench capture) before wiring buttons/arm.
2. Verify route/transport: which host/process receives `0x01/0x02` (or other
   message), whether auth/pairing is required, and which bytes map to modes,
   axes, arm/start, buttons, gimbal.
3. Add a new profile values/codec if layout differs; do not reuse Neo 2 mode
   numbers blindly. `payload.mode.*` can be adjusted in config for a verified
   target, but a new byte layout needs a new codec function + golden tests.
4. Keep the `neo2-rc-air` / kill flags and props-off gates; unverified targets
   must remain `backend=none` or `neo2-rc-air` absent.

### 5. Non-goals / not supported

- No RF/ELRS over-the-air emulation and no CRSF serial input backend yet.
- No DJI Fly/mobile/standard RC-N3/RC-N2/Motion controller spoofing.
- No bypass of the runtime safety flags via profile; config only selects
  mappings/adapters and fails closed on syntax/unknown keys.
- No claim of 100% safe flight for any target; see `ADVERSARIAL_REVIEW.md`.

## Adding support cleanly (checklist)

1. Choose profile template; map controller axes/buttons; host-test.
2. Keep `identity=none`, `backend=none` until controller capture is complete.
3. Add/adjust adapter code + unit tests; include golden payload bytes.
4. Test props-off with aircraft unpowered/observer; then grounded tests per
   `SAFETY.md` gates; record results in `research/`.
5. Update `profiles/README.md` support matrix with explicit verified vs
   template/unverified status.
