# Target profiles

Controller profiles (`profiles/*.conf`) map the USB/BLE HID radio. **Target
profiles** describe the goggles/aircraft side that the FPV RC3 Spoofer talks
to: RC identity/type and firmware offset, DUSS backend/host, 13-byte payload
mode map, button layout and Manual gating.

## Built-in and external targets

- `neo2_n3.conf` is the first target (Neo 2 + Goggles N3 fw 1.0.1500), live
  verified, compiled in as the built-in default; it does not need a file on the
  goggles.
- `neo2_g3.conf` (Neo 2 + Goggles 3 fw 1.0.1600) is also built in and
  live-verified working (identity, air/Manual/button/link path).
- `neo2_g2.conf` (Neo 2 + Goggles 2 fw 1.15.0000 / build 10.00.81.98) is built
  in but **experimental and open**: identity path is static-RE mapped and
  pushed live, while air/Manual/link behavior needs verification. Goggles 2
  fw 01.15 has no native WA020/Neo 2 support in its UI, `dji_glasses`,
  `libapp_util` or Pigeon `libwlm`; `zv900` is not part of the marketplace
  manifest until that path is verified. Pigeon-exclusive spoofable drones/FPV
  RC targets are welcome as new target profiles.
- Additional target ids resolve strictly from
  `/data/local/odji/targets/<id>.conf` (or the configured target directory).
  The file must define every key below and `target.id` must match its filename.
  Unknown ids, syntax errors or unknown keys fail closed: no spoof/air frames.
- Select the target with the Tinkerglass setting `target` (default
  `neo2_n3`), or with `target.id=<id>` in the legacy controller profile.

## Keys

- `target.id` — `[a-z][a-z0-9_]{0,30}` (matches the filename without `.conf`)
- `target.platform` — DJI platform id, e.g. `zv300`, `zv902`, `zv900`
- `target.firmware` — verified formal firmware version, e.g. `1.0.1500`
- `identity` — `rc171` (FPV RC3) or `none`
- `identity.update` — `updateRCInfo` (N3/G3; stores type + valid and pushes) or
  `updateRCProductType` (G2 fw 10.00.81.98: product-type update + direct
  type/valid field store at `offset`/`offset+4` + `pushRCInfo()`)
- `identity.type` — RC_TYPE value (6 for RC3/RC171)
- `identity.offset` — object field offset for that firmware/build (the valid
  byte is at `offset+4`)
- `backend` — `duss_0e00` or `none`
- `duss.host` — DUSS host id, e.g. `0x0e00`
- `payload.stick_mode` — payload byte 9 bits 2..4 (`0..7`)
- `payload.mode.normal` / `.sport` / `.manual` — payload byte 12 bits 2..3
  (`0..3`)
- `buttons.layout` — `rc3_s13` or `none`
- `manual.fswitch_selection` — expected FC `fswitch_selection_2_0` value
  (`0x00` for the Neo 2 Manual rig), or `none` if not applicable

## Adding another target

Do not blindly reuse the Neo 2 map. Capture/verify the target's identity
adapter, route/host, mode values, arm/C2/buttons and failsafe with props off
first, then add `<id>.conf` and golden tests. Keep unverified targets as
`backend=none`/`identity=none` observer-only until proven.
