# Mapping a new drone / goggles / controller: runbook

Goal: add a new target **without guessing** and without weakening the
fail-closed defaults. A new aircraft/goggles target is a strict target profile
(`targets/README.md`, installed as `/data/local/odji/targets/<id>.conf`), with
its own identity offset/type, backend/host, payload map, button layout and
Manual gate; the built-in reference is `neo2_n3`. Do discovery read-only first,
keep air injection off until the target payload/route is proven, and record
every claim with evidence. Pair this document with `OPEN_DJI_HINTS.md` and
`docs/ARCHITECTURE.md`.

## 0. Non-negotiables

- Props off; no arm/start/CSC/button-bit injection; motor path physically
  unable to spin for powered bench work. See `SAFETY.md`.
- Keep `neo2-rc-air` **absent** until a specific props-off air-path test is
  agreed; keep `neo2-rc-allow-manual` absent until a Manual-gate test.
- Start with `profiles/templates/observer_only_generic_hid.conf`
  (`backend=none`, `identity=none`).
- Do not overwrite `/vendor/tg_*`; back up the original vendor mod; leave
  `/vendor` `ro`; restore FC params and cleanup after any test.
- One change/claim at a time; write down what is verified vs template.

## 1. Inventory and prior-art triage (do this before touching hardware)

1. Record target identity:
   - drone model / firmware / product type / serial prefix (if visible);
   - goggles model (`e3t_zv300` N3 vs `e3t_zv902` G3 etc), firmware/build;
   - controller family (FPV RC3-like, RC-N3/RC-N2 standard, Motion, other
     ELRS/EdgeTX USB-HID radio);
   - transceiver / O4 link if present.
2. Read the OpenDJI hints index (`OPEN_DJI_HINTS.md`). Priority reading:
   - `docs/neo2-rc-spoof-workplan.md` (W1–W6 + Gate 0–4)
   - `findings/controllers/neo2-rc-spoof-live.md` (§6 is the proven N3/Neo2
     example; do not copy facts to another fw/drone without re-testing)
   - `analysis/subagents/neo2-rc-spoof/w1-rc-ingress.md` (identity, ingress,
     `0x06/0x05` flags)
   - `analysis/subagents/neo2-rc-spoof/w2-relay.md` (air route, payload/
     arm/failsafe)
   - `analysis/subagents/neo2-rc-spoof/w5-neo2-gating.md` (Manual gating/
     bench protocol)
   - `analysis/subagents/neo2-rc-spoof/w6-integration.md` (mod/safety gates)
   - protocol findings: `findings/protocol/duml-and-duss.md`,
     `duml-commands-reference.md`, `g3-mb-route-map.md`,
     `g3-usb-duml-and-duss-shell.md`, `findings/sdr/radio-control-and-telemetry.md`.
3. Check whether another OpenDJI branch/report already covers the exact
   goggle fw/build or drone; note differences (e.g. N3 vs G3 offsets, live
   agent hashes).

## 2. Controller mapping routine (new ELRS / EdgeTX / USB-HID radio)

1. Put the controller in USB **HID joystick** mode (not storage/serial/RF).
2. On host:
   ```sh
   lsusb
   cat /proc/bus/input/devices
   python3 tools/probe_evdev.py
   python3 tools/probe_evdev.py /dev/input/eventN
   # optional captures:
   getevent -lt /dev/input/eventN
   ```
   In OpenDJI, `tools/controllers/bumblebee_hid.py` + `test_bumblebee_hid.py`
   show the canonical classic EdgeTX HID descriptor/parser pattern; new
   controllers may have different VID/PID/name, axis codes or button codes.
3. Fill a copy of `profiles/templates/observer_only_generic_hid.conf`:
   - `device.vid`, `device.pid`, `device.name` (unique substring)
   - `axis.roll/pitch/throttle/yaw/arm/mode/aux1/aux2` (usually 0..7)
   - `axis.arm_threshold`, `axis.mode_debounce_ms`, `axis.deadband`,
     `invert.*`; adjust `axis.*` for swapped gimbals/modes.
   - keep `backend=none`, `identity=none`.
