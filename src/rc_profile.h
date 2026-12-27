/* rc_profile — config-driven controller/target profile for odji-rc-spoof.
 *
 * Loads a small strict key=value file (`neo2-rc.conf`) so the same mod can be
 * pointed at other USB-HID controllers, goggle identity adapters, DUSS hosts
 * and air payload maps without recompiling. Safety runtime flags remain
 * hard-coded and are NOT bypassable by this file:
 *   neo2-rc-spoof-spoof (identity), neo2-rc-air (air frames), rc-kill.
 */
#ifndef RC_PROFILE_H
#define RC_PROFILE_H

#include <stdint.h>
#include "rc_core.h"

#define RC_PROFILE_NAME_MAX 48

typedef struct {
    uint16_t device_vid;
    uint16_t device_pid;
    char device_name[RC_PROFILE_NAME_MAX]; /* substring match */
    rc_config_t core;
    rc_payload_cfg_t payload;
    uint16_t duss_host;                    /* e.g. 0x0e00 */
    char backend[24];                      /* "duss_0e00" or "none" */
    char identity[16];                     /* "rc171" or "none" */
} rc_profile_t;

void rc_profile_default(rc_profile_t *p);
/* Parse text into *p (defaults already loaded by caller; only keys present
 * override). Returns 0 on success, -1 on syntax/range/unknown key error. */
int rc_profile_parse(const char *text, rc_profile_t *p);
/* Load file into *p (caller initializes defaults; returns 0 success, -1 error). */
int rc_profile_load(const char *path, rc_profile_t *p);

#endif
