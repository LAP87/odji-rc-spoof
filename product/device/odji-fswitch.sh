#!/system/bin/sh
# Keep Neo 2 fswitch_selection_2_0=0x00 while profile=manual; verify by readback.
D=/data/local/odji
LOG=$D/fswitch.log
DSU="/system/bin/duss_shell msg_send host_id=0x300 cmd_set=0x3"
last=""
while true; do
  if [ -f "$D/profile" ] && [ "$(cat "$D/profile" 2>/dev/null)" = "manual" ]; then
    R=$(timeout 12 $DSU cmd_id=0xf8 data=0x28665bfd01 2>&1)
    if echo "$R" | grep -q 'peer_host 0x300'; then
      if ! echo "$R" | grep -q '28 66 5b fd 00'; then
        timeout 12 $DSU cmd_id=0xf9 data=0x28665bfd00 >>"$LOG" 2>&1
        sleep 1
        R=$(timeout 12 $DSU cmd_id=0xf8 data=0x28665bfd01 2>&1)
      fi
      if echo "$R" | grep -q '28 66 5b fd 00'; then
        [ "$last" = "00" ] || echo "$(date +%H:%M:%S) fswitch=0x00 verified" >>"$LOG"
        last=00
      else
        echo "$(date +%H:%M:%S) fswitch verify failed" >>"$LOG"
        last=fail
      fi
    fi
  else
    last=""
  fi
  sleep 10
done
