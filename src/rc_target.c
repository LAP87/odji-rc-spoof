#include "rc_target.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define RC_TARGET_DEFAULT_ID "neo2_n3"

/* Bits in _present: every required target field must be explicitly present
 * for a file-defined target. Built-in targets fill all bits themselves. */
enum {
    TP_ID = 1u << 0,
    TP_PLATFORM = 1u << 1,
    TP_FIRMWARE = 1u << 2,
    TP_BACKEND = 1u << 3,
    TP_IDENTITY = 1u << 4,
    TP_IDENTITY_UPDATE = 1u << 5,
    TP_IDENTITY_TYPE = 1u << 6,
    TP_IDENTITY_OFFSET = 1u << 7,
    TP_DUSS_HOST = 1u << 8,
    TP_STICK_MODE = 1u << 9,
    TP_MODE_NORMAL = 1u << 10,
    TP_MODE_SPORT = 1u << 11,
    TP_MODE_MANUAL = 1u << 12,
    TP_BUTTONS = 1u << 13,
    TP_MANUAL_FSWITCH = 1u << 14,
    TP_ALL = (1u << 15) - 1u,
};

static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' ||
                     e[-1] == '\r' || e[-1] == '\n')) {
        *--e = '\0';
    }
    return s;
}

static int parse_u32(const char *s, uint32_t min, uint32_t max, uint32_t *out)
{
    char *end = NULL;
    errno = 0;
    unsigned long v = strtoul(s, &end, 0);
    if (errno || !end || *end != '\0' || v < min || v > max) return -1;
    *out = (uint32_t)v;
    return 0;
}

static int valid_id(const char *s)
{
    size_t n = strlen(s);
    if (n == 0 || n >= RC_TARGET_ID_MAX) return 0;
    if (!(s[0] >= 'a' && s[0] <= 'z')) return 0;
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
            return 0;
    }
    return 1;
}

static int copy_str(char *dst, size_t dstsz, const char *v)
{
    if (!v || !*v || strlen(v) >= dstsz) return -1;
    snprintf(dst, dstsz, "%s", v);
    return 0;
}

const char *rc_target_default_id(void)
{
    return RC_TARGET_DEFAULT_ID;
}

void rc_target_clear(rc_target_t *t)
{
    if (!t) return;
    memset(t, 0, sizeof *t);
}

static void target_fill_common(rc_target_t *t)
{
    snprintf(t->backend, sizeof t->backend, "duss_0e00");
    snprintf(t->identity, sizeof t->identity, "rc171");
    snprintf(t->identity_update, sizeof t->identity_update, "updateRCInfo");
    t->identity_type = 6; /* FPV Remote Controller 3 */
    t->duss_host = 0x0e00;
    rc_payload_cfg_default(&t->payload);
    snprintf(t->buttons, sizeof t->buttons, "rc3_s13");
    t->manual_fswitch = 0x00; /* FC fswitch_selection_2_0=0x00 for Manual */
}

void rc_target_default(rc_target_t *t)
{
    if (!t) return;
    rc_target_clear(t);
    target_fill_common(t);
    snprintf(t->id, sizeof t->id, "neo2_n3");
    snprintf(t->platform, sizeof t->platform, "zv300");
    snprintf(t->firmware, sizeof t->firmware, "1.0.1500");
#ifdef N2_IDENTITY_OFFSET
    t->identity_offset = N2_IDENTITY_OFFSET;
#else
    t->identity_offset = 0x134; /* N3 fw1500 */
#endif
    t->_present = TP_ALL;
}

static void target_fill_neo2_g3(rc_target_t *t)
{
    rc_target_clear(t);
    target_fill_common(t);
    snprintf(t->id, sizeof t->id, "neo2_g3");
    snprintf(t->platform, sizeof t->platform, "zv902");
    snprintf(t->firmware, sizeof t->firmware, "1.0.1600");
    t->identity_offset = 0x134; /* G3 fw1600 libapp_util getRCType/updateRCInfo */
    t->_present = TP_ALL;
}

