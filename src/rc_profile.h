/* rc_profile — strict controller profile for FPV RC3 Spoofer.
 *
 * Loads a small strict key=value file (`neo2-rc.conf`, legacy filename kept)
 * describing the USB-HID radio/axis map and selecting `target.id`. Aircraft/
 * goggles fields (identity/type/offset, backend/DUSS host, payload map,
 * buttons/Manual gate) live in the target profile (`rc_target.h`). Safety
 * runtime gates remain hard-coded and are NOT bypassable by this file.
 */
#ifndef RC_PROFILE_H
#define RC_PROFILE_H

#include <stdint.h>
#include "rc_core.h"

#define RC_PROFILE_NAME_MAX 48
#define RC_PROFILE_TARGET_MAX 32

typedef struct {
    uint16_t device_vid;
    uint16_t device_pid;
    char device_name[RC_PROFILE_NAME_MAX]; /* substring match */
    rc_config_t core;
    char target[RC_PROFILE_TARGET_MAX];    /* target profile id, e.g. neo2_n3 */
    rc_payload_cfg_t payload;              /* effective target payload */
    uint16_t duss_host;                    /* effective target host, e.g. 0x0e00 */
    char backend[24];                      /* "duss_0e00" or "none" */
    char identity[16];                     /* "rc171" or "none" */
    int has_backend;                       /* explicit legacy key present */
    int has_identity;                      /* explicit legacy key present */
} rc_profile_t;

void rc_profile_default(rc_profile_t *p);
/* Parse text into *p (defaults already loaded by caller; only keys present
 * override). Returns 0 on success, -1 on syntax/range/unknown key error. */
int rc_profile_parse(const char *text, rc_profile_t *p);
/* Load file into *p (caller initializes defaults; returns 0 success, -1 error). */
int rc_profile_load(const char *path, rc_profile_t *p);

#endif
