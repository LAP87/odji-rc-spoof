# Cage / props-off verification before handover (product 1.0.0)

Use physical battery cutoff, observer, props off for first two tests, then
cage low hover. Enable test flags only via `odji-ctl.sh test on` (service stops
stripping `neo2-rc-handoff`/`neo2-rc-failsafe-release`) and turn `test off`
afterwards.

1. **UI truthfulness / default HID loss (props off, motors running)**
   - `profile=manual`, fswitch `0x00`, no handoff/failsafe-release.
   - Start motors with SF off→on in Manual; unplug Bumblebee.
   - Expect mod log: `HID lost; sent safe-neutral burst and stopped air
     injection` + `local UI neutral sent and injection stopped (link shown
     offline)`; OSD/goggles shows RC offline / 0 %, not connected/100 %;
     motors stop; `odji-ctl status` shows link offline.
2. **HID unplug with `neo2-rc-failsafe-release` (props off/cage)**
   - `touch /data/local/odji/neo2-rc-failsafe-release` (after `test on`).
   - Unplug Bumblebee: expect no neutral burst, injection stops; record
     whether FC exits Manual / enters RC-loss state and whether OSD shows
     offline.
3. **Handoff to Motion 3 (`neo2-rc-handoff`, props off/cage)**
   - Motion 3 paired/powered, `neo2-rc-handoff` present, Bumblebee active.
   - Unplug Bumblebee: expect `HID lost; handoff: stopped air/UI injection
     without neutral burst; releasing spoof hooks...` and `handoff: released
     spoof hooks (rc_link=0, cached type 6->0...)`.
   - Verify goggles re-detects `rc221`/Motion 3 and that its sticks reach the
     aircraft; check no neutral burst was sent.
   - Failure case: repeat with Motion 3 off; expect FC RC-loss failsafe/RTH
     (configured `Signal Lost Action`), not held last sticks.
4. **RTH / Signal Lost Action (cage/outdoor low hover only after 1–3 pass)**
   - Goggles: Signal Lost Action=RTH, Home Point/GNSS acquired, RTH altitude,
     Camera View Before Loss, ESC beeping.
   - Trigger controlled HID loss / no-stream case at low hover; observe
     RTH/hover/landing and verify `gohome_or_landing_reason`/OSD telemetry.
   - Abort with physical cutoff if behavior is unexpected. Do not fly with
     Motion 3 + Bumblebee powered simultaneously until handoff arbitration is
     understood (2026-12-31: both active prevented lift).
5. **Uninstall/restore test**
   - `python3 product/deploy_n3.py uninstall`; verify `/vendor` md5 matches
     `backup/preinstall.md5`, fswitch readback `00 28 66 5b fd 07`, hooks
     removed, flags gone, stock UI restored.

Record outcomes in `docs/SAFETY.md`/`research/cage-test-plan.md` before
declaring the product flight-ready for others.