4. Verify on host HID: center/limits of sticks, throttle low, 3-pos mode
   values (0 / ~1024 / ~2048), arm switch 0/2048, all buttons and combos,
   aux dials. If applicable, mirror the channel layout in an EdgeTX profile
   like `edgetx/model02.yml`; verify Internal RF = OFF if battery-saving.
5. Only after host verification, install the profile on goggles and check
   observer/state log with **no air/identity flags**; confirm mod opens the
   right `/dev/input/eventN` and logs stable values.

## 3. Goggles identity / ingress routine

1. Read-only baseline: tail logs (`/blackbox/system/system.log`,
   `/blackbox/flight*/sdrs/S2Whole-*.log`, etc.) using OpenDJI
   `tools/controllers/rc_watch.sh` patterns; check `dji_glasses`,
   `dji_gfsk_agent`, `dji_sys`, `gfsk_stick_fwd`, `RCProductTypeManager`,
   `SpecialManager`, `GfskManager`, `report_pigeon_state_2_wlm`, `wl_mgr`.
2. Respect SELinux/service domain: if ADB `su` cannot read/kill, use the
   OpenDJI service-context agent pattern (`findings/root-and-security/`,
   `g3-mb-route-map.md`) and clean it up afterwards. Do not reboot/erase.
3. Determine controller identity path:
   - `getFpvRCInfoSync` sends DUSS `0x00/0xFF` to peer host `0x0d01` and
     `strstr`s response for `rcjs170 / rcss170 / rcs231 / rm220 / rc221 /
     rc171` → RC type (OpenDJI `w1-rc-ingress.md`).
   - UI classes/category & Manual availability (`w1`/`w5`).
   - If target uses another RC class or firmware, `identity=rc171` may be
     wrong; keep `identity=none` until the right adapter/offsets are derived.
4. Manual gating: check goggle Custom Mode path and FC switch params (Neo 2
   example: `fswitch_selection_2_0`, `fpv_mode_type_0`,
   `manual_limit_enable_0`; `0x03/F8` read / `0x03/F9` write, `0x03/0x2A`
   pre-confirm — see `findings/controllers/neo2-rc-spoof-live.md` §6 and
   `w2-relay.md`). Always record before/after and restore.

## 4. Air relay / drone payload mapping routine

1. Read `w2-relay.md` §2–§5; identify how the target drone/air unit receives
   RC state from goggles:
   - `gfsk_stick_fwd` / `0x01/0x02` ingest vs goggle-local UI-only paths;
   - `dji_sys` route table (`/etc/dji.json` `rc_hosts`, `glass_service.gls_sdr`,
     `sub_devices`, `/bulk/s2` vs WLM/SDRS);
   - for Neo 2/N3 the stock Sparrow2 firmware accepts push `0x01/0x02` at
     host `0x0e00` and writes a DUML `0x0e→0xc3` flight frame into HIGH_TRA
     (see live findings §6). **Other targets may use different host IDs,
     message ids, byte layouts, or require auth/pairing.**
2. Safe candidate discovery:
   - props off; aircraft on bench/linked only as needed;
   - build neutral 13-byte frames with `rc_build_neutral_payload_ex`;
   - test one candidate host/route at a time with `neo2-rc-air` and a short
     timeout; observe OSD/flight logs (`0x03/0x43` `flyc_state` byte30 for
     Neo 2; other targets may expose other telemetry) and ensure motors stay
     off (`b32=0` etc).
   - never send arm/start/button patterns during discovery.
