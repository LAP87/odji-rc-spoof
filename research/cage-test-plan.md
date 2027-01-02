# Cage / first-flight test plan (Neo 2 + Bumblebee on N3)

Draft 2026-12-30 for the next day. Props ON only inside a rigid cage /
restraint; battery cutoff and observer ready. Start with props-off checks,
then cage, then outdoor low-altitude.

## Before any props-on test

- Restore/verify `fswitch_selection_2_0=0x07` for stock, or set `0x00` only
  with `neo2-rc-allow-manual` for Manual tests; read back via `0x03/F8`.
  Current Manual research rig keeps `0x00` permanently; boot routine verifies
  `00 28 66 5b fd 00` and restores `0x07` only for stock handover.
- Required runtime flags for air tests: `neo2-rc-spoof-spoof` +
  `neo2-rc-air` (+ `neo2-rc-buttons` for button bits in `0.7.0`, +
  `neo2-rc-allow-manual` for Manual). In `0.8.0-manualflight`, allow-manual
  auto-enables C2/SF/button bits (built/host-tested, pending deploy). From
  1.3.2 default HID loss sends an RTH long-press fallback (bit7 ~2.5 s, C2 run
  state preserved); legacy `neo2-rc-safe-neutral` restores the old safe-neutral
  burst. Optional `neo2-rc-failsafe-release` stops injection immediately with
  no fallback for FC failsafe testing. `neo2-rc-handoff` (bench/cage only, untested) stops injection
  without a safe-neutral burst and releases the spoof identity/link hooks so
  stock detection can fall back to a real paired controller/Motion 3.
- Goggles settings: `Signal Lost Action` = RTH (or deliberately Hover/Landing
  for a specific test); check Home Point/GNSS before outdoor; RTH altitude set;
  max flight distance >= 30 m for Manual.
- Keep N3 audio muted, single `dji_glasses`, cgroup moved; `/vendor` ro after
  deploy; 19 `tg_*` intact.

## Test matrix

### A. Props-off (bench, no cage needed)

1. **Normal/Sport CSC start** – SB in Normal (and Sport), `neo2-rc-air` on,
   move both sticks to down-inward and down-outward; expect motor start via
   CSC, release sticks, throttle down hold/CSC stop. `b32` motor states in OSD
   raw log; no SF/C2 involved.
2. **Arm guards** – already passed B8 (SF on in Normal then Manual does not
   start; throttle high + SF on does not start).
3. **Button mapping** – verify short presses against RC Bridge live mapping:
   C2/SF = CH6 Start/Stop (down/mid), SW1 = C1, SW3 = Record/Photo
   (`payload[12]` bit0), SW4 = Pause/RTH short (`payload[12]` bit4) / RTH
   long-press (bit7). Avoid long presses unless intentionally testing. Props
   off.
4. **HID loss modes** – start motors in Manual props off; unplug Bumblebee:
   - default (1.3.2+): expect RTH long-press fallback burst (bit7 ~2.5 s,
     C2 preserved if armed, centered sticks/Normal) then injection stops.
     Props-off only verifies the injected frames/log; FC RTH acceptance is
     generally not testable on the ground (needs GNSS/Home Point/altitude and
     separation from home).
   - with `neo2-rc-safe-neutral`: expect old safe-neutral burst + motors stop
     (B7 evidence).
   - with `neo2-rc-failsafe-release`: expect injection stops with no fallback;
     observe whether FC exits Manual / enters failsafe or holds state.

### B. Cage, props on, low throttle

5. **Axis directions** – SF start in Manual, throttle low, small deflections
   one axis at a time, observe actual tilt/rotation against stick:
   - Roll right -> aircraft rolls right; left -> left.
   - Pitch forward -> nose down; back -> nose up.
   - Yaw right -> yaw right; left -> left.
   - Throttle up -> lift; low -> descend. Abort with SF off if wrong/unsafe.
6. **SF off / kill** – in low hover/cage, SF off (C2 mid) should stop motors;
   confirm whether it drops (kill) – do not treat as landing.
7. **HID loss in air** – low hover in cage:
   - default RTH fallback (1.3.2): observe whether RTH is accepted and the
     aircraft returns/hovers instead of falling; verify Home Point/GNSS and
     Signal Lost Action=RTH first.
   - `neo2-rc-safe-neutral`: observe descent/stop vs fall.
   - `neo2-rc-failsafe-release`: observe if FC triggers failsafe; outside with
     GPS/Home Point verify RTH/Hover/Landing behavior before relying on it.
8. **`rc-kill` flag** – if reachable via host while linked, test at low hover;
   otherwise rely on SF off/HID unplug + physical battery cutoff.
9. **Motion 3 handoff (`neo2-rc-handoff`, props off/cage only first)** – pair
   Motion 3 to N3, spoof active with `neo2-rc-handoff`, verify the goggles
   still receive Motion 3 at GFSK level; unplug Bumblebee and observe: mod must
   log `HID lost; handoff`, send no neutral burst, clear fake link/type; verify
   goggles re-detect `rc221`/Motion 3 and whether its sticks reach the aircraft.
   Also test the failure case with Motion 3 off (expect FC RC-loss failsafe,
   not held last sticks). Do not rely on this in flight until both are proven.

### C. Outdoor only after cage passes

- Start low (1-2 m), open flat area, observer, battery cutoff ready, no people
  overhead; verify RTH/Home Point/ Signal Lost Action first with a controlled
  low hover; keep Manual acro conservative.

## Results 2026-12-31 (N3 fw1300 / Neo 2, builds 0.6.x/0.7.0)

- **Passed:** Normal/Sport CSC start/stop props-off; SF/C2 latching start/stop
  cycles in Manual props-off; arm guards; SW4 pause/RTH short press props-off;
  HID unplug default safe-neutral burst stopped motors props-off.
- **Cage props-on (small cage):** Normal CSC → EngineStart → AssistedTakeoff →
  GPSAtti worked three times; FC auto/confirm landing occurred with checklist
  "Auto landing..." and reasons 66, 27, 27 (`nfz state=1` during landings,
  `fc nfz num=0`). Sport took off and flew briefly before hitting the cage wall
  (impact detected; pilot attributed to small cage). Pilot visually verified
  roll/pitch/yaw/throttle directions in cage.
- **Manual/SF:** a later Manual test with `fswitch=0x00` + `allow-manual` but
  **without `neo2-rc-buttons`** never armed on SF because C2 bits were not
  injected; `0.8.0-manualflight` fixes this by making allow-manual enable
  buttons/C2 automatically (not yet live-tested).
- **Dual controller:** with Motion 3 active simultaneously, Bumblebee CSC and
  AssistedTakeoff started motors but no lift occurred; after Bumblebee USB
  unplug Motion 3 took over. `neo2-rc-handoff` flag was absent, so the handoff
  branch was not exercised (default safe-neutral burst ran).
- **Still open:** `neo2-rc-handoff` bench test with flag; `failsafe-release` /
  RTH / in-flight HID loss; C1/record/shutter bits; gimbal dial; outdoor
  failsafe verification; deploy of build12 + persistent boot routine.

## Evidence

- `/data/local/odji/neo2-rc-spoof.log`: button/C2/air/failsafe events,
  `inj`, state lines.
- `/data/local/odji/osd-hook.log` (+ raw log if raw hook deployed): flyc,
  `b32`, flags, `LandStatus`, `go_home_status`.
- `/blackbox/flight_record/DJIFlightRecord_*` (goggles) – v14 encrypted;
  needs DJI OpenAPI API key to decode (see docs/SIDETRACKS.md).
