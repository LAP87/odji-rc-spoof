# Flexible architecture — adding drones, goggles and ELRS controllers

See `NEW_TARGET_MAPPING.md` for the practical discovery/mapping runbook and
`OPEN_DJI_HINTS.md` for OpenDJI reference paths.

**FPV RC3 Spoofer** (formerly `odji-rc-spoof`) is intentionally split into
small replaceable layers. The safety FSM is shared; **controller input**,
**goggle identity**, **air transport** and **payload byte map** are
profile/target concerns.

```text
controller USB-HID/evdev (or future input adapter)
        │  controller profile (neo2-rc.conf): VID/PID/name + axes + target.id
        ▼
   rc_core (pure C, host-tested)
        │  sticks + SB mode debounce + SF arm interlock + failsafe
        │  failsafe = NORMAL, throttle low; reconnect clears stale input
        ▼
   target profile (src/rc_target.*; built-in neo2_n3, external targets/*.conf)
        │  identity/type/offset, backend, duss.host, payload mode map,
        │  buttons.layout, manual.fswitch_selection
        ▼
   payload codec + air/identity adapter
        │  backend=duss_0e00 -> DUSS 0x01/0x02 to duss.host via GimbalManager
        │  identity=rc171 -> interpose RCProductTypeManager/RCConnectionHandler
        │  backend=none / identity=none -> safe observer/UI-only
        ▼
   runtime safety gates (hard-coded, cannot be bypassed by profile/target)
        └─ enabled/spoof, air, allow-manual, rc-kill
```

## Layers and extension points

### 1. Controller profile (`neo2-rc.conf` legacy filename)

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

### 1b. Aircraft/goggles target profile (`src/rc_target.c/h`, `targets/*.conf`)

A target profile owns the goggles/aircraft side and is selected by `target.id`
(Tinkerglass config `target` or controller profile). Fields:

- `target.id`, `target.platform`, `target.firmware` — identity/maturity scope
- `identity` (`rc171|none`), `identity.update` (`updateRCInfo|updateRCProductType`),
  `identity.type`, `identity.offset` — RC identity interposition, update API
  and firmware-specific object field offset (valid byte at `offset+4`)
- `backend` (`duss_0e00|none`), `duss.host` — air transport adapter/host
- `payload.stick_mode`, `payload.mode.normal/sport/manual` — S13 byte map
- `buttons.layout` (`rc3_s13|none`), `manual.fswitch_selection` — arm/button
  semantics and FC Manual gate expectation

Built-in targets: **`neo2_n3`** (Neo 2 + Goggles N3 fw 1.0.1500, verified;
`targets/neo2_n3.conf`), **`neo2_g3`** (Neo 2 + Goggles 3 fw 1.0.1600, verified;
`targets/neo2_g3.conf`) and **`neo2_g2`** (Neo 2 + Goggles 2 fw 1.15.0000 /
build 10.00.81.98, experimental/open; `targets/neo2_g2.conf`).
Additional ids load strictly from `/data/local/odji/targets/<id>.conf`;
invalid/missing targets fail closed. Controller profiles may still force
observer-only with explicit `backend=none` or `identity=none`.

### 2. Core safety FSM (`src/rc_core.c/h`)

Shared across all targets; do not fork per drone:

- mode debounce (80 ms default), arm interlock (SF off→on + throttle low +
  not failsafe; first sample never arms), C2 run latch held across mode
  changes while SF stays armed, failsafe = Normal/throttle low, link loss
  clears all inputs and requires fresh events, no auto-arm.
- pure payload helpers (`rc_build_stick_payload_ex`, `rc_build_rth_payload_ex`)
  with profile-controlled mode bytes; host tests must pass for every target
  change. HID-loss fallback is an explicit RTH long-press frame by default
  (safe-neutral opt-out); it preserves C2 run state while holding Pause/RTH.

### 3. Goggle / controller identity adapter

`identity=rc171` interposes `RCProductTypeManager`/`RCConnectionHandler`/
`GfskManager`; the object field offset and update call are **target/firmware
specific** (`neo2_n3` fw1500 = `0x134` + `updateRCInfo`; older fw1300 used
`0x12c`; `neo2_g3` fw1600 = `0x134` + `updateRCInfo`; `neo2_g2` fw
10.00.81.98 = `0x114` + `updateRCProductType`/direct field/push, no
`updateRCInfo`). For another build:

- do **not** assume the offsets; re-derive symbols/offsets from that firmware
  build and put them in a target profile (`identity.offset`, `identity.type`);
- add a new target file and test UI-only (`backend=none` / air absent) first;
- keep `identity=none` for observer-only bring-up.

### 4. Air transport + payload codec

Built-in verified target: **`neo2_n3` — DJI Neo 2 + Goggles N3/Sparrow2**:
13-byte DUSS `0x01/0x02` push to host `0x0e00`, `payload[9] bits2..4 = stick
mode 3`, `payload[12] bits2..3 = 2 Normal / 3 Sport / 1 Manual`.

For another DJI drone/goggle target:

1. Read `research/workplan.md` and `targets/README.md` gates; capture stock
   controller frames with a real controller (or equivalent bench capture)
   before wiring buttons/arm.
2. Verify route/transport: which host/process receives `0x01/0x02` (or other
   message), whether auth/pairing is required, and which bytes map to modes,
   axes, arm/start, buttons, gimbal.
3. Add `/data/local/odji/targets/<id>.conf` with all required target keys;
   do not reuse Neo 2 mode numbers blindly. A new byte layout needs a new
   codec function + golden tests in `src/rc_core.c/h`.
4. Keep air/Manual gates and props-off tests; unverified targets must remain
   `backend=none` or air flag absent until proven.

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
