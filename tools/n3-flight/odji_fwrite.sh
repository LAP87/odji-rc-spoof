#!/system/bin/sh
L=/data/local/odji/fswitch_manual.log
timeout 10 /system/bin/duss_shell msg_send host_id=0x300 cmd_set=0x3 cmd_id=0xf9 data=0x28665bfd00 >>$L 2>&1
sleep 1
timeout 10 /system/bin/duss_shell msg_send host_id=0x300 cmd_set=0x3 cmd_id=0xf8 data=0x28665bfd01 >>$L 2>&1
