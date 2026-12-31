#!/system/bin/sh
export ODJI_STATE_DIR=/data/local/odji
export ODJI_MODS_DIR=/vendor
export LD_PRELOAD=/vendor/mod_sounds.so:/vendor/libodji_loader.so:/vendor/mod_neo2_rc_spoof.so:/vendor/osd_hook.so
exec /system/bin/dji_glasses -g -f
