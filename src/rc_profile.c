#include "rc_profile.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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

static int parse_bool(const char *s, int *out)
{
    uint32_t v;
    if (parse_u32(s, 0, 1, &v) != 0) return -1;
    *out = (int)v;
    return 0;
}

void rc_profile_default(rc_profile_t *p)
{
    if (!p) return;
    memset(p, 0, sizeof *p);
    p->device_vid = 0x1209;
    p->device_pid = 0x4f54;
    snprintf(p->device_name, sizeof p->device_name, "Bumblebee");
    rc_config_default(&p->core);
    snprintf(p->target, sizeof p->target, "neo2_n3");
    rc_payload_cfg_default(&p->payload);
    p->duss_host = 0x0e00;
    snprintf(p->backend, sizeof p->backend, "duss_0e00");
    snprintf(p->identity, sizeof p->identity, "rc171");
}

static int valid_target_id(const char *s)
{
    size_t n = strlen(s);
    if (n == 0 || n >= RC_PROFILE_TARGET_MAX) return 0;
    if (!(s[0] >= 'a' && s[0] <= 'z')) return 0;
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
            return 0;
    }
    return 1;
}

int rc_profile_parse(const char *text, rc_profile_t *p)
{
    if (!text || !p) return -1;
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
        float f;
        char *end = NULL;

        if (!strcmp(k, "device.vid")) {
            if (parse_u32(v, 0, 0xffff, &u) != 0) return -1;
            p->device_vid = (uint16_t)u;
        } else if (!strcmp(k, "device.pid")) {
            if (parse_u32(v, 0, 0xffff, &u) != 0) return -1;
            p->device_pid = (uint16_t)u;
        } else if (!strcmp(k, "device.name")) {
            if (strlen(v) >= sizeof p->device_name) return -1;
            snprintf(p->device_name, sizeof p->device_name, "%s", v);
        } else if (!strcmp(k, "target.id")) {
            if (!valid_target_id(v)) return -1;
            snprintf(p->target, sizeof p->target, "%s", v);
        } else if (!strcmp(k, "axis.roll")) {
            if (parse_u32(v, 0, RC_AXIS_COUNT - 1, &u) != 0) return -1;
            p->core.axis_roll = (int)u;
        } else if (!strcmp(k, "axis.pitch")) {
            if (parse_u32(v, 0, RC_AXIS_COUNT - 1, &u) != 0) return -1;
            p->core.axis_pitch = (int)u;
        } else if (!strcmp(k, "axis.throttle")) {
            if (parse_u32(v, 0, RC_AXIS_COUNT - 1, &u) != 0) return -1;
            p->core.axis_throttle = (int)u;
        } else if (!strcmp(k, "axis.yaw")) {
            if (parse_u32(v, 0, RC_AXIS_COUNT - 1, &u) != 0) return -1;
            p->core.axis_yaw = (int)u;
        } else if (!strcmp(k, "axis.arm")) {
            if (parse_u32(v, 0, RC_AXIS_COUNT - 1, &u) != 0) return -1;
            p->core.axis_arm = (int)u;
        } else if (!strcmp(k, "axis.mode")) {
            if (parse_u32(v, 0, RC_AXIS_COUNT - 1, &u) != 0) return -1;
            p->core.axis_mode = (int)u;
        } else if (!strcmp(k, "axis.aux1")) {
            if (parse_u32(v, 0, RC_AXIS_COUNT - 1, &u) != 0) return -1;
            p->core.axis_aux1 = (int)u;
        } else if (!strcmp(k, "axis.aux2")) {
            if (parse_u32(v, 0, RC_AXIS_COUNT - 1, &u) != 0) return -1;
            p->core.axis_aux2 = (int)u;
        } else if (!strcmp(k, "axis.arm_threshold")) {
            if (parse_u32(v, 0, RC_ABS_MAX, &u) != 0) return -1;
            p->core.arm_threshold = (int)u;
        } else if (!strcmp(k, "axis.mode_debounce_ms")) {
            if (parse_u32(v, 0, 2000, &u) != 0) return -1;
            p->core.mode_debounce_ms = (int)u;
        } else if (!strcmp(k, "axis.deadband")) {
            errno = 0;
            f = strtof(v, &end);
            if (errno || !end || *end != '\0' || f < 0.0f || f > 0.5f)
                return -1;
            p->core.deadband = f;
        } else if (!strcmp(k, "invert.roll")) {
            if (parse_bool(v, &p->core.invert_roll) != 0) return -1;
        } else if (!strcmp(k, "invert.pitch")) {
            if (parse_bool(v, &p->core.invert_pitch) != 0) return -1;
        } else if (!strcmp(k, "invert.throttle")) {
            if (parse_bool(v, &p->core.invert_throttle) != 0) return -1;
        } else if (!strcmp(k, "invert.yaw")) {
            if (parse_bool(v, &p->core.invert_yaw) != 0) return -1;
        } else if (!strcmp(k, "payload.stick_mode")) {
            if (parse_u32(v, 0, 7, &u) != 0) return -1;
            p->payload.stick_mode = (uint8_t)u;
        } else if (!strcmp(k, "payload.mode.normal")) {
            if (parse_u32(v, 0, 3, &u) != 0) return -1;
            p->payload.mode_normal = (uint8_t)u;
        } else if (!strcmp(k, "payload.mode.sport")) {
            if (parse_u32(v, 0, 3, &u) != 0) return -1;
            p->payload.mode_sport = (uint8_t)u;
        } else if (!strcmp(k, "payload.mode.manual")) {
            if (parse_u32(v, 0, 3, &u) != 0) return -1;
            p->payload.mode_manual = (uint8_t)u;
        } else if (!strcmp(k, "duss.host")) {
            if (parse_u32(v, 0, 0xffff, &u) != 0) return -1;
            p->duss_host = (uint16_t)u;
        } else if (!strcmp(k, "backend")) {
            if (strcmp(v, "duss_0e00") && strcmp(v, "none")) return -1;
            if (strlen(v) >= sizeof p->backend) return -1;
            snprintf(p->backend, sizeof p->backend, "%s", v);
            p->has_backend = 1;
        } else if (!strcmp(k, "identity")) {
            if (strcmp(v, "rc171") && strcmp(v, "none")) return -1;
            if (strlen(v) >= sizeof p->identity) return -1;
            snprintf(p->identity, sizeof p->identity, "%s", v);
            p->has_identity = 1;
        } else {
            /* strict: typo/unknown key fails closed */
            return -1;
        }
    }
    return 0;
}

int rc_profile_load(const char *path, rc_profile_t *p)
{
    if (!path || !p) return -1;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    char buf[16385];
    ssize_t n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0) return -1;
    if ((size_t)n >= sizeof buf - 1) return -1;
    buf[n] = '\0';
    return rc_profile_parse(buf, p);
}
