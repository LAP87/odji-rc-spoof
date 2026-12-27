# Profiles — make the method portable

The mod is **profile-driven**: the same `rc_core` safety FSM and `neo2-rc-spoof`
binary can be pointed at other controllers, goggles, or drone targets by
changing a small strict key=value config (`neo2-rc.conf`) in the state dir
(default `/data/local/tmp/odji/neo2-rc.conf`), **without recompiling**.

Runtime safety flags are hard-coded and cannot be bypassed by the profile:

- `neo2-rc-spoof-spoof` — identity/UI spoof enable
- `neo2-rc-air` — air-frame enable (only effective when `backend=duss_0e00`)
- `neo2-rc-allow-manual` — Manual mode enable (otherwise Manual clamps Normal)
- `rc-kill` — immediate disable + safe-neutral Normal burst

If the profile file exists and is malformed/unknown-key/out-of-range, the mod
**fails closed**: it logs `profile error` and disables spoof/air.

## Files

- `bumblebee_neo2_n3.conf` — verified reference profile (Bumblebee +
  Neo 2/N3 Sparrow2; props-off live mode-path test 2026-12-27).
- `templates/generic_edgetx_hid_neo2.conf` — template for other EdgeTX/OpenTX
  ELRS radios in classic USB-HID joystick mode. Fill VID/PID/name and verify
  axes/switch channels on host first; target values are Neo2-era placeholders.
- `templates/observer_only_generic_hid.conf` — safe bring-up profile:
  `backend=none`, `identity=none` (no air frames, no RC3 hooks). Use to map a
  new controller/goggle before enabling anything.

## Keys

Controller/input:

- `device.vid`, `device.pid` (hex/dec), `device.name` (substring match)
- `axis.roll`, `axis.pitch`, `axis.throttle`, `axis.yaw`, `axis.arm`,
  `axis.mode`, `axis.aux1`, `axis.aux2` — Linux evdev ABS codes `0..7`
- `axis.arm_threshold` (`0..2048`), `axis.mode_debounce_ms` (`0..2000`),
  `axis.deadband` (`0.0..0.5`)
- `invert.roll/pitch/throttle/yaw` (`0|1`)

Target/transport:

- `backend=duss_0e00|none` — currently only the DUSS `0x01/0x02` push-to-host
  adapter is implemented; `none` is safe observer-only
- `identity=rc171|none` — `rc171` enables the FPV RC3 identity interposition
  (N3 fw0900/1000-specific offsets; `none` is safe observer-only)
- `duss.host=0x0e00` — target host id (verified only for N3/Sparrow2/Neo2)
- `payload.stick_mode=0..7` — payload[9] bits 2..4
- `payload.mode.normal/sport/manual=0..3` — payload[12] bits 2..3
  (verified Neo2 map: Normal=2, Sport=3, Manual=1)

## Supported / verified matrix

| Component | Status |
|---|---|
| Jumper Bumblebee USB-HID (VID 1209:4f54) | ✅ host/bench verified |
| EdgeTX profile `Neo2` (RF off, CH/button map) | ✅ host HID verified |
| DJI Goggles N3 fw0900/1000 + Sparrow2 high_tra host `0x0e00` + Neo 2 mode path | ✅ props-off bench verified (old `0.2.0`; hardened `0.3.0` needs live re-test) |
| Other EdgeTX/OpenTX USB-HID radios | 🟡 profile template; same HID descriptor likely, verify VID/PID/name + axes |
| DJI Goggles 3 / other firmware | 🟡 needs identity adapter offsets + DUSS host/route verification; do not assume same |
| Other DJI O4 drones (Avata/Neo/Mini etc.) | 🟡 needs stock controller capture for mode values, arm/start bits, failsafe; do not assume Neo2 map |
| Non-HID ELRS/RF/CRSF/serial controllers | ❌ no input backend yet; would need a new input adapter in addition to a profile |
| Standard DJI controllers (RC-N3/N2, Motion) | ❌ not this spoof path |

## Mapping a new target

See `docs/NEW_TARGET_MAPPING.md` for the full discovery/mapping runbook and
`docs/OPEN_DJI_HINTS.md` for the exact OpenDJI findings/tools to read first.

## Adding a new input backend or air codec

The architecture is intentionally split (see `docs/ARCHITECTURE.md`):

1. Input backend (currently evdev USB-HID) → fills `rc_config_t`/canonical
   axes + buttons.
2. Pure `rc_core` safety FSM (mode debounce, arm interlock, failsafe,
   payload mapping) stays target/controller-independent.
3. Identity adapter (currently `rc171` interpose) and air adapter (currently
   DUSS `0x01/0x02` → `duss.host` via GimbalManager client) are selected by
   profile. Add new adapters behind the same safety flags and host tests.
4. Never enable air/Manual by default; document exactly what was verified
   live vs only template.
