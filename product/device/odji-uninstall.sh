#!/system/bin/sh
# Restore pre-install vendor mod, stock FC fswitch=0x07, remove boot hooks/flags/UI.
D=/data/local/odji
B=$D/backup
V=/vendor/mod_neo2_rc_spoof.so
LOG=$D/uninstall.log
exec >>"$LOG" 2>&1
echo "=== odji-uninstall $(date) uid=$(id -u)"
for f in service.pid fswitch.pid keep_awake.pid; do
  [ -f "$D/$f" ] && kill "$(cat "$D/$f")" 2>/dev/null
done
rm -f "$D/service.pid" "$D/fswitch.pid" "$D/keep_awake.pid"
# remove product flags/profile so service cannot re-enable
rm -f "$D/neo2-rc-spoof-spoof" "$D/neo2-rc-air" "$D/neo2-rc-allow-manual" \
      "$D/neo2-rc-buttons" "$D/neo2-rc-handoff" "$D/neo2-rc-failsafe-release" \
      "$D/rc-kill" "$D/odji-manual-profile" "$D/profile"
# remove boot hooks + bootstrap
rm -f /data/dji/b.sh
for d in 0 1 2 3; do
  for f in /blackbox/system/sys_perf/$d/ktop.log.999990*; do
    [ -e "$f" ] || continue
    case "$f" in *odji*|*data*b.sh*) rm -f "$f" ;; esac
  done
done
# restore vendor mod
if [ -f "$B/mod_neo2_rc_spoof.preinstall.so" ]; then
  mount -o remount,rw /vendor
  cp "$B/mod_neo2_rc_spoof.preinstall.so" "$V"
  chmod 755 "$V"
  sync
  mount -o remount,ro /vendor
  md5sum "$V" > "$D/uninstall.vendor.md5"
else
  echo "WARN: no pre-install backup; /vendor left untouched"
fi
# restore stock FC parameter (Manual=0x00 -> stock 0x07) and verify when linked
timeout 12 /system/bin/duss_shell msg_send host_id=0x300 cmd_set=0x3 cmd_id=0xf9 data=0x28665bfd07 > "$D/backup/fswitch.restore.txt" 2>&1
timeout 12 /system/bin/duss_shell msg_send host_id=0x300 cmd_set=0x3 cmd_id=0xf8 data=0x28665bfd01 >> "$D/backup/fswitch.restore.txt" 2>&1
# restart stock UI
for p in $(pidof dji_glasses); do kill -9 "$p" 2>/dev/null; done
sleep 2
setprop dji.glasses_service 1
echo "done; check $D/backup/fswitch.restore.txt for readback"
