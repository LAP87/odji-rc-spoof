#!/system/bin/sh
# Product daemon (runs in DCS/root context from boot hook):
#  - holds otg_state=3 + shutdown marker (keep-awake)
#  - enforces canonical flags from /data/local/odji/profile (manual|normal)
#  - watches/restarts the single hardened dji_glasses with full CPU cgroup
#  - runs fswitch=0x00 verifier in manual profile
D=/data/local/odji
LOG=$D/service.log
PID=$D/service.pid
OTG=/sys/class/typec_usb_0/typec_usb/otg_state
mkdir -p "$D" /data/sysmode 2>/dev/null
touch /data/sysmode/ac103_disable_shutdown 2>/dev/null
echo $$ > "$PID"
chmod 644 "$PID" 2>/dev/null
exec >>"$LOG" 2>&1
echo "=== odji-service start $$ $(date)"

# stop stale helper instances if known
if [ -f "$D/fswitch.pid" ]; then kill "$(cat "$D/fswitch.pid")" 2>/dev/null; fi
/system/bin/setsid /system/bin/sh "$D/odji-fswitch.sh" >/dev/null 2>&1 </dev/null &
echo $! > "$D/fswitch.pid"

# stop stock UI service once
setprop dji.glasses_service 0

while true; do
  # keep-awake
  [ "$(cat "$OTG" 2>/dev/null)" = "3" ] || echo 3 > "$OTG" 2>/dev/null

  # canonical flags from profile
  P=$(cat "$D/profile" 2>/dev/null)
  touch "$D/neo2-rc-spoof-spoof" "$D/neo2-rc-air"
  rm -f "$D/rc-kill"
  [ -f "$D/odji-test-mode" ] || rm -f "$D/neo2-rc-handoff" "$D/neo2-rc-failsafe-release"
  if [ "$P" = "manual" ]; then
    touch "$D/neo2-rc-allow-manual" "$D/neo2-rc-buttons" "$D/odji-manual-profile"
  else
    rm -f "$D/neo2-rc-allow-manual" "$D/neo2-rc-buttons" "$D/odji-manual-profile"
  fi
  chmod 644 "$D/neo2-rc-spoof-spoof" "$D/neo2-rc-air" "$D/neo2-rc-allow-manual" "$D/neo2-rc-buttons" "$D/odji-manual-profile" 2>/dev/null

  # UI watchdog: exactly one hardened instance
  set -- $(pidof dji_glasses)
  if [ $# -ne 1 ]; then
    [ $# -gt 0 ] && kill -9 "$@" 2>/dev/null
    sleep 1
    rm -f "$D/main.lock" "$D/state"
    /system/bin/setsid /system/bin/sh "$D/run_ui_hardened.sh" >>"$D/ui_hardened.log" 2>&1 </dev/null &
    sleep 3
  fi
  for p in $(pidof dji_glasses); do
    echo "$p" > /dev/cpuctl/cgroup.procs 2>/dev/null
  done
  sleep 2
done
