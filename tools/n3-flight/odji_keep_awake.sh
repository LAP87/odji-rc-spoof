#!/system/bin/sh
N=/sys/class/typec_usb_0/typec_usb/otg_state
P=/data/local/odji/keep_awake.pid
L=/data/local/odji/keep_awake.log
mkdir -p /data/sysmode 2>/dev/null
touch /data/sysmode/ac103_disable_shutdown 2>/dev/null
[ -f "$P" ] && kill $(cat "$P") 2>/dev/null
echo $$ > "$P" 2>/dev/null
echo 3 > "$N" 2>/dev/null
echo "$(date +%H:%M:%S) start $$" >> "$L"
while true; do
[ "$(cat "$N" 2>/dev/null)" != 3 ] && echo 3 > "$N" 2>/dev/null
sleep 2
done
