#!/system/bin/sh
# On-device product installer. Run as root in DCS/dji_services context.
D=/data/local/odji
B=$D/backup
V=/vendor/mod_neo2_rc_spoof.so
N=$D/mod_neo2_rc_spoof.new.so
LOG=$D/install.log
exec >>"$LOG" 2>&1
echo "=== odji-install $(date) uid=$(id -u)"
[ "$(id -u)" = "0" ] || { echo "ERROR: needs root"; exit 1; }
[ -f "$N" ] || { echo "ERROR: missing $N"; exit 1; }
mkdir -p "$B"
if [ ! -f "$B/mod_neo2_rc_spoof.preinstall.so" ]; then
  cp "$V" "$B/mod_neo2_rc_spoof.preinstall.so" && md5sum "$V" > "$B/preinstall.md5"
  echo "backed up pre-install vendor mod"
fi
if [ ! -f "$B/fswitch.original.txt" ]; then
  timeout 12 /system/bin/duss_shell msg_send host_id=0x300 cmd_set=0x3 cmd_id=0xf8 data=0x28665bfd01 > "$B/fswitch.original.txt" 2>&1
fi
cp "$N" "$D/mod_neo2_rc_spoof.current.so"
chmod 755 "$D"/odji-*.sh "$D/run_ui_hardened.sh" 2>/dev/null
# boot bootstrap + sys_perf hooks (exploit-based root/boot bootstrap)
cp "$D/odji-bootstrap.sh" /data/dji/b.sh
chmod 755 /data/dji/b.sh
for d in 0 1 2 3; do
  dir="/blackbox/system/sys_perf/$d"
  mkdir -p "$dir" 2>/dev/null
  for f in "$dir"/ktop.log.999990*; do
    [ -e "$f" ] || continue
    case "$f" in *odji*|*data*b.sh*) rm -f "$f" ;; esac
  done
  for i in 1 2 3 4; do
    touch "$dir/ktop.log.999990${i};x=\${PATH:0:1};sh \${x}data\${x}dji\${x}b.sh"
  done
done
[ -f "$D/profile" ] || echo manual > "$D/profile"
# deploy mod
mount -o remount,rw /vendor || { echo "ERROR: /vendor remount rw failed"; exit 1; }
cp "$N" "$V" && chmod 755 "$V" && sync
mount -o remount,ro /vendor
md5sum "$V" > "$D/install.state"
cat "$D/install.state"
# canonical flags for current profile
touch "$D/neo2-rc-spoof-spoof" "$D/neo2-rc-air"
if [ "$(cat "$D/profile")" = "manual" ]; then
  touch "$D/neo2-rc-allow-manual" "$D/neo2-rc-buttons" "$D/odji-manual-profile"
else
  rm -f "$D/neo2-rc-allow-manual" "$D/neo2-rc-buttons" "$D/odji-manual-profile"
fi
rm -f "$D/neo2-rc-handoff" "$D/neo2-rc-failsafe-release" "$D/rc-kill"
chmod 644 "$D"/neo2-rc-* "$D"/odji-manual-profile 2>/dev/null
# start service now (replaces old service/helper)
if [ -f "$D/service.pid" ]; then kill "$(cat "$D/service.pid")" 2>/dev/null; fi
if [ -f "$D/fswitch.pid" ]; then kill "$(cat "$D/fswitch.pid")" 2>/dev/null; fi
/system/bin/setsid /system/bin/sh "$D/odji-service.sh" >/dev/null 2>&1 </dev/null &
sleep 3
echo "installed version=$(grep -a 'mod loaded: neo2-rc-spoof' "$D/loader.log" 2>/dev/null | tail -1)"
echo "done"