static void target_fill_neo2_g2(rc_target_t *t)
{
    rc_target_clear(t);
    target_fill_common(t);
    snprintf(t->id, sizeof t->id, "neo2_g2");
    snprintf(t->platform, sizeof t->platform, "zv900");
    snprintf(t->firmware, sizeof t->firmware, "1.15.0");
    snprintf(t->identity_update, sizeof t->identity_update,
             "updateRCProductType");
    t->identity_offset = 0x114; /* G2 fw 10.00.81.98 getRCType field 276 */
    t->_present = TP_ALL;
}

int rc_target_parse(const char *text, rc_target_t *t)
{
    if (!text || !t) return -1;
    char buf[16384];
    size_t len = strlen(text);
    if (len == 0 || len >= sizeof buf) return -1;
    memcpy(buf, text, len + 1);

    char *save = NULL;
    for (char *line = strtok_r(buf, "\n", &save); line;
         line = strtok_r(NULL, "\n", &save)) {
        char *s = trim(line);
        if (!*s || *s == '#' || *s == ';') continue;
        char *eq = strchr(s, '=');
        if (!eq) return -1;
        *eq = '\0';
        char *k = trim(s);
        char *v = trim(eq + 1);
        if (!*k || !*v) return -1;
        uint32_t u;

        if (!strcmp(k, "target.id")) {
            if (!valid_id(v)) return -1;
            snprintf(t->id, sizeof t->id, "%s", v);
            t->_present |= TP_ID;
        } else if (!strcmp(k, "target.platform")) {
            if (copy_str(t->platform, sizeof t->platform, v) != 0) return -1;
            t->_present |= TP_PLATFORM;
        } else if (!strcmp(k, "target.firmware")) {
            if (copy_str(t->firmware, sizeof t->firmware, v) != 0) return -1;
            t->_present |= TP_FIRMWARE;
        } else if (!strcmp(k, "backend")) {
            if (copy_str(t->backend, sizeof t->backend, v) != 0) return -1;
            t->_present |= TP_BACKEND;
        } else if (!strcmp(k, "identity")) {
            if (copy_str(t->identity, sizeof t->identity, v) != 0) return -1;
            t->_present |= TP_IDENTITY;
        } else if (!strcmp(k, "identity.update")) {
            if (copy_str(t->identity_update, sizeof t->identity_update, v) != 0)
                return -1;
            t->_present |= TP_IDENTITY_UPDATE;
        } else if (!strcmp(k, "identity.type")) {
            if (parse_u32(v, 0, 15, &u) != 0) return -1;
            t->identity_type = (uint8_t)u;
            t->_present |= TP_IDENTITY_TYPE;
        } else if (!strcmp(k, "identity.offset")) {
            if (parse_u32(v, 0, 0x100000, &u) != 0) return -1;
            t->identity_offset = u;
            t->_present |= TP_IDENTITY_OFFSET;
        } else if (!strcmp(k, "duss.host")) {
            if (parse_u32(v, 0, 0xffff, &u) != 0) return -1;
            t->duss_host = (uint16_t)u;
            t->_present |= TP_DUSS_HOST;
        } else if (!strcmp(k, "payload.stick_mode")) {
            if (parse_u32(v, 0, 7, &u) != 0) return -1;
            t->payload.stick_mode = (uint8_t)u;
            t->_present |= TP_STICK_MODE;
        } else if (!strcmp(k, "payload.mode.normal")) {
            if (parse_u32(v, 0, 3, &u) != 0) return -1;
            t->payload.mode_normal = (uint8_t)u;
            t->_present |= TP_MODE_NORMAL;
        } else if (!strcmp(k, "payload.mode.sport")) {
            if (parse_u32(v, 0, 3, &u) != 0) return -1;
            t->payload.mode_sport = (uint8_t)u;
            t->_present |= TP_MODE_SPORT;
        } else if (!strcmp(k, "payload.mode.manual")) {
            if (parse_u32(v, 0, 3, &u) != 0) return -1;
            t->payload.mode_manual = (uint8_t)u;
            t->_present |= TP_MODE_MANUAL;
        } else if (!strcmp(k, "buttons.layout")) {
            if (copy_str(t->buttons, sizeof t->buttons, v) != 0) return -1;
            t->_present |= TP_BUTTONS;
        } else if (!strcmp(k, "manual.fswitch_selection")) {
            if (!strcmp(v, "none")) {
                t->manual_fswitch = RC_TARGET_FSWITCH_NONE;
            } else {
                if (parse_u32(v, 0, 0xff, &u) != 0) return -1;
                t->manual_fswitch = (uint16_t)u;
            }
            t->_present |= TP_MANUAL_FSWITCH;
        } else {
            /* strict: typo/unknown key fails closed */
            return -1;
        }
    }
    return 0;
}

