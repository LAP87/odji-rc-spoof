#!/usr/bin/env python3
"""Probe Linux evdev joysticks/gamepads to build an odji-rc-spoof profile.

Read-only helper (requires python-evdev on the host):
  python3 tools/probe_evdev.py              # list input devices
  python3 tools/probe_evdev.py /dev/input/eventN  # detail + profile starter

Use it on the host (or over adb shell via getevent) to identify VID/PID,
device-name substring, axis codes and button codes for a new controller,
then fill a copy of profiles/templates/observer_only_generic_hid.conf.
"""
import sys
import evdev


def show_list():
    for path in evdev.list_devices():
        try:
            d = evdev.InputDevice(path)
        except Exception:
            continue
        caps = d.capabilities()
        if evdev.ecodes.EV_ABS in caps or evdev.ecodes.EV_KEY in caps:
            print(f"{path}: name={d.name!r} phys={d.phys!r}")
        d.close()


def show_detail(path):
    d = evdev.InputDevice(path)
    print(f"# device {path}")
    print(f"# name: {d.name}")
    print(f"# phys: {d.phys}")
    try:
        info = d.info
        print(f"# bus={info.bustype:04x} vendor={info.vendor:04x} product={info.product:04x} version={info.version:04x}")
    except Exception:
        pass
    caps = d.capabilities()
    abs_codes = caps.get(evdev.ecodes.EV_ABS, [])
    print("# axes:")
    for code, absinfo in abs_codes:
        print(f"#   {evdev.ecodes.ABS.get(code, code)} ({code}): value={absinfo.value} min={absinfo.min} max={absinfo.max} fuzz={absinfo.fuzz} flat={absinfo.flat}")
    keys = caps.get(evdev.ecodes.EV_KEY, [])
    print(f"# keys: {len(keys)} (first 24: {[evdev.ecodes.KEY.get(k, str(k)) for k in keys[:24]]})")
    print("\n# starter profile (observer-only; fill/verify before copying):")
    try:
        info = d.info
        print(f"device.vid=0x{info.vendor:04x}")
        print(f"device.pid=0x{info.product:04x}")
    except Exception:
        print("device.vid=0x0000\ndevice.pid=0x0000")
    print("# device.name=<use a unique substring of the name above>")
    print("axis.roll=0\naxis.pitch=1\naxis.throttle=2\naxis.yaw=3")
    print("axis.arm=4\naxis.mode=5\naxis.aux1=6\naxis.aux2=7")
    print("axis.arm_threshold=1024\naxis.mode_debounce_ms=80\naxis.deadband=0.03")
    print("invert.roll=0\ninvert.pitch=0\ninvert.throttle=0\ninvert.yaw=0")
    print("payload.stick_mode=3\npayload.mode.normal=2\npayload.mode.sport=3\npayload.mode.manual=1")
    print("duss.host=0x0e00\nbackend=none\nidentity=none")
    d.close()


if __name__ == "__main__":
    if len(sys.argv) == 1:
        show_list()
    elif len(sys.argv) == 2:
        show_detail(sys.argv[1])
    else:
        print(__doc__)
        sys.exit(2)
