# Legacy product package — now part of FPV RC3 Spoofer (`odji-fpv-rc3-spoofer`)

> **Historical/legacy note (2027-01-01):** the active product/repo was renamed
> to **FPV RC3 Spoofer** (`fpv_rc3_spoof`). The DCS/loader package below keeps
> its old filenames and mod id `neo2_rc_spoof` for older fw1300 setups; it is
> not the active Tinkerglass mod. Current Tinkerglass instructions are in the
> repo root `README.md` and `src/README.md`; do not install the legacy package
> over a working N3 fw1500 Tinkerglass setup.

Version: **1.0.0-product** (mod build `1.0.0-product`, md5
`cfd91dacaec014c210fdb46bc1a28a7c`).

Status: **built and host-tested; on-device install + cage failsafe/handoff/RTH
verification still pending live N3 validation (2026-12-31).** This is a rooted
research product; every DJI Goggles N3 path here depends on exploit-based root
bootstrap (DCS/`sys_perf`). No official unlock/API exists.

> **N3 firmware 01.00.1500 + Tinkerglass (2026-12-31):** the stock `/vendor`
> overlay loader (`libodji_loader.so`/`mod_neo2_rc_spoof.so`) is gone on this
> firmware. Use the native Tinkerglass mod in the repository root (`mod.json`,
> id `neo2_rc_spoof`) and install with `pnpm tg dev push neo2_rc_spoof
> --experimental --no-boot-start --yes` from the Tinkerglass checkout
> (`mods-external/neo2_rc_spoof` symlink). The DCS-based installer below
> applies only to legacy OpenDJI-loader N3 setups; it did not run on fw1500.

## What the product does

- `mod_neo2_rc_spoof.so` (1.0.0-product): Bumblebee USB-HID → spoofed FPV RC3
  (`rc171`, type 6) → Neo 2 O4 sticks/modes; latching SF→C2 start/stop;
  `neo2-rc-allow-manual` auto-enables C2/button bits; HID loss sends
  safe-neutral burst, stops local UI injection and reports RC link/signal
  **offline (0/0)** instead of synthetic connected/100%; optional
  `neo2-rc-handoff` releases hooks for a real controller.
- `odji-service.sh`: watchdog daemon (root/DCS context) that holds
  `otg_state=3` + `/data/sysmode/ac103_disable_shutdown`, enforces canonical
  flags from `/data/local/odji/profile`, restarts the single hardened
  `dji_glasses` in full CPU cgroup, and manages the fswitch verifier.
- `odji-fswitch.sh`: when `profile=manual`, waits for Neo 2 link and
  writes/verifies `fswitch_selection_2_0=0x00` via `0x03/F9`/`0x03/F8`.
- `odji-bootstrap.sh`: installed as `/data/dji/b.sh`; boot hook target from
  the unavoidable sys_perf/DCS exploit bootstrap. Runs once per `boot_id`,
  enables **USB-only root ADB** (`service.adb.tcp.port` cleared; no TCP 5555)
  and launches `odji-service.sh`.
- `odji-install.sh` / `odji-uninstall.sh` / `odji-ctl.sh`: on-device
  installer, stock restore and status/control CLI.
- Backup layout under `/data/local/odji/backup/`:
  - `mod_neo2_rc_spoof.preinstall.so` + `preinstall.md5`
  - `fswitch.original.txt`
  - `fswitch.restore.txt` (stock `0x07` write/readback on uninstall)

## Host install

Prerequisites: N3 connected by USB (stock composition `2ca3:0020` is fine),
`adb`, `pyusb`, and OpenDJI `tools/duml` at `$OPENDJI_PATH` (default
`/home/lenny/Projekt/OpenDJI`).

```sh
python3 product/deploy_n3.py install --mod /path/to/mod_neo2_rc_spoof.so
python3 product/deploy_n3.py status
python3 product/deploy_n3.py uninstall
```

`install` performs:
1. DCS bootstrap tar → root ADB over USB (no TCP ADB listener).
2. `adb push` of `product/device/*` + new mod to `/data/local/odji/`.
3. DCS trigger in root/dji_services context: runs `odji-install.sh`:
   backs up pre-install `/vendor/mod_neo2_rc_spoof.so` + reads original
   `fswitch`, deploys new mod to `/vendor` (remount rw → copy → ro), installs
   `/data/dji/b.sh` + sys_perf hooks, writes canonical flags, starts service.
4. Verifies `/vendor` md5 matches the supplied build and prints status.

## On-device CLI

```sh
sh /data/local/odji/odji-ctl.sh status
sh /data/local/odji/odji-ctl.sh manual          # spoof+air+allow-manual+buttons
sh /data/local/odji/odji-ctl.sh normal          # spoof+air only; Manual clamped
sh /data/local/odji/odji-ctl.sh test on|off     # cage only: allow handoff/failsafe-release flags
sh /data/local/odji/odji-ctl.sh restore-stock   # uninstall + restore vendor/fswitch/UI
```

Default profile is `manual`. Logs: `/data/local/odji/{service,boot,ui_hardened,
fswitch,install,uninstall,neo2-rc-spoof}.log`.

## Important limitations / handover notes

- **Exploit bootstrap unavoidable:** DCS/`sys_perf` perma-root hooks are still
  the boot entry point; the product makes them minimal and removes TCP ADB
  exposure, but this is not a Google/DJI-supported service integration.
- **Pre-install vendor backup caveat:** `odji-install.sh` backs up whatever is
  currently at `/vendor/mod_neo2_rc_spoof.so`. On this N3 the file was already
  replaced during research; true factory-stock restore should come from the
  full N3 vendor partition backup (`~/goggles-backup/n3-20261212-full/vendor.img`)
  or a known stock copy. Do not overwrite a known-good stock backup.
- **fswitch policy:** Manual rig keeps `fswitch_selection_2_0=0x00`; uninstaller
  restores `0x07` and logs readback when Neo 2 is linked.
- **UI truthfulness:** while Bumblebee HID is open the mod reports synthetic
  connected/100%; on HID loss it reports offline/0 and stops local injection.
  Do not treat the synthetic 100% as RF link-quality evidence.
- **Failsafe/RTH/handoff are not verified live yet.** Keep Motion 3 off while
  flying with Bumblebee (simultaneous controllers prevented lift on
  2026-12-31). Before giving to other pilots, complete
  `product/tests/cage-failsafe-plan.md` in a cage/props-off with physical
  battery cutoff.
- **Battery:** keep-awake prevents idle suspend/auto-shutdown, not battery
  exhaustion; charge N3 before flights.
- **Uninstall hook cleanup** matches hook filenames containing `odji` or
  `data...b.sh`; verify `/blackbox/system/sys_perf/*` afterwards.