int rc_target_validate(const rc_target_t *t)
{
    if (!t) return -1;
    if ((t->_present & TP_ALL) != TP_ALL) return -1;
    if (!valid_id(t->id) || !t->platform[0] || !t->firmware[0]) return -1;
    if (strcmp(t->backend, "duss_0e00") && strcmp(t->backend, "none"))
        return -1;
    if (strcmp(t->identity, "rc171") && strcmp(t->identity, "none"))
        return -1;
    if (strcmp(t->identity_update, "updateRCInfo") &&
        strcmp(t->identity_update, "updateRCProductType"))
        return -1;
    if (t->identity_type > 15) return -1;
    if (t->identity_offset > 0x100000 || (t->identity_offset & 3u) != 0)
        return -1;
    if (!strcmp(t->identity, "rc171") && t->identity_offset == 0) return -1;
    if (!strcmp(t->backend, "duss_0e00") && t->duss_host == 0) return -1;
    if (t->payload.stick_mode > 7) return -1;
    if (t->payload.mode_normal > 3 || t->payload.mode_sport > 3 ||
        t->payload.mode_manual > 3) return -1;
    if (strcmp(t->buttons, "rc3_s13") && strcmp(t->buttons, "none")) return -1;
    if (t->manual_fswitch > RC_TARGET_FSWITCH_NONE) return -1;
    return 0;
}

int rc_target_load(const char *path, rc_target_t *t)
{
    if (!path || !t) return -1;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    char buf[16385];
    ssize_t n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0) return -1;
    if ((size_t)n >= sizeof buf - 1) return -1;
    buf[n] = '\0';
    return rc_target_parse(buf, t);
}

int rc_target_resolve(const char *id, const char *dir, rc_target_t *t)
{
    if (!t) return -1;
    if (!id || !*id) id = RC_TARGET_DEFAULT_ID;
    if (!valid_id(id)) return -1;
    int builtin = !strcmp(id, "neo2_n3") || !strcmp(id, "neo2_g3") ||
                  !strcmp(id, "neo2_g2");
    if (!strcmp(id, "neo2_n3")) rc_target_default(t);
    else if (!strcmp(id, "neo2_g3")) target_fill_neo2_g3(t);
    else if (!strcmp(id, "neo2_g2")) target_fill_neo2_g2(t);
    else rc_target_clear(t);

    int found = 0;
    if (dir && *dir) {
        char path[512];
        int n = snprintf(path, sizeof path, "%s/%s.conf", dir, id);
        if (n < 0 || (size_t)n >= sizeof path) return -1;
        if (access(path, F_OK) == 0) {
            if (rc_target_load(path, t) != 0) return -1;
            found = 1;
        }
    }
    if (!builtin && !found) return -1;
    if (rc_target_validate(t) != 0) return -1;
    if (strcmp(t->id, id) != 0) return -1;
    return 0;
}

int rc_target_apply(const rc_target_t *t, rc_profile_t *p)
{
    if (!t || !p || rc_target_validate(t) != 0) return -1;
    p->payload = t->payload;
    p->duss_host = t->duss_host;
    /* Explicit `none` in a controller profile is an observer/bench safety
     * disable; everything else comes from the selected target profile. */
    if (!(p->has_backend && !strcmp(p->backend, "none")))
        snprintf(p->backend, sizeof p->backend, "%s", t->backend);
    if (!(p->has_identity && !strcmp(p->identity, "none"))) {
        if (strlen(t->identity) >= sizeof p->identity) return -1;
        memcpy(p->identity, t->identity, strlen(t->identity) + 1);
    }
    return 0;
}
