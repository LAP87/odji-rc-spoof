#!/system/bin/sh
D=/data/local/odji
setprop dji.glasses_service 0
sleep 2
for p in $(pidof dji_glasses); do kill -9 $p; done
sleep 2
rm -f $D/loader.log $D/state $D/main.lock
/system/bin/setsid /system/bin/sh $D/run_ui_hardened.sh >>$D/ui_hardened.log 2>&1 </dev/null &
sleep 3
for p in $(pidof dji_glasses); do echo $p > /dev/cpuctl/cgroup.procs; done
echo "ui=$(pidof dji_glasses)" >> $D/boot.log
