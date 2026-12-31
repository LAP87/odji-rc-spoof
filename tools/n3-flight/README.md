# N3 persistent flight routine (Manual profile)

**Status 2026-12-31: staged (DCS tar r46/r47), not yet deployed/live-tested; superseded by the product package in `product/`.**

Boot-hook scripts deployed to `/data/local/odji/` and `/data/dji/b.sh` via
DCS tar (`odji_1300r46.tar`). On each cold boot the existing sys_perf hook
executes `b.sh` in the DCS/root context:

1. Enables root ADB + USB composition (`rndis,mass_storage,bulk,acm,adb`).
2. Starts `odji_boot.sh`, which waits 20 s, sets canonical Manual-flight flags
   (`neo2-rc-spoof-spoof`, `neo2-rc-air`, `neo2-rc-allow-manual`,
   `neo2-rc-buttons`, `odji-manual-profile`; removes handoff/failsafe-release/
   rc-kill), starts `odji_keep_awake.sh` and `odji_fswitch_manual.sh`, and
   restarts hardened `dji_glasses` via `odji_ui.sh`.
3. `odji_fswitch_manual.sh` loops until Neo 2 is linked, then writes
   `fswitch_selection_2_0=0x00` (`0x03/F9`) and verifies `0x03/F8` reads
   `00 28 66 5b fd 00`, logging to `/data/local/odji/fswitch_manual.log`.
4. `odji_keep_awake.sh` forces/captures `otg_state=3`, arms
   `/data/sysmode/ac103_disable_shutdown`, and writes logs to
   `/data/local/odji/keep_awake.log`.

Logs: `/data/local/odji/boot.log`, `ui_hardened.log`, `keep_awake.log`,
`fswitch_manual.log`, `neo2-rc-spoof.log`.
