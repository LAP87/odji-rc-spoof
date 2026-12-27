# OpenDJI hint index — where to look when mapping a new target

Paths below are relative to a sibling OpenDJI checkout (the upstream research
repo): `https://github.com/LAP87/OpenDJI` (local bench path
`/home/lenny/Projekt/OpenDJI`). Start here before writing new code; most of
the protocol and live-surface work already exists there.

## Topic → OpenDJI file / section

| Question / task | OpenDJI location | What to use it for |
|---|---|---|
| Overall workstreams, gates and decision tree | `docs/neo2-rc-spoof-workplan.md` | W1–W6 definitions, Gate 0–4 ladder, safety constraints |
| Live Bumblebee HID mapping + N3/Neo2 baseline + air-path breakthrough | `findings/controllers/neo2-rc-spoof-live.md` | §1 HID descriptor/axis map; §2 Motion3/Neo2 baseline; §5 B1 live test; §6 `0x0e00`/`0x01/0x02` air path, `flyc_state` mode map, FC params, rate/cgroup notes |
| Workstream summary + open questions | `analysis/subagents/neo2-rc-spoof/README.md` | High-level findings and next experiments |
| Goggles RC ingress: `gfsk_stick_fwd`, DUSS `0x01/0x02`/`0x06/0x05`, RC identity strings, button flags, UI category/manual gating | `analysis/subagents/neo2-rc-spoof/w1-rc-ingress.md` | RC types/registry, `device_info` string match, payload layout, `pushParameterCB` C1/C2/record flags, candidate hook points |
| Air relay: DUSS/DUML routing, HIGH_TRA, WLM/SDRS, payload bytes, arm/start sequence, failsafe gaps | `analysis/subagents/neo2-rc-spoof/w2-relay.md` | §2 ingress, §3 payload layouts/bytes, §5 arm/start-stop/CSC/emergency stop, §5.3/§6 live-capture plan, route tables |
| USB-C OTG/HID bridge constraints, Bumblebee HID descriptor, evdev/layout, VBUS/topology, SELinux/service boundaries | `analysis/subagents/neo2-rc-spoof/w3-hid-bridge.md` | Host-mode expectations, input node discovery, raw usbfs fallback, safety/allowlist |
| FPV RC3 2.4 GHz/ELRS link, pairing/authentication evidence, fallback route | `analysis/subagents/neo2-rc-spoof/w4-rc3-link.md` | Whether RF capture/emulation is needed; modem/nRF UART4 topology |
| Neo 2 / Digital Transceiver Manual-mode gating, official RC3 manual citations, B0–B6 bench protocol | `analysis/subagents/neo2-rc-spoof/w5-neo2-gating.md` | Mode switch N/S/M, Manual enable path, arm/stop double-press, throttle-stick hardware note, bench stages B0–B6 |
| Mod architecture, config/status/log conventions, safety invariants S1–S12, test matrix, Gate 0–4 details | `analysis/subagents/neo2-rc-spoof/w6-integration.md` | Mod design, fail-closed rules, failsafe/watchdog/kill requirements, integration gates |
| Bumblebee HID live capture details on Alioth | `analysis/subagents/neo2-rc-spoof/bumblebee-hid-live-alioth.md` | Descriptor hex, evdev/ABS/KEY mapping, live axis/switch/button observations |
| Motion 3 / Neo 2 linked telemetry baseline | `analysis/subagents/neo2-rc-spoof/live-linked-motion3-neo2-n3.md` | `rc221`/stick mode 6, peer records, RCSignalPercent, O4 telemetry baseline |
| DUML/DUSS framing and command catalog | `findings/protocol/duml-and-duss.md`, `findings/protocol/duml-commands-reference.md`, `tools/duml/README.md` | Frame format, CRC, command sets, hash-param conventions (`0x03/F8/F9`, `0x03/0x2A`, OSD `0x03/0x43`) |
| G3/N3 MB route map, LSM/service-domain boundaries, host IDs | `findings/protocol/g3-mb-route-map.md` | MB hosts/routes, service domain restrictions, why user-space `su` may not access MB/DUSS |
| DUML shell over USB / DUSS shell usage | `findings/protocol/g3-usb-duml-and-duss-shell.md` | Read-only probing/shell patterns and transport caveats |
| GFSK agent / modem / Sparrow2 telemetry and UART | `findings/sdr/radio-control-and-telemetry.md` | `dji_gfsk_agent`, `/dev/ttyS1`, `S2Whole` logs, modem ownership, RF/telemetry paths |
| Root/persistence and service-context technique | `findings/root-and-security/n3-root-and-persistence.md`, `findings/root-and-security/g3-root-and-comparison.md` | N3/G3 root paths, service-domain constraints, recovery/backup notes |
| RC-N3/N2/Motion/standard controller live surface | `docs/rc-and-motion-usb.md`, `findings/controllers/rc-n3-and-rc151.md`, `analysis/subagents/rc-n3-probe/` | Standard controller identity/UDP/USB probing, RC-N3 behavior, read-only probes |
| Host watch/probe tooling | `tools/controllers/rc_watch.sh`, `tools/controllers/rc_usb_probe.py`, `tools/controllers/bumblebee_hid.py`, `tools/controllers/rcn3_aoacap_parse.py` | Live log watching, USB/DUML probes, HID parsing/replay, RC-N3 capture parsing |
| N3/G3 firmware artifacts/decomp references | `analysis/subagents/neo2-rc-spoof/2026-12-26_neo2-usb-lsusb.txt`, `2026-12-26_neo2-if4-passive-6s.jsonl`; `artifacts/` / decomp paths in `findings/` | USB descriptors/IF4 passive capture and function-address pointers used by W1/W2 |

## Grep seeds for a new target

```sh
# OpenDJI root
rg -n "device_info|rc171|rc221|rm220|rc331|rc151|SpecialManager|pushParameterCB|gfsk_stick_fwd|HIGH_TRA|0x0e00|0x1c00|fswitch_selection|manual_limit_enable|flyc_state|0x03/0x43|C1|C2|record|start/stop|CSC" \
  findings docs analysis tools
```

Look for an existing **live** section for your exact goggle fw/build and drone
before assuming a Neo 2/N3 fact carries over. Note fw differences called out in
OpenDJI (e.g. N3 0900/1000 vs G3 1400; G3 live `dji_gfsk_agent` md5 differs
from archive).

## Related files in this repo

- `docs/NEW_TARGET_MAPPING.md` — step-by-step mapping runbook
- `docs/ARCHITECTURE.md` — profile/adapter layers
- `profiles/README.md` — profile keys + support matrix
- `docs/SAFETY.md`, `docs/ADVERSARIAL_REVIEW.md` — safety flags and gates
