/* rc_target — aircraft / goggles target profile for FPV RC3 Spoofer.
 *
 * A controller profile (`neo2-rc.conf` / `fpv-rc3.conf`) maps the USB/HID
 * radio. A target profile describes what the goggles/aircraft side expects:
 * identity type/offset/update API, DUSS host/backend, payload mode map,
 * button layout and Manual gating requirements. Built-ins: neo2_n3 (first),
 * neo2_g3, neo2_g2; additional targets are loaded strictly from
 * `<target-dir>/<id>.conf` and fail closed.
 */
#ifndef RC_TARGET_H
#define RC_TARGET_H

#include <stdint.h>
#include "rc_core.h"
#include "rc_profile.h"

#define RC_TARGET_ID_MAX 32
#define RC_TARGET_PLATFORM_MAX 16
#define RC_TARGET_FIRMWARE_MAX 24
#define RC_TARGET_BACKEND_MAX 24
#define RC_TARGET_IDENTITY_MAX 24
#define RC_TARGET_BUTTONS_MAX 24

/* manual.fswitch_selection value meaning "no FC fswitch requirement". */
#define RC_TARGET_FSWITCH_NONE 0x100u

typedef struct {
    char id[RC_TARGET_ID_MAX];
    char platform[RC_TARGET_PLATFORM_MAX];
    char firmware[RC_TARGET_FIRMWARE_MAX];
    char backend[RC_TARGET_BACKEND_MAX];
    char identity[RC_TARGET_IDENTITY_MAX];
    char identity_update[RC_TARGET_IDENTITY_MAX]; /* updateRCInfo | updateRCProductType */
    uint8_t identity_type;       /* RC_TYPE, e.g. 6 = RC171 */
    uint32_t identity_offset;    /* RCProductTypeManager type field offset; valid byte is +4 */
    uint16_t duss_host;          /* target DUSS host, e.g. 0x0e00 */
    rc_payload_cfg_t payload;
    char buttons[RC_TARGET_BUTTONS_MAX]; /* "rc3_s13" or "none" */
    uint16_t manual_fswitch;     /* expected fswitch_selection_2_0, or NONE */
    uint32_t _present;           /* parser completeness bitmask (internal) */
} rc_target_t;

const char *rc_target_default_id(void);
void rc_target_clear(rc_target_t *t);
void rc_target_default(rc_target_t *t);
/* Parse keys into *t (existing values are kept for keys not present). Strict:
 * syntax/range/unknown key fails closed. */
int rc_target_parse(const char *text, rc_target_t *t);
int rc_target_validate(const rc_target_t *t);
int rc_target_load(const char *path, rc_target_t *t);
/* Resolve target id: built-in neo2_n3 works without a file; an optional
 * <dir>/<id>.conf overlays/defines it. Unknown ids require a valid file. */
int rc_target_resolve(const char *id, const char *dir, rc_target_t *t);
/* Apply target defaults to an effective profile. A controller profile may
 * explicitly disable identity/backend with "none" (safe observer mode); other
 * legacy target keys in the controller profile are superseded by the target. */
int rc_target_apply(const rc_target_t *t, rc_profile_t *p);

#endif
