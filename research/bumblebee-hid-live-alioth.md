# Live capture — Jumper Bumblebee USB HID on Xiaomi Alioth

Date: 2026-12-24. Host: LineageOS `alioth` (M2012K11AG), kernel `4.19.325-cip136-st20-perf`.
Bumblebee connected via USB-C OTG in EdgeTX USB Joystick mode.

## Device / descriptor (verified live, read via Magisk su from sysfs)

- Kernel input device: `/dev/input/event10`
- Name: `OpenTX Jumper Bumblebee Joystick`
- HID ID: `0003:1209:4F54` (VID `0x1209`, PID `0x4F54`)
- Driver: `hid-generic`; handlers `event10 cpufreq`
- Raw HID report descriptor (hex):
  ```
  05 01 09 05 a1 01 09 01 a1 00 05 09 75 01 14 25 01 19 01 29 18
  95 18 81 02 05 01 09 30 09 31 09 32 09 33 09 34 09 35 09 36 09 37
  14 26 00 08 75 10 95 08 81 02 c0 05 06 09 20 14 25 64 75 08 95 01
  81 02 c0
  ```
  = Gamepad, 24 buttons, 8 × 16-bit absolute axes logical 0..2048
  (X, Y, Z, Rx, Ry, Rz, Slider, Dial), plus 8-bit battery-strength field.
  Matches EdgeTX `HID_JOYSTICK_ReportDesc` (`radio/src/usb_joystick.cpp`), not the classic 2047 descriptor.

## Evdev mapping

Linux `hid-input` maps the HID usages to:

| HID usage | Linux ABS | EdgeTX channel |
|---|---|---|
| X 0x30 | `ABS_X` | CH1 |
| Y 0x31 | `ABS_Y` | CH2 |
| Z 0x32 | `ABS_Z` | CH3 |
| Rx 0x33 | `ABS_RX` | CH4 |
| Ry 0x34 | `ABS_RY` | CH5 |
| Rz 0x35 | `ABS_RZ` | CH6 |
| Slider 0x36 | `ABS_THROTTLE` | CH7 |
| Dial 0x37 | `ABS_RUDDER` | CH8 |

`BTN_*` codes are HID buttons 1..24 → EdgeTX channels 9..32 (bit set if channel > 0; see EdgeTX `usb_joystick.cpp`).
Linux button order observed: `BTN_GAMEPAD`(=SOUTH), `BTN_EAST`, `BTN_C`, `BTN_NORTH`, `BTN_WEST`, `BTN_Z`,
`BTN_TL`, `BTN_TR`, `BTN_TL2`, `BTN_TR2`, `BTN_SELECT`, `BTN_START`, `BTN_MODE`, `BTN_THUMBL`, `BTN_THUMBR`,
`0x13f`, `BTN_TRIGGER_HAPPY..HAPPY8` → HID button 1..24 → CH9..CH32.

## Live axis mapping (from user moving controls, `/dev/input/event10`)

- `ABS_X` = **roll / CH1** — center ~1018–1024, observed 3..2045.
- `ABS_Y` = **pitch / CH2** — center ~1036, observed 50..2045.
- `ABS_Z` = **throttle / CH3** — low = 0, observed 0..2044; no spring, at low until moved.
- `ABS_RX` = **yaw / CH4** — center ~1033, observed 6..2039.
- Center ≈ 1024, span 0..2048 (logical max 2048; observed values reach 4..2045).
- Fuzz 8, flat 128 (kernel absinfo).

Switch/aux observations (physical labels not yet confirmed):

- `ABS_RY` / CH5: toggled 0 → 2048 → 0; **confirmed by user: CH5 = SF latching switch, ARM**.
- `ABS_RZ` / CH6: observed 0 → 2048 → 1024 → 0 across one sweep = **3-position switch**; **confirmed by user: CH6 = SB (3-way switch)**, default N/S/M mode selector.
- `ABS_THROTTLE` / CH7: 0 → 2048 → 0.
- `ABS_RUDDER` / CH8: 0 → 2048, held until reset.
- Buttons active during capture:
  - HID button 4 `BTN_NORTH` (CH12): short press ~0.18 s.
  - HID button 1 `BTN_GAMEPAD` (CH9): press ~1.13 s.
  - HID button 2 `BTN_EAST` (CH10), 3 `BTN_C` (CH11), 5 `BTN_WEST` (CH13), 6 `BTN_Z` (CH14): asserted together/held until reset (likely switch positions mapped to channel-buttons, not momentary presses).
- Bumblebee has two 3-position switches, two momentary switches, one latching switch, S1/S2 dials, and 6 distributed function buttons (manual p.5).

## Capture files (scratch, not tracked)

- Full getevent log: `/home/lenny/.hermes/cache/scratch/opencode/bumblebee_hid_events.log`
- Time span ~14815–14901 s kernel monotonic; ~11.9k events.

## Consequences for the goggles mod

- No raw report descriptor is needed at runtime if reading evdev on the goggles: the standard `usbhid`/`hid-generic`
  Linux HID gamepad mapping gives the same ABS/KEY codes. Still verify on N3/G3 (same 0..2048 range).
- Mapping should be config-driven (`ax_roll`, `ax_pitch`, `ax_throttle`, `ax_yaw`, `axis_mode`, `btn_arm`, ...);
  default to `ABS_X/Y/Z/RX` for sticks and a 3-position axis for mode.
- Normalize: `norm = (v - 1024) / 1024` for centered axes; throttle uses `(v - 1024)/1024` with low = -1
  (or `v/2048` unipolar depending on goggle RC payload convention).
- Confirmed controls: CH5/ABS_RY = SF latching ARM switch; CH6/ABS_RZ = SB 3-way N/S/M mode switch.
  Arm FSM must still require rising edge + throttle-low interlock; latching high is an arm request, not unconditional arm.
- Gate 0 host parser/tests added: `tools/controllers/bumblebee_hid.py` and `test_bumblebee_hid.py` (9 tests pass);
  parses `getevent -lt`, normalizes CH1-4, maps SB (ABS_RZ) with debounce, button->CH9..32 mapping.
