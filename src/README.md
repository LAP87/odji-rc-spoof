# `neo2-rc-spoof` mod (product snapshot `1.0.0-product`)

Also builds as a Tinkerglass preload mod (`-DN2_TG_MOD`, manifest `mod.json`):
`TG_MOD("neo2_rc_spoof")` + `tg_mod_init()`, fw1500 identity field offset
`N2_IDENTITY_OFFSET=0x134` (fw1300 used `0x12c`). Installed and healthy on N3
fw `01.01.1500` via Tinkerglass on 2026-12-31.

`neo2_rc_spoof.c` is an `LD_PRELOAD` mod for `dji_glasses` (Android/aarch64
bionic, API 28, NDK r27c) exporting `odji_mod_entry()` from `api.h`. It is
profile-driven via optional `neo2-rc.conf` (`rc_profile.c/h`): controller
VID/PID/name/axes, arm threshold/deadband/invert, payload stick-mode/mode
bytes, DUSS host, backend (`duss_0e00|none`) and identity (`rc171|none`).
Invalid profile fails closed (disables spoof/air); runtime flags remain
hard-coded and cannot be bypassed.

## Behavior

- Interposes RC identity getters to present **FPV RC3 (`rc171`, type 6)** while
  `neo2-rc-spoof-spoof` exists, `rc-kill` does not, and handoff is not latched:
  `RCProductTypeManager::getRCType` (6), `isRCTypeValid` (1),
  `isStandardController` (0), and forces `updateRCInfo(6)`.
  `getRcLinkStatus`, `setRCLinkStatus`, `getGfskState`, `calculateRcSignalPercent`
  and `getRCSignalPercent` report connected/4/100 **only while Bumblebee HID
  evdev is actually open**; on HID loss they report offline/0 (truthful UI).
- Reads Bumblebee evdev strictly (`VID 0x1209`, `PID 0x4f54`, name contains
  `Bumblebee`) and maps:
  - CH1 `ABS_X` roll, CH2 `ABS_Y` pitch, CH3 `ABS_Z` throttle,
    CH4 `ABS_RX` yaw
  - CH5 `ABS_RY` SF switch (local arm interlock), CH6 `ABS_RZ` SB 3-position
    mode (Normal/Sport/Manual), CH7/CH8 P1/P2 dials → single `aux`
  - buttons via `rc_key_to_mask()` (`0x130..0x13f` → bits 0..15,
    `0x2c0..0x2c7` → bits 16..23)
- **Air injection** (13-byte DUSS `0x01/0x02` to host `0x0e00` via
  GimbalManager DUSS client) requires **both** `neo2-rc-spoof-spoof` and
  `neo2-rc-air`.
- **Manual mode** (`payload[12] bits 2..3 = 1`) is clamped to Normal unless
  `neo2-rc-allow-manual` exists. Since `0.8.0-manualflight`, allow-manual also
  enables the C2/SF and button-bit path (same as `neo2-rc-buttons`), fixing the
  "SF never arms in Manual" footgun; `0.7.0` required separate buttons flag.
- On HID loss/kill/spoof disable/air-flag removal, sends a 5-frame safe-neutral
  burst (Normal, throttle low) at 20 ms spacing and stops air injection; on
  default HID loss also sends local UI neutral and stops local UI injection so
  OSD shows offline/0 instead of stale sticks or synthetic link.
- On link loss, `rc_core` clears raw axes/mode/arm state; reconnect stays
  fail-safe until fresh events arrive; held SF at boot does not arm.
- Button bits are disabled by default. `neo2-rc-buttons` (or
  `neo2-rc-allow-manual` since `0.8.0`) enables mode-3 S13 bits: SF→C2
  start/stop, SW1=C1, SW3 photo/start, SW4 pause/stop. C1/record/shutter and
  customization bits are only partially live-verified; test new bits props-off.

## State files (default `/data/local/tmp/odji/`; override `-DN2_STATE_DIR=...`)

| File | Meaning |
|---|---|
| `neo2-rc-spoof-spoof` | Identity/UI spoof enable |
| `neo2-rc-air` | Air `0x0e00` injection enable (in addition to spoof flag; backend must be `duss_0e00`) |
| `neo2-rc.conf` | Optional strict profile file (see `profiles/README.md`, `docs/ARCHITECTURE.md`) |
| `neo2-rc-allow-manual` | Permit Manual mode value 1 (otherwise Normal); also enables C2/SF/button bits in `0.8.0` |
| `neo2-rc-buttons` | Enable mode-3 S13 button/C2 bits (still needed in `0.7.0` for Manual SF) |
| `neo2-rc-failsafe-release` | HID loss skips safe-neutral burst for FC failsafe/RTH testing (untested in flight) |
| `neo2-rc-handoff` | HID loss releases spoof hooks toward real RC/Motion 3 (code path not yet live-tested) |
| `rc-kill` | Kill/disable: safe-neutral burst + stop |
| `neo2-rc-spoof.log` | Append-only diagnostic log (unbounded in this snapshot) |
| `neo2-rc-spoof.state` | Current canonical state snapshot |

## Build / test

```sh
sh test_host.sh                         # gcc host unit tests (core + profile)
OUT=../build sh build.sh                # NDK aarch64-linux-android28-clang
# optional state path override:
# N2_STATE_DIR=/data/local/odji OUT=../build sh build.sh
# custom state dir:
#   CC=... sh build.sh with -DN2_STATE_DIR=/data/local/odji if needed
```

## Deployment notes

- Install via existing `libodji_loader.so`/mod flow; keep `/vendor` read-only
  after install; back up the original `mod_neo2_rc_spoof.so` first.
- Single `dji_glasses` instance only; else GimbalManager client unresolved.
- If launched from `sys_perf`/service hook, move UI PID to
  `/dev/cpuctl/cgroup.procs` for ~50 Hz. The live N3 bench used
  `/data/local/odji` (because ADB `su` cannot traverse `/data/local/tmp/odji`);
  compile with `-DN2_STATE_DIR=/data/local/odji` if using that path.
- Hardened source through `0.7.0` is live-tested on N3 fw1300 + Neo 2
  (props-off bench and small props-on cage). `1.0.0-product` (build13) is built
  and host-tested but awaits live deploy/validation; keep physical battery
  cutoff and treat failsafe/RTH/handoff as unproven. See `product/README.md`.
