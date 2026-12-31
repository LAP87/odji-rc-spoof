#!/system/bin/sh
D=/data/local/odji
touch $D/neo2-rc-spoof-spoof $D/neo2-rc-air $D/neo2-rc-allow-manual $D/neo2-rc-buttons $D/odji-manual-profile
rm -f $D/neo2-rc-handoff $D/neo2-rc-failsafe-release $D/rc-kill
chmod 644 $D/neo2-rc-spoof-spoof $D/neo2-rc-air $D/neo2-rc-allow-manual $D/neo2-rc-buttons $D/odji-manual-profile
