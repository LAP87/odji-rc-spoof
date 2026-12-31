#!/system/bin/sh
D=/data/local/odji
exec >> $D/boot.log 2>&1
echo "boot $(date)"
sleep 20
sh $D/odji_flags.sh
[ -f $D/keep_awake.pid ] && kill $(cat $D/keep_awake.pid) 2>/dev/null
/system/bin/setsid /system/bin/sh $D/odji_keep_awake.sh >/dev/null 2>&1 </dev/null &
/system/bin/setsid /system/bin/sh $D/odji_fswitch_manual.sh >/dev/null 2>&1 </dev/null &
/system/bin/setsid /system/bin/sh $D/odji_ui.sh >/dev/null 2>&1 </dev/null &
