#!/system/bin/sh
# Tiny on-device control CLI.
D=/data/local/odji
start_service() {
  if [ -f "$D/service.pid" ] && kill -0 "$(cat "$D/service.pid")" 2>/dev/null; then return 0; fi
  /system/bin/setsid /system/bin/sh "$D/odji-service.sh" >/dev/null 2>&1 </dev/null &
  sleep 2
}
case "$1" in
  status)
    echo "profile=$(cat "$D/profile" 2>/dev/null || echo unset)"
    echo "service_pid=$(cat "$D/service.pid" 2>/dev/null || echo none)"
    echo "ui=$(pidof dji_glasses)"
    echo "vendor: $(md5sum /vendor/mod_neo2_rc_spoof.so 2>/dev/null)"
    echo "flags:"; ls "$D"/neo2-rc-* 2>/dev/null | grep -v -E '\.log|\.state'
    echo "otg=$(cat /sys/class/typec_usb_0/typec_usb/otg_state 2>/dev/null)"
    echo "--- service.log"; tail -8 "$D/service.log" 2>/dev/null
    echo "--- fswitch.log"; tail -5 "$D/fswitch.log" 2>/dev/null
    ;;
  manual)
    echo manual > "$D/profile"
    touch "$D/neo2-rc-allow-manual" "$D/neo2-rc-buttons" "$D/odji-manual-profile"
    start_service
    echo "profile=manual; fswitch will be verified 0x00 when Neo 2 links"
    ;;
  normal)
    echo normal > "$D/profile"
    rm -f "$D/neo2-rc-allow-manual" "$D/neo2-rc-buttons" "$D/odji-manual-profile"
    echo "profile=normal (fswitch left as-is; uninstall restores 0x07)"
    ;;
  test)
    case "$2" in
      on) touch "$D/odji-test-mode"; echo "test-mode on (handoff/failsafe-release flags allowed; props-off/cage only)" ;;
      off) rm -f "$D/odji-test-mode" "$D/neo2-rc-handoff" "$D/neo2-rc-failsafe-release"; echo "test-mode off" ;;
      *) echo "usage: $0 test on|off" ;;
    esac
    ;;
  restart-service)
    [ -f "$D/service.pid" ] && kill "$(cat "$D/service.pid")" 2>/dev/null
    sleep 1
    start_service
    echo "service restarted"
    ;;
  restore-stock)
    sh "$D/odji-uninstall.sh"
    ;;
  *)
    echo "usage: $0 status|manual|normal|test on|off|restart-service|restore-stock"
    ;;
esac
