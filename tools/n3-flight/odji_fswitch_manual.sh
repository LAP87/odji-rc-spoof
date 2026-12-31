#!/system/bin/sh
M=/data/local/odji/odji-manual-profile
while [ -f "$M" ]; do
R=$(timeout 10 /system/bin/duss_shell msg_send host_id=0x300 cmd_set=0x3 cmd_id=0xf8 data=0x28665bfd01 2>&1)
if echo "$R" | grep -q "peer_host 0x300"; then
echo "$R" | grep -q "28 66 5b fd 00" && exit 0
sh /data/local/odji/odji_fwrite.sh
fi
sleep 10
done
