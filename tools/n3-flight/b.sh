#!/system/bin/sh
D=/data/local/odji
B=$(cat /proc/sys/kernel/random/boot_id 2>/dev/null)
[ "$B" = "$(cat $D/last_boot 2>/dev/null)" ] && exit 0
echo "$B" > $D/last_boot
setprop service.adb.root 1
setprop service.adb.tcp.port 5555
setprop sys.usb.config none
sleep 1
setprop sys.usb.config rndis,mass_storage,bulk,acm,adb
/system/bin/setsid /system/bin/sh $D/odji_boot.sh >/dev/null 2>&1 </dev/null &
