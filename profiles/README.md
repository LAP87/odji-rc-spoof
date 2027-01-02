# Profiles — controllers and target profiles

The FPV RC3 Spoofer separates two strict key=value layers:

1. **Controller profile** (`neo2-rc.conf` legacy filename, default
   `/data/local/odji/neo2-rc.conf`): USB-HID radio VID/PID/name, axis map,
   deadband/invert and `target.id`.
2. **Target profile** (`targets/<id>.conf`, built-in `neo2_n3`): goggles /
   aircraft identity, type/offset, backend/DUSS host, payload mode map, button
   layout and Manual fswitch requirement. See [`../targets/README.md`](../targets/README.md).

Runtime safety gates remain hard-coded and cannot be bypassed by either file:
Tinkerglass config `enabled/air/manual/buttons` (legacy flag files
`neo2-rc-spoof-spoof`, `neo2-rc-air`, `neo2-rc-allow-manual`,
`neo2-rc-buttons`) and `rc-kill` (disable + safe-neutral Normal burst).
Malformed/unknown keys or an invalid/missing target make the mod **fail
closed** (disables spoof/air).

## Controller files

- [`bumblebee_usb_hid.conf`](bumblebee_usb_hid.conf) — verified Bumblebee
  controller profile; select `target.id=neo2_n3` for the built-in target.
- [`templates/generic_edgetx_hid.conf`](templates/generic_edgetx_hid.conf) —
  template for other EdgeTX/OpenTX radios in classic USB-HID joystick mode.
- [`templates/observer_only_generic_hid.conf`](templates/observer_only_generic_hid.conf) —
  safe bring-up profile (`backend=none`, `identity=none`). An explicit `none`
  in the controller profile remains a safety disable even after target apply.

## Controller keys

- `device.vid`, `device.pid` (hex/dec), `device.name` (substring match)
- `axis.roll`, `axis.pitch`, `axis.throttle`, `axis.yaw`, `axis.arm`,
  `axis.mode`, `axis.aux1`, `axis.aux2` — Linux evdev ABS codes `0..7`
- `axis.arm_threshold` (`0..2048`), `axis.mode_debounce_ms` (`0..2000`),
  `axis.deadband` (`0.0..0.5`)
- `invert.roll/pitch/throttle/yaw` (`0|1`)
- `target.id` — target profile id, default `neo2_n3`
- Legacy target keys (`payload.*`, `duss.host`, `backend`, `identity`) are
  still parsed for old profiles; payload/host/backend/identity come from the
  selected target profile except explicit `backend=none` / `identity=none`.

## Supported / verified matrix

| Component | Status |
|---|---|
| Jumper Bumblebee USB-HID (VID 1209:4f54) | ✅ host/bench verified |
| EdgeTX profile `Neo2` (RF off, CH/button map) | ✅ host HID verified |
| FPV RC3 identity `rc171`/type 6 + S13 payload | ✅ live bench/flight path on N3 fw1500 |
| Target `neo2_n3` (Neo 2 + Goggles N3 fw 1.0.1500) | ✅ live mode/arm/flight path verified (props-off/bench/cage/hover tests; still research) |
| Target `neo2_g3` (Neo 2 + Goggles 3 fw 1.0.1600) | ✅ live-verified working (identity, air/Manual/button/link path) |
| Target `neo2_g2` (Neo 2 + Goggles 2 fw 1.15.0000) | 🟡 experimental/open; mod loaded + RC3 identity pushed; no native G2 WA020 support, air/Manual/link needs Neo 2 test/port |
| Other EdgeTX/OpenTX USB-HID radios | 🟡 template; verify VID/PID/name + axes |
| Other DJI goggles firmware | 🟡 needs target profile identity offset/route verification |
| Other DJI O4/O3 drones or air units | 🟡 needs new target profile + bench verification; do not reuse `neo2_n3` blindly |
| Non-HID ELRS/RF/CRSF/serial controllers | ❌ no input backend yet |
| Standard DJI controllers (RC-N3/N2, Motion) | ❌ not this spoof path |

## Mapping a new target

See [`../targets/README.md`](../targets/README.md) and
`docs/NEW_TARGET_MAPPING.md`. Keep new targets `backend=none`/`identity=none`
observer-only until captured and verified props-off.
