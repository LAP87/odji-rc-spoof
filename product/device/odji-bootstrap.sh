#!/system/bin/sh
# Exploit boot hook target (/data/dji/b.sh). Runs once per boot_id.
D=/data/local/odji
BOOT=$(cat /proc/sys/kernel/random/boot_id 2>/dev/null)
[ -n "$BOOT" ] && [ -f "$D/last_boot" ] && [ "$(cat "$D/last_boot" 2>/dev/null)" = "$BOOT" ] && exit 0
[ -n "$BOOT" ] && echo "$BOOT" > "$D/last_boot"
# USB-only root ADB (do not open TCP ADB)
setprop service.adb.tcp.port ""
setprop persist.adb.tcp.port ""
setprop service.adb.root 1
setprop sys.usb.config none
sleep 1
setprop sys.usb.config rndis,mass_storage,bulk,acm,adb
if [ -f "$D/service.pid" ]; then kill "$(cat "$D/service.pid")" 2>/dev/null; fi
/system/bin/setsid /system/bin/sh "$D/odji-service.sh" >/dev/null 2>&1 </dev/null &