3. Map fields systematically:
   - **mode**: change `payload.mode.normal/sport/manual` and observe target
     mode/OSD; record mapping and FC prerequisites (Neo 2: 2/3/1; `fswitch=0x00`
     required for Manual; value 0 undefined);
   - **axes**: one axis at a time, small deflection, props off, verify
     channel order/sign/scale against target telemetry/OSD; record goldens;
   - **gimbal/aux**: determine whether 5th 11-bit channel is gimbal dial or a
     separate command; current `rc_core` folds aux1/aux2 into one ch4;
   - **buttons/arm/start**: do not guess. Capture stock controller frames
     (where possible with `dbg.gfsk_msg_rc_gls`/`dbg.gfsk_msg_gls_rc`, see
     OpenDJI `w2-relay.md` / `w1-rc-ingress.md` §3.2) or equivalent bench
     capture; decode `payload[11]/[12]` and `0x06/0x05` flag bits; write
     golden tests. Neo 2 arm/stop: throttle low + Start/Stop double-press in
     Manual; CSC in N/S; see `w5-neo2-gating.md` and `w2-relay.md` §5.3.
   - **failsafe**: test HID loss, `rc-kill`, spoof disable, UI crash/hang,
     stream stop with props off/motors blocked; document target behavior
     (RTH/land/hover/unknown). Do not assume neutral one frame or stream stop
     is safe.
4. If the target uses a different frame format/host/route: add a **new codec
   or adapter** in `src/` with host unit tests and golden bytes; do not abuse
   `payload.*` fields for incompatible layouts. Update profile keys/docs and
   `profiles/README.md` support matrix (verified vs template/unverified).

## 5. Encode the result as a profile and document evidence

1. Create `profiles/<controller>_<drone>_<goggles>.conf` from the reference
   `bumblebee_neo2_n3.conf`; keep runtime flags documented (never bypassable).
2. Add a short section to `research/` (copy the live findings style) with:
   - target/goggle/controller models + firmware/builds;
   - evidence table: claim / ✅ verified / ⚠️ static / ❌ unverified;
   - exact host IDs/route, payload hex goldens, mode map, axis map, OSD
     flyc_state values, FC params before/after;
   - what is still unknown (buttons/arm/failsafe);
   - cleanup/restore notes.
3. Update `profiles/README.md` matrix; add tests for any new codec/profile
   behavior; rebuild `dist/` and update `SHA256SUMS.txt` only after tests.
4. Commit with explicit status (“template/unverified”, “props-off verified”,
   etc.) — never imply flight safety.

## 6. Evidence template

```text
Target: <drone model> fw <...> product <...>
Goggles: <model> fw <...> build <...>
Controller: <model> VID:PID <....:....> name "<...>" HID descriptor <...>
Profile: profiles/<...>.conf  (backend=..., identity=...)
Air path: host <0x....> msg_id <0x........> len <...> via <...>
Golden payloads:
  neutral: <hex>
  mode normal/sport/manual: <hex> -> OSD flyc_state <...>
  axes roll/pitch/throttle/yaw: <evidence / direction>
  buttons/arm: <NOT SENT / capture evidence>
Failsafe evidence: <HID loss / kill / stream stop behavior, props off>
Restore: FC params before/after; vendor mod md5; hooks=0; flags removed
Status: <offline/host/bench props-off/NO-GO flight>
```

## 7. Command crib

```sh
# This repo
python3 tools/probe_evdev.py
python3 -m pytest tools/test_bumblebee_hid.py
sh src/test_host.sh
OUT=../build sh src/build.sh
# Optional state path:
# N2_STATE_DIR=/data/local/odji OUT=../build sh src/build.sh

# OpenDJI sibling checkout helpers (read-only/live watches)
tail -f ... /blackbox/system/system.log   # via adb/service-context pattern
sh tools/controllers/rc_watch.sh          # follow RC/pairing events
python3 tools/controllers/rc_usb_probe.py # USB/DUML read-only probe
python3 tools/duml/...                    # DUML frame tools (see tools/duml/README.md)
```

Remember: **all air-path tests stay props-off/unarmed until the gates in
`SAFETY.md` and `ADVERSARIAL_REVIEW.md` pass; there is no 100% safe flight
claim.**
