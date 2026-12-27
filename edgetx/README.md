# Bumblebee EdgeTX profile `Neo2`

Files:
- `model02.yml` — profile `Neo2` for Jumper Bumblebee EdgeTX 2.12.2
  (Taranis/128x64 target, model slot 02).
- `radio.yml` — reference copy from the bench unit with `currModel: 2` and
  recomputed checksum (`11053`). **Do not blindly overwrite another radio's
  `radio.yml`:** it contains unit calibration; on another Bumblebee copy only
  `MODELS/model02.yml` and select `Neo2` (or update `currModel` and recompute
  the checksum exactly as EdgeTX expects).

## Key settings

- `header.name: "Neo2"`
- **Internal RF off / battery saving:** `moduleData[0].type: TYPE_NONE`
  (external RF unset/None). `radio.yml` global `internalModule` remains
  `TYPE_CROSSFIRE`; per-profile module type is what disables the RF module.
  Verify on radio UI that profile `Neo2` shows Internal RF = OFF before
  relying on it.
- Classic USB joystick (`usbJoystickExtMode: 0`, `usbJoystickIfMode: JOYSTICK`)
  — matches the HID descriptor captured on Alioth/N3.
- Switch warning requires `SA/SB/SE/SF` up at boot; SB up = Normal, SF up =
  arm off.

## Channel / button map (verified on host HID 2026-12-27)

| CH | EdgetX source | Mix name | Function | HID |
|---:|---|---|---|---|
| 1 | `I0` | `roll` | roll | axis X |
| 2 | `I1` | `pitch` | pitch | axis Y |
| 3 | `I2` | `throt` | throttle | axis Z |
| 4 | `I3` | `yaw` | yaw | axis Rx |
| 5 | `SF` | `arm` | local safety arm interlock | axis Ry |
| 6 | `SB` | `mode` | Normal / Sport / Manual (3-pos, right side) | axis Rz |
| 7 | `P1` (S1) | `aux1` | right scroll = AUX1 / gimbal dial | axis Slider |
| 8 | `P2` (S2) | `aux2` | left scroll = AUX2 / extra | axis Dial |
| 9 | `SW1` | `c1` | C1 | btn1 |
| 10 | `SW2` | `c2` | C2 | btn2 |
| 11 | `SW3` | `rec` | Shutter/Record | btn3 |
| 12 | `SW4` | `start` | Start/Stop | btn4 |
| 13 | `SW5` | `gim` | GIM / aux | btn5 |
| 14 | `SW6` | `aux3` | AUX3 | btn6 |
| 15 | `SE` | `se` | extra | btn7 |
| 16 | `SC` | `sc` | extra | btn8 |
| 17 | `SD` | `sd` | extra | btn9 |
| 18 | `SG` | `sg` | extra | btn10 |
| 19 | `SH` | `sh` | extra | btn11 |
| 20 | `SA` | `sa` | extra (left 3-pos) | btn12 |
| 21 | `ls(1)` = SW1+SW2 | `c1c2` | C1+C2 combo | btn13 |
| 22 | `ls(2)` = SW3+SW4 | `recst` | REC+START combo | btn14 |
| 23 | `ls(3)` = SW5+SW6 | `gaux` | GIM+AUX3 combo | btn15 |

Physical notes from the unit/photos:
- **SB** is the **right-side** 3-position switch (mode); **SA** is the
  **left-side** 3-position switch.
- **S1/P1** is the right scroll wheel → CH7; **S2/P2** is the left scroll
  wheel → CH8.
- `SW1`–`SW6` are configured as momentary (`TOGGLE`, start off) function
  buttons; `customSwitches` names `C1/C2/REC/STA/GIM/AX3`.
- `limitData` names (≤4 chars on 128x64) are set for Outputs/Channel Monitor:
  ROLL, PTCH, THR, YAW, ARM, MODE, AUX1, AUX2, C1, C2, REC, STRT, GIM, AUX3,
  SE, SC, SD, SG, SH, SA, C1C2, RCST, GAUX.

## Checksum verification for `radio.yml`

EdgeTX checks `radio.yml` CRC16 (CRC-16/XMODEM table `0x1021`, init
`0xFFFF`) over all bytes after the first `checksum: ...\r\n` line, reading in
31-byte chunks. The reference `radio.yml` has `checksum: 11053`.
`model*.yml` files are not checksum-verified by `readModelYaml()`.

Backup the SD card `MODELS/` and `RADIO/` before copying. The bench unit was
left with `model00.yml`/`model01.yml` untouched and a backup of the original
SD layout.
