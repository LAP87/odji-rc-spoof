# Side tracks / deferred investigations

Saved 2026-12-30. These are **not** part of the ELRS/Neo 2 RC control path and
have no safety impact on the current bench line. Do not pursue until the RC
control work is stable.

## 1. Neo 2 warning voice ("Fly in well-lit, textured environments")

- The voice prompt is emitted by the **Neo 2 aircraft itself** (onboard
  speaker), not by Goggles N3. N3 has **no speaker** (headphones only via USB-C
  DAC), so N3 `mod_sounds` / PWM mute cannot silence it.
- Neo 2 manual confirms aircraft voice prompts (mode announcements, palm
  takeoff/landing troubleshooting) and says language follows DJI Fly app
  language. No documented volume/mute setting for aircraft voice prompts was
  found in the Neo 2 or N3 manuals.
- No aircraft speaker/voice DUML command found in `OpenDJI` command notes
  (only camera audio params).
- Possible workarounds, all with caveats:
  - Avoid the trigger: downward vision needs >5 lux and textured, diffusely
    reflective surfaces.
  - Temporarily disable Vision Positioning & Obstacle Avoidance in goggles
    settings (may or may not suppress the voice; disables safety functions and
    is not recommended in Manual/low light).
  - Physical speaker dampening/covering is a hardware modification on Neo 2,
    outside this project's no-hardware-modification scope.
- Open question: whether any Neo 2 FC parameter / hidden DUML setting controls
  the speaker or voice prompt volume. Requires aircraft-side firmware/param
  research, not N3-only work.

## 2. Neo 2 USB port topology — Digital Transceiver pass-through?

- Neo 2 manual: the USB-C port is on the **DJI Neo 2 Digital Transceiver**
  (screwed onto the aircraft, no hot-swap); *"the aircraft can be charged or
  connected to a computer directly via the transceiver's USB-C port without
  disassembly."*
- Host enumeration while connected to that port (read-only capture
  2026-12-26): `2ca3:0020`, product `DJI-1581FA6QC25C500CDJKA` (aircraft/UAV
  serial, same as goggles log `UAV-common_UAV-WA020-1581FA6QC25C500CDJKA`),
  config `rndis,mass_storage,bulk,acm`, 8 interfaces, IF4 (`0x04/0x85`) = live
  DUML with `WA020` identity and 85-byte OSD `0x03/0x43` telemetry; mass
  storage exposes ~49 GB aircraft internal storage. Only one 8-interface
  device seen, no separate transceiver device.
- Interpretation: either transparent USB pass-through from the transceiver
  connector to the aircraft's USB gadget, or an active USB hub/bridge in the
  transceiver exposing the aircraft-side device. In both cases the USB data we
  see is **aircraft-side** (UAV serial, WA020 model, aircraft storage/OSD), not
  just a radio module.
- While Neo 2 USB is attached the O4 RF link is down (N3/DJI Fly disconnect);
  unplug resumes O4.
- Not yet verified: passive pass-through vs active hub/bridge; what else is
  exposed beyond mass storage + RNDIS + DUML IF4; whether read-only DUML
  version/identity queries reach the aircraft main board.
- Next safe check (when Neo 2 is next attached): `lsusb -t`/`dmesg`/sysfs
  topology and read-only DUML get-version/identity queries; **no writes, no
  flashing, no transceiver hot-swap**, props off, battery cutoff ready.
