#!/system/bin/sh
# Ensure exactly one hardened dji_glasses is running in full CPU cgroup.
D=/data/local/odji
LOG=$D/ui.log
set -- $(pidof dji_glasses)
if [ $# -ne 1 ]; then
  if [ $# -gt 0 ]; then
    echo "$(date +%H:%M:%S) killing $# dji_glasses instances" >>"$LOG"
    kill -9 "$@" 2>/dev/null
    sleep 1
  fi
  rm -f "$D/main.lock" "$D/state"
  /system/bin/setsid /system/bin/sh "$D/run_ui_hardened.sh" >>"$D/ui_hardened.log" 2>&1 </dev/null &
  sleep 3
fi
for p in $(pidof dji_glasses); do
  echo "$p" > /dev/cpuctl/cgroup.procs 2>/dev/null
done
