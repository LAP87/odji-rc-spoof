/*
 * fpv-rc3-spoof — strict FPV Remote Controller 3 (rc171/type 6) spoof and
 * 13-byte S13 stick/mode injector for DJI goggles.
 *
 * Reads the configured USB-HID controller evdev node (strict allowlist), maps
 * axes with rc_core, enforces SB=N/S/M and SF=ARM interlock, and injects
 * target-profiled DUSS 0x01/0x02 frames (default Neo 2 / N3 Sparrow2 host
 * 0x0e00) only when BOTH identity and air gates are enabled. Manual mode is
 * clamped to Normal unless allowed. HID loss defaults to an explicit RC3
 * Pause/RTH long-press fallback (safe-neutral opt-out); kill/air-off/spoof-off
 * send a short safe-neutral burst (Normal, throttle low, C2 mid) and stop
 * injection; HID reconnect requires fresh events before air injection resumes.
 * No RF, no vendor code, no /system writes. MIT, original code.
 *
 * Public product name: FPV RC3 Spoofer. Internal N2_* state/file names are
 * kept as legacy compatibility aliases for existing N3 installations.
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <pthread.h>
#include <time.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <linux/input.h>
#include <dlfcn.h>

#ifdef N2_TG_MOD
#include "tg.h"
#include "tg_status.h"
#else
#include "api.h"
#endif
#include "rc_core.h"
#include "rc_profile.h"
#include "rc_target.h"

#ifndef N2_STATE_DIR
#define N2_STATE_DIR "/data/local/odji"
#endif
#ifndef N2_IDENTITY_OFFSET
#define N2_IDENTITY_OFFSET 0x134 /* legacy default; target profiles own this */
#endif
#define N2_TARGET_DIR   N2_STATE_DIR "/targets"
#define N2_LOG          N2_STATE_DIR "/neo2-rc-spoof.log"
#define N2_STATE        N2_STATE_DIR "/neo2-rc-spoof.state"
#define N2_KILL         N2_STATE_DIR "/rc-kill"
#define N2_SPOOF        N2_STATE_DIR "/neo2-rc-spoof-spoof"
#define N2_AIR          N2_STATE_DIR "/neo2-rc-air"
#define N2_ALLOW_MANUAL N2_STATE_DIR "/neo2-rc-allow-manual"
#define N2_BUTTONS      N2_STATE_DIR "/neo2-rc-buttons"
#define N2_FAILSAFE_RELEASE N2_STATE_DIR "/neo2-rc-failsafe-release"
#define N2_HANDOFF N2_STATE_DIR "/neo2-rc-handoff"
#define N2_SAFE_NEUTRAL N2_STATE_DIR "/neo2-rc-safe-neutral"
#define N2_CONF         N2_STATE_DIR "/neo2-rc.conf"
#define N2_NEUTRAL_FRAMES 5
#define N2_NEUTRAL_SPACING_MS 20
#define N2_RTH_HOLD_MS 2500
#define N2_RTH_RELEASE_FRAMES 3
#define N2_RTH_SPACING_MS 20

static volatile int g_run;
static pthread_t g_thread;
static rc_core_t g_core;
static int g_log_fd = -1;
static int g_injected;
static int g_local_started;
static unsigned long g_inj_ok, g_inj_err;
static float g_aux; /* centered -1..1 from controller aux dial(s) */
static rc_profile_t g_profile;
static rc_target_t g_target;
static int g_profile_ok;
static int g_target_ok;
static volatile int g_handoff; /* latched HID-loss handoff to a real RC */
static volatile int g_hid_online; /* Bumblebee evdev currently open */
static int g_identity_done;

#ifdef N2_TG_MOD
static const tg_host *g_tg_host;
static char g_tg_status_path[256];
static char g_tg_status_last[512];
static int cfg_bool(const char *key, int def)
{
    char v[8];
    if (!g_tg_host || g_tg_host->cfg_get(NULL, key, v, sizeof v) <= 0)
        return def;
    return v[0] == '1';
}
static void cfg_str(const char *key, char *out, size_t outsz, const char *def)
{
    if (!out || outsz == 0) return;
    if (!g_tg_host || g_tg_host->cfg_get(NULL, key, out, outsz) <= 0 ||
        !out[0]) {
        snprintf(out, outsz, "%s", def ? def : "");
    }
}
#define FLAG_CFG(key, path, def) (cfg_bool(key, def) && access(N2_KILL, F_OK) != 0)
#else
#define FLAG_CFG(key, path, def) (access(path, F_OK) == 0 && access(N2_KILL, F_OK) != 0)
#endif

static int spoof_flag_present(void)
{
#ifdef N2_TG_MOD
    return cfg_bool("enabled", 1) && access(N2_KILL, F_OK) != 0;
#else
    return access(N2_SPOOF, F_OK) == 0 && access(N2_KILL, F_OK) != 0;
#endif
}

static int spoof_identity_active(void)
{
    return g_profile_ok && !strcmp(g_profile.identity, "rc171") &&
           spoof_flag_present() && !g_handoff;
}

static int spoof_active(void)
{
    return spoof_identity_active();
}

static int air_active(void)
{
    return spoof_active() && !strcmp(g_profile.backend, "duss_0e00") &&
           FLAG_CFG("air", N2_AIR, 0);
}

static int manual_allowed(void)
{
    return FLAG_CFG("manual", N2_ALLOW_MANUAL, 0);
}

/* Button-bit injection is opt-in for Normal/Sport bench tests. Manual mode
 * always needs C2/SF start-stop, so neo2-rc-allow-manual implies buttons too
 * (prevents the "SF never arms in Manual" footgun). */
static int target_buttons_supported(void)
{
    return g_target_ok && !strcmp(g_target.buttons, "rc3_s13");
}

static int buttons_active(void)
{
    return target_buttons_supported() && air_active() &&
           (FLAG_CFG("buttons", N2_BUTTONS, 0) || manual_allowed());
}

/* Opt-in test mode: on HID loss stop air injection immediately WITHOUT the
 * safe-neutral burst, so the FC sees RC stream loss and its own failsafe
 * (RTH/Hover/Landing per goggles settings) can be tested in the cage. */
static int failsafe_release(void)
{
    return FLAG_CFG("failsafe_release", N2_FAILSAFE_RELEASE, 0);
}

/* Default HID-loss fallback: send an RC3 Pause/RTH long press (bit7 held for
 * 2.5 s, centered sticks, Normal mode, C2 run state preserved) so the aircraft
 * returns home instead of receiving the old motor-stop safe-neutral burst.
 * Disable with Tinkerglass config rth_fallback=0 or legacy file
 * neo2-rc-safe-neutral to restore the old safe-neutral burst. */
static int rth_fallback_enabled(void)
{
    if (access(N2_KILL, F_OK) == 0) return 0;
    if (access(N2_SAFE_NEUTRAL, F_OK) == 0) return 0;
#ifdef N2_TG_MOD
    return cfg_bool("rth_fallback", 1);
#else
    return 1;
#endif
}

/* Opt-in Motion 3 / real-RC handoff: on Bumblebee HID loss stop injecting
 * WITHOUT a safe-neutral burst and release the identity/link interposers so
 * goggles can fall back to a real paired controller (e.g. Motion 3). This is
 * latched until the spoof flag is removed/re-added or the UI restarts; it is
 * bench/cage-test only until live-verified. */
static int handoff_enabled(void)
{
    return FLAG_CFG("handoff", N2_HANDOFF, 0);
}

/* --- B1 identity spoof: interpose exported libapp_util getters ---------- */
/* These run in LD_PRELOAD context inside dji_glasses. When the spoof flag is
 * absent (or rc-kill exists) every wrapper forwards to the real symbol. */

static int call_next_int(const char *sym, void *self, int fallback)
{
    int (*fn)(void *) = (int (*)(void *))dlsym(RTLD_NEXT, sym);
    return fn ? fn(self) : fallback;
}

__attribute__((visibility("default")))
int n2_rc_get_type(void *self) __asm__("_ZN20RCProductTypeManager9getRCTypeEv");
__attribute__((visibility("default")))
int n2_rc_get_type(void *self)
{
    if (spoof_identity_active())
        return g_target_ok ? g_target.identity_type : 6; /* rc171 = FPV RC3 */
    return call_next_int("_ZN20RCProductTypeManager9getRCTypeEv", self, 0);
}

__attribute__((visibility("default")))
int n2_rc_type_valid(void *self) __asm__("_ZN20RCProductTypeManager13isRCTypeValidEv");
__attribute__((visibility("default")))
int n2_rc_type_valid(void *self)
{
    if (spoof_identity_active()) return 1;
    return call_next_int("_ZN20RCProductTypeManager13isRCTypeValidEv", self, 0);
}

__attribute__((visibility("default")))
int n2_rc_is_standard(void *self) __asm__("_ZN20RCProductTypeManager20isStandardControllerEv");
__attribute__((visibility("default")))
int n2_rc_is_standard(void *self)
{
    if (spoof_identity_active()) return 0;
    return call_next_int("_ZN20RCProductTypeManager20isStandardControllerEv", self, 0);
}

__attribute__((visibility("default")))
int n2_rc_link_status(void *self) __asm__("_ZN19RCConnectionHandler15getRcLinkStatusEv");
__attribute__((visibility("default")))
int n2_rc_link_status(void *self)
{
    if (spoof_identity_active()) return g_hid_online ? 1 : 0;
    return call_next_int("_ZN19RCConnectionHandler15getRcLinkStatusEv", self, 0);
}

/* SpecialManager::specialRemoteControl calls setRCLinkStatus(false) when the
 * incoming stick mode changes from 255 to our synthetic mode 3.  That makes
 * the goggles OSD show "remote controller not connected" even though our
 * getRcLinkStatus() hook says connected.  Keep the link true while spoofing. */
__attribute__((visibility("default")))
void n2_rc_set_link(void *self, int connected) __asm__("_ZN19RCConnectionHandler15setRCLinkStatusEb");
__attribute__((visibility("default")))
void n2_rc_set_link(void *self, int connected)
{
    if (spoof_identity_active()) connected = g_hid_online ? 1 : 0;
    void (*fn)(void *, int) = (void (*)(void *, int))dlsym(RTLD_NEXT,
        "_ZN19RCConnectionHandler15setRCLinkStatusEb");
    if (fn) fn(self, connected);
}

__attribute__((visibility("default")))
int n2_gfsk_state(const void *self) __asm__("_ZNK11GfskManager12getGfskStateEv");
__attribute__((visibility("default")))
int n2_gfsk_state(const void *self)
{
    if (spoof_identity_active()) return g_hid_online ? 4 : 0;
    return call_next_int("_ZNK11GfskManager12getGfskStateEv", (void *)self, 0);
}

/* Without an RF RC peer, dji_glasses periodically computes RCSignalPercent=0
 * (Flag1=0, no Rc2Gls signal-quality push) and pushes 0 to the UI/OSD, which
 * keeps the yellow "RC not connected" warning even though link status and
 * RC_TYPE_RC171 are spoofed. Report a healthy signal while spoofing. */
__attribute__((visibility("default")))
unsigned char n2_rc_calc_signal(void *self, unsigned char rc2gls,
                                unsigned char gls2uav)
    __asm__("_ZN19RCConnectionHandler24calculateRcSignalPercentEhh");
__attribute__((visibility("default")))
unsigned char n2_rc_calc_signal(void *self, unsigned char rc2gls,
                                unsigned char gls2uav)
{
    if (spoof_identity_active()) return g_hid_online ? 100 : 0;
    unsigned char (*fn)(void *, unsigned char, unsigned char) =
        (unsigned char (*)(void *, unsigned char, unsigned char))
        dlsym(RTLD_NEXT, "_ZN19RCConnectionHandler24calculateRcSignalPercentEhh");
    return fn ? fn(self, rc2gls, gls2uav) : 0;
}

__attribute__((visibility("default")))
unsigned char n2_rc_get_signal(void *self)
    __asm__("_ZN19RCConnectionHandler18getRCSignalPercentEv");
__attribute__((visibility("default")))
unsigned char n2_rc_get_signal(void *self)
{
    if (spoof_identity_active()) return g_hid_online ? 100 : 0;
    unsigned char (*fn)(void *) =
        (unsigned char (*)(void *))dlsym(RTLD_NEXT,
            "_ZN19RCConnectionHandler18getRCSignalPercentEv");
    return fn ? fn(self) : 0;
}

static void n2_log(const char *fmt, ...);

/* Force the internal product type + push DeviceRCInfo once the spoof is
 * active. N3/G3 expose updateRCInfo(type) which stores type + valid and pushes
 * RC info. G2 fw 10.00.81.98 has no updateRCInfo: updateRCProductType(type)
 * creates the RCProductType and pushRCInfo() pushes it, while the type/valid
 * fields are stored directly at target offset +0/+4. At constructor time
 * CommandManager may not be ready yet, so retry at 1 Hz. */
static void force_identity(uint32_t now_ms)
{
    static uint32_t last_try;
    if (g_identity_done || !g_target_ok) return;
    if (last_try && now_ms - last_try < 1000) return;
    last_try = now_ms;
    void *(*get_inst)(void) = (void *(*)(void))dlsym(RTLD_DEFAULT,
        "_ZN20RCProductTypeManager11getInstanceEv");
    if (!get_inst) return;
    void *inst = get_inst();
    if (!inst) return;
    int type = g_target.identity_type;
    uint32_t off = g_target.identity_offset;
    volatile int *type_slot = (volatile int *)((char *)inst + off);
    volatile unsigned char *valid_slot =
        (volatile unsigned char *)((char *)inst + off + 4);
    if (*type_slot == type && *valid_slot) {
        g_identity_done = 1;
        return;
    }
    if (!strcmp(g_target.identity_update, "updateRCProductType")) {
        void (*upd_pt)(void *, int) = (void (*)(void *, int))dlsym(RTLD_DEFAULT,
            "_ZN20RCProductTypeManager19updateRCProductTypeE7RC_TYPE");
        void (*push)(void *) = (void (*)(void *))dlsym(RTLD_DEFAULT,
            "_ZN20RCProductTypeManager10pushRCInfoEv");
        if (!upd_pt || !push) return;
        upd_pt(inst, type);
        *type_slot = type;
        *valid_slot = 1;
        push(inst);
        if (*type_slot == type) {
            g_identity_done = 1;
            n2_log("identity pushed via updateRCProductType (type %d at offset 0x%x)",
                   type, off);
        }
        return;
    }
    void (*upd)(void *, int) = (void (*)(void *, int))dlsym(RTLD_DEFAULT,
        "_ZN20RCProductTypeManager12updateRCInfoE7RC_TYPE");
    if (!upd) return;
    upd(inst, type);
    if (*type_slot == type) {
        g_identity_done = 1;
        n2_log("identity pushed via updateRCInfo (type %d at offset 0x%x)",
               type, off);
    }
}

/* Called once after g_handoff is latched. Because spoof_active() is now false,
 * our symbol wrappers forward to the stock implementations. Clear the forced
 * RC link + cached type so stock GFSK/device-info detection can adopt the real
 * Motion 3 (or whatever controller is actually linked). */
static void release_spoof_for_handoff(void)
{
    void *(*get_rc)(void) = (void *(*)(void))dlsym(RTLD_DEFAULT,
        "_ZN19RCConnectionHandler11getInstanceEv");
    void (*set_link)(void *, int) = (void (*)(void *, int))dlsym(RTLD_NEXT,
        "_ZN19RCConnectionHandler15setRCLinkStatusEb");
    int old_type = -1, new_type = -1;
    void *rc = (get_rc && set_link) ? get_rc() : NULL;
    if (rc && set_link) {
        set_link(rc, 0);
    }
    void *(*get_pt)(void) = (void *(*)(void))dlsym(RTLD_DEFAULT,
        "_ZN20RCProductTypeManager11getInstanceEv");
    void *inst = get_pt ? get_pt() : NULL;
    if (inst && g_target_ok) {
        uint32_t off = g_target.identity_offset;
        volatile int *type_slot = (volatile int *)((char *)inst + off);
        volatile unsigned char *valid_slot =
            (volatile unsigned char *)((char *)inst + off + 4);
        old_type = *type_slot;
        if (!strcmp(g_target.identity_update, "updateRCProductType")) {
            void (*upd_pt)(void *, int) =
                (void (*)(void *, int))dlsym(RTLD_DEFAULT,
                    "_ZN20RCProductTypeManager19updateRCProductTypeE7RC_TYPE");
            void (*push)(void *) = (void (*)(void *))dlsym(RTLD_DEFAULT,
                "_ZN20RCProductTypeManager10pushRCInfoEv");
            if (upd_pt) upd_pt(inst, 0);
            *type_slot = 0;
            *valid_slot = 0;
            if (push) push(inst);
        } else {
            void (*upd)(void *, int) =
                (void (*)(void *, int))dlsym(RTLD_DEFAULT,
                    "_ZN20RCProductTypeManager12updateRCInfoE7RC_TYPE");
            if (upd) upd(inst, 0); /* unknown/none; stock detection re-adopts */
        }
        new_type = *type_slot;
    }
    g_identity_done = 0;
    n2_log("handoff: released spoof hooks (rc_link=0, cached type %d->%d; real RC detection resumed)",
           old_type, new_type);
}

/* Live-verified 2026-12-27 air path: send DUSS 0x01/0x02 (13-byte RC payload)
 * to host 0x0e00 (vt_gnd:0 / Sparrow2 AP). The stock Sparrow2 firmware accepts
 * cmd_type push on 0x01/0x02 without auth, stamps the live SSFN and writes a
 * 26-byte DUML frame (0x0e -> 0xc3 = flight:6) into the HIGH_TRA O4 ring.
 * The goggles local host 0x1c00 path is UI/OSD only and does not move the
 * aircraft. Use the already-connected GimbalManager DUSS client from
 * dji_glasses; duss_event_send is exported by libduml_frwk.so. */
struct n2_duss_ev {
    uint32_t msg_id;
    uint16_t machine;
    uint16_t host;
    uint32_t attr;
    uint16_t seq;
    uint16_t pad;
    uint32_t len;
    uint8_t payload[0x3f0];
};

static int n2_duss_client(void **out)
{
    static void **gm_inst;
    if (!gm_inst)
        gm_inst = (void **)dlsym(RTLD_DEFAULT, "_ZN13GimbalManager9mInstanceE");
    if (!gm_inst || !*gm_inst) return 0;
    void **slot = (void **)((char *)*gm_inst + 0x10);
    if (!*slot) return 0;
    *out = *slot;
    return 1;
}

static int inject_stick(const uint8_t payload[13])
{
    static int (*send_fn)(void *, void *);
    static int logged_ready;
    static uint16_t seq;
    if (!send_fn)
        send_fn = (int (*)(void *, void *))dlsym(RTLD_DEFAULT, "duss_event_send");
    if (strcmp(g_profile.backend, "duss_0e00") != 0) return -1;
    void *client = NULL;
    if (!send_fn || !n2_duss_client(&client)) {
        static int logged_fail;
        if (!logged_fail) {
            void **gm = (void **)dlsym(RTLD_DEFAULT,
                "_ZN13GimbalManager9mInstanceE");
            n2_log("air inject unavailable send_fn=%p gm_sym=%p gm=%p",
                   (void *)send_fn, (void *)gm, gm ? (void *)*gm : NULL);
            logged_fail = 1;
        }
        return -1;
    }
    if (!logged_ready) {
        n2_log("Sparrow2 air client ready host=%x",
               (unsigned)*(uint16_t *)client);
        logged_ready = 1;
    }
    struct n2_duss_ev ev;
    memset(&ev, 0, sizeof ev);
    ev.msg_id = 0x00010002u; /* cmd_set 0x01, cmd_id 0x02 */
    ev.machine = 0;
    ev.host = g_profile.duss_host; /* effective target air host (default 0x0e00) */
    ev.attr = 0;             /* push, no ack */
    ev.seq = ++seq;
    ev.len = 13;
    memcpy(ev.payload, payload, 13);
    int r = send_fn(client, &ev);
    if (r == 0) g_inj_ok++;
    else g_inj_err++;
    return r;
}

/* UI-only path (verified on N3 2026-12-26/27): call
 * SpecialManager::specialRemoteControl with a synthetic 13-byte DUSS event so
 * the goggles UI/OSD sees an RC3 controller and populates Remote Controller
 * settings. This local host path is UI/OSD/ARHome only and does not reach the
 * aircraft; air frames remain separately gated by neo2-rc-air. */
static int inject_local_ui(const uint8_t payload[13])
{
    static void *(*get_inst)(void);
    static void (*special_rc)(void *, void *, void *, void *);
    if (!get_inst)
        get_inst = (void *(*)(void))dlsym(RTLD_DEFAULT,
            "_ZN14SpecialManager11getInstanceEv");
    if (!special_rc)
        special_rc = (void (*)(void *, void *, void *, void *))dlsym(RTLD_DEFAULT,
            "_ZN14SpecialManager20specialRemoteControlEP17duss_event_clientP10duss_eventPv");
    if (!get_inst || !special_rc) return -1;
    void *self = get_inst();
    if (!self) return -1;
    struct __attribute__((packed)) {
        uint8_t hdr[20];
        uint8_t payload[13];
    } ev;
    memset(&ev, 0, sizeof ev);
    ev.hdr[0] = 2; /* cmd_id low byte, matches SpecialCmd::handleCmdReq check */
    ev.hdr[0x10] = 13;
    memcpy(ev.payload, payload, 13);
    special_rc(self, NULL, ev.hdr, NULL);
    return 0;
}

static void inject_local_safe_neutral(void)
{
    rc_state_t zero;
    memset(&zero, 0, sizeof zero);
    zero.mode = RC_MODE_NORMAL;
    uint8_t payload[13];
    rc_build_stick_payload_ex(&zero, &g_profile.payload, payload);
    for (int i = 0; i < N2_NEUTRAL_FRAMES; i++)
        (void)inject_local_ui(payload);
}

/* S13 mode-3 button bits (PR #129 / rc-gfsk-fpv3-sim, live-verified on G3):
 *   S10 bits7-6 C2: 0x00 up / 0x40 mid / 0x80 down
 *   S11 bit0 C1 pressed (idle 0x0c) -> 0x0d
 *   S12 bit0 photo short / bit5 start long; bit4 pause short / bit7 stop long
 * Bumblebee SW1..SW4 are momentary clicky buttons (not latching). SW2 is
 * therefore NOT used as C2: holding it was only a bench start and releasing
 * it immediately stopped the motors. On the real RC3 C2 is a 3-position
 * switch; emulate C2 mid/down with the latching SF (ARM) switch instead:
 *   - SF off: C2 = mid  (0x40) -> stop / disarmed
 *   - SF on after an off->on edge with throttle low while already in Manual:
 *     C2 = down (0x80) -> start / motor run
 * Once started, C2 stays down across Normal/Sport/Manual changes while SF
 * remains armed; switching flight mode must not emit C2 mid/stop. Arming in
 * Normal then switching to Manual does NOT start; SF must be cycled off->on
 * in Manual. SF off/disarm, HID loss/kill or disable resets C2 to mid.
 * SW1=C1, SW3=photo/start, SW4=pause/stop (short=120 ms pulse on release,
 * long>=600 ms holds the long bit while held). */
static struct {
    int down, long_fired;
    uint32_t t0, pulse_until;
} g_btn_photo, g_btn_stop;
static rc_c2_state_t g_c2;
static int g_c2_logged = -1;

static void buttons_reset(void)
{
    memset(&g_btn_photo, 0, sizeof g_btn_photo);
    memset(&g_btn_stop, 0, sizeof g_btn_stop);
    rc_c2_reset(&g_c2);
    g_c2_logged = -1;
}

static void buttons_update(uint32_t now, uint32_t buttons, int alive,
                           int mode_manual, int armed, int arm_switch,
                           uint8_t *s10, uint8_t *s11, uint8_t *s12bits)
{
    int c1 = (buttons & (1u << 0)) != 0;
    int ph_down = (buttons & (1u << 2)) != 0;
    int st_down = (buttons & (1u << 3)) != 0;
    if (!alive) {
        buttons_reset();
        *s10 = 0x40;
        *s11 = 0x0c;
        *s12bits = 0;
        return;
    }
    int c2_down = rc_c2_update(&g_c2, mode_manual, armed, arm_switch);
    if (c2_down != g_c2_logged) {
        n2_log("C2 %s (SF armed=%d mode_manual=%d)",
               c2_down ? "DOWN" : "MID", armed, mode_manual);
        g_c2_logged = c2_down;
    }
    *s10 = c2_down ? 0x80 : 0x40;
    *s11 = (uint8_t)(0x0c | (c1 ? 0x01 : 0));
    *s12bits = 0;
    /* photo/start channel (SW3): short -> bit0, long -> bit5 */
    if (ph_down && !g_btn_photo.down) {
        g_btn_photo.down = 1;
        g_btn_photo.long_fired = 0;
        g_btn_photo.t0 = now;
    }
    if (g_btn_photo.down) {
        if (ph_down) {
            if (!g_btn_photo.long_fired &&
                (uint32_t)(now - g_btn_photo.t0) >= 600) {
                g_btn_photo.long_fired = 1;
                n2_log("button photo/start LONG");
            }
            if (g_btn_photo.long_fired) *s12bits |= 0x20;
        } else {
            g_btn_photo.down = 0;
            if (!g_btn_photo.long_fired) {
                g_btn_photo.pulse_until = now + 120;
                n2_log("button photo/start SHORT");
            }
        }
    }
    if ((int32_t)(g_btn_photo.pulse_until - now) > 0) *s12bits |= 0x01;

    /* pause/stop channel (SW4): short -> bit4, long -> bit7 */
    if (st_down && !g_btn_stop.down) {
        g_btn_stop.down = 1;
        g_btn_stop.long_fired = 0;
        g_btn_stop.t0 = now;
    }
    if (g_btn_stop.down) {
        if (st_down) {
            if (!g_btn_stop.long_fired &&
                (uint32_t)(now - g_btn_stop.t0) >= 600) {
                g_btn_stop.long_fired = 1;
                n2_log("button stop/pause LONG");
            }
            if (g_btn_stop.long_fired) *s12bits |= 0x80;
            else *s12bits |= 0x10; /* RC Bridge-style: bit4 active while held */
        } else {
            g_btn_stop.down = 0;
            if (!g_btn_stop.long_fired) {
                g_btn_stop.pulse_until = now + 120;
                n2_log("button stop/pause SHORT");
            }
        }
    }
    if ((int32_t)(g_btn_stop.pulse_until - now) > 0) *s12bits |= 0x10;
}

static void apply_button_bits(uint8_t payload[13], uint8_t s10,
                              uint8_t s11, uint8_t s12bits)
{
    payload[10] = s10;
    payload[11] = s11;
    payload[12] = (uint8_t)((payload[12] & 0x0c) | (s12bits & 0xb1));
}

static uint32_t mono_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u);
}

static void n2_log(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    if (g_log_fd < 0)
        g_log_fd = open(N2_LOG, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (g_log_fd < 0) return;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    if ((size_t)n >= sizeof buf) n = (int)sizeof buf - 1;
    if (n > 0 && buf[n - 1] != '\n') buf[n++] = '\n';
    (void)!write(g_log_fd, buf, (size_t)n);
}

static int read_text_file(const char *path, char *buf, size_t n)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    ssize_t r = read(fd, buf, n - 1);
    close(fd);
    if (r <= 0) return -1;
    buf[r] = '\0';
    char *p = buf;
    while (*p == ' ' || *p == '\t') p++;
    if (p != buf) memmove(buf, p, strlen(p) + 1);
    char *e = buf + strlen(buf);
    while (e > buf && (e[-1] == '\n' || e[-1] == '\r' ||
                       e[-1] == ' ' || e[-1] == '\t')) *--e = '\0';
    return 0;
}

static int open_bumblebee(char *name_out, size_t name_len)
{
    /* Read identity from sysfs instead of evdev EVIOCGNAME/EVIOCGID ioctls:
     * on N3 Enforcing, dji_services is denied ioctl on /dev/input/eventN
     * (tcontext device:s0), while open/read and sysfs reads are allowed. */
    char path[64], spath[128], name[256], vbuf[32], pbuf[32];
    for (int i = 0; i < 32; i++) {
        snprintf(spath, sizeof spath,
                 "/sys/class/input/event%d/device/name", i);
        if (read_text_file(spath, name, sizeof name) != 0) continue;
        if (!strstr(name, g_profile.device_name)) continue;
        snprintf(spath, sizeof spath,
                 "/sys/class/input/event%d/device/id/vendor", i);
        if (read_text_file(spath, vbuf, sizeof vbuf) != 0) continue;
        snprintf(spath, sizeof spath,
                 "/sys/class/input/event%d/device/id/product", i);
        if (read_text_file(spath, pbuf, sizeof pbuf) != 0) continue;
        uint32_t vid = (uint32_t)strtoul(vbuf, NULL, 16);
        uint32_t pid = (uint32_t)strtoul(pbuf, NULL, 16);
        if (vid != g_profile.device_vid || pid != g_profile.device_pid)
            continue;
        snprintf(path, sizeof path, "/dev/input/event%d", i);
        int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        if (name_out) snprintf(name_out, name_len, "%s", name);
        n2_log("opened %s name=%s vid=%04x pid=%04x",
               path, name, vid, pid);
        return fd;
    }
    return -1;
}

static void write_state_file(const rc_state_t *st)
{
    char buf[512];
    int n = snprintf(buf, sizeof buf,
        "valid=%d failsafe=%d armed=%d arm_switch=%d mode=%d "
        "roll=%.3f pitch=%.3f throttle=%.3f yaw=%.3f aux=%.3f buttons=%08x\n",
        st->valid, st->failsafe, st->armed, st->arm_switch, st->mode,
        st->roll, st->pitch, st->throttle, st->yaw, st->aux, st->buttons);
    if (n <= 0) return;
    int fd = open(N2_STATE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) { (void)!write(fd, buf, (size_t)n); close(fd); }
}

static void inject_safe_neutral(void)
{
    /* Neutral, NORMAL, throttle low. Repeat a few frames to reduce the chance
     * that the last frame is lost; never reuse last Manual mode here. */
    rc_state_t zero;
    memset(&zero, 0, sizeof zero);
    zero.mode = RC_MODE_NORMAL;
    uint8_t payload[13];
    rc_build_stick_payload_ex(&zero, &g_profile.payload, payload);
    if (target_buttons_supported()) {
        /* Always send S13 idle/C2 mid on safe-neutral, even when the buttons
         * config is off or air/spoof was just disabled, so kill/air-off/
         * spoof-off cannot leave C2 up or a latched run state. */
        payload[10] = 0x40;
        payload[11] = 0x0c;
        payload[12] = (uint8_t)(payload[12] & 0x0c);
    }
    for (int i = 0; i < N2_NEUTRAL_FRAMES && g_run; i++) {
        inject_stick(payload);
        if (i + 1 < N2_NEUTRAL_FRAMES) usleep(N2_NEUTRAL_SPACING_MS * 1000);
    }
}

/* Send the HID-loss Pause/RTH long press. C2 down/run is preserved if it was
 * latched before the controller disappeared; otherwise C2 stays mid so a
 * disarmed aircraft cannot be started by the fallback. Returns -1 if
 * kill/air/spoof is removed during the hold (caller then sends safe neutral). */
static int inject_rth_fallback(int c2_down)
{
    const int hold_frames =
        (N2_RTH_HOLD_MS + N2_RTH_SPACING_MS - 1) / N2_RTH_SPACING_MS;
    int sent = 0;
    for (int i = 0; i < hold_frames && g_run; i++) {
        if (!g_run) return -1;
        if (access(N2_KILL, F_OK) == 0 || !spoof_active() || !air_active())
            return -1;
        uint8_t payload[13];
        rc_build_rth_payload_ex(&g_profile.payload, c2_down, 1, payload);
        if (inject_stick(payload) == 0) sent++;
        if (i + 1 < hold_frames) usleep(N2_RTH_SPACING_MS * 1000);
    }
    for (int i = 0; i < N2_RTH_RELEASE_FRAMES && g_run; i++) {
        if (!g_run) return -1;
        if (access(N2_KILL, F_OK) == 0 || !spoof_active() || !air_active())
            return -1;
        uint8_t payload[13];
        rc_build_rth_payload_ex(&g_profile.payload, c2_down, 0, payload);
        if (inject_stick(payload) == 0) sent++;
        if (i + 1 < N2_RTH_RELEASE_FRAMES) usleep(N2_RTH_SPACING_MS * 1000);
    }
    if (!g_run) return -1;
    return sent > 0 ? 0 : -2;
}

#ifdef N2_TG_MOD
static void tg_status_update(void)
{
    if (!g_tg_status_path[0]) return;
    int sp = spoof_identity_active();
    int air = air_active();
    int man = manual_allowed();
    int btn = buttons_active();
    char self[64], text[512], detail[160];
    tg_status_self(self, sizeof self);
    snprintf(detail, sizeof detail, "air=%s manual=%s buttons=%s hid=%s",
             air ? "on" : "off", man ? "on" : "off",
             btn ? "on" : "off", g_hid_online ? "open" : "waiting");
    const char *tone = !sp ? "grey" : (g_hid_online ? "green" : "amber");
    const char *value = !sp ? "Spoof off" : (g_hid_online ? "HID online" : "Waiting for HID");
    snprintf(text, sizeof text,
             "%stone=%s\ntag=%s\nvalue=%s\ndetail=%s\nshort=RC\n",
             self, tone, sp ? (air ? "AIR" : "UI") : "-", value, detail);
    if (strcmp(text, g_tg_status_last) == 0) return;
    if (tg_status_store(g_tg_status_path, text) == 0)
        snprintf(g_tg_status_last, sizeof g_tg_status_last, "%s", text);
}
#endif

static void *worker(void *arg)
{
    (void)arg;
    /* Android applies large timer slack to UI threads; without this a 2-5 ms
     * usleep() can sleep ~80-100 ms and cap injection at ~10 Hz. */
    prctl(PR_SET_TIMERSLACK, 1000UL, 0, 0, 0);
    rc_profile_default(&g_profile);
    rc_target_clear(&g_target);
    g_profile_ok = 1;
    g_target_ok = 0;
    if (access(N2_CONF, F_OK) == 0) {
        if (rc_profile_load(N2_CONF, &g_profile) != 0) {
            g_profile_ok = 0;
            n2_log("profile error: %s invalid; spoof/air disabled (fail-closed)",
                   N2_CONF);
        } else {
            n2_log("profile loaded: %s", N2_CONF);
        }
    }
    char target_id[RC_TARGET_ID_MAX];
#ifdef N2_TG_MOD
    cfg_str("target", target_id, sizeof target_id, g_profile.target);
#else
    snprintf(target_id, sizeof target_id, "%s", g_profile.target);
#endif
    if (g_profile_ok) {
        if (rc_target_resolve(target_id, N2_TARGET_DIR, &g_target) != 0 ||
            rc_target_apply(&g_target, &g_profile) != 0) {
            g_profile_ok = 0;
            g_target_ok = 0;
            n2_log("target error: id=%s invalid/missing; spoof/air disabled (fail-closed)",
                   target_id);
        } else {
            g_target_ok = 1;
            n2_log("target loaded: id=%s platform=%s firmware=%s identity=%s type=%u offset=0x%x backend=%s host=%04x stick_mode=%u modes=%u/%u/%u buttons=%s fswitch=%s",
                   g_target.id, g_target.platform, g_target.firmware,
                   g_profile.identity, g_target.identity_type,
                   g_target.identity_offset, g_profile.backend,
                   g_profile.duss_host, g_profile.payload.stick_mode,
                   g_profile.payload.mode_normal,
                   g_profile.payload.mode_sport,
                   g_profile.payload.mode_manual, g_target.buttons,
                   g_target.manual_fswitch == RC_TARGET_FSWITCH_NONE ? "none" :
                       (g_target.manual_fswitch == 0x00 ? "0x00" : "required"));
        }
    }
    if (g_profile_ok) {
        n2_log("controller: vid=%04x pid=%04x name=%s; effective backend=%s identity=%s host=%04x stick_mode=%u modes=%u/%u/%u",
               g_profile.device_vid, g_profile.device_pid,
               g_profile.device_name, g_profile.backend, g_profile.identity,
               g_profile.duss_host, g_profile.payload.stick_mode,
               g_profile.payload.mode_normal, g_profile.payload.mode_sport,
               g_profile.payload.mode_manual);
    }
    rc_core_init(&g_core, &g_profile.core);
    n2_log("fpv-rc3-spoof observer init; waiting for HID controller");
    int fd = open_bumblebee(NULL, 0);
    char devname[256] = "";
    if (fd >= 0) {
        /* name already logged; reopen not needed */
    }
    uint32_t last_state_log = 0, last_scan = 0, last_inject = 0, last_local = 0;
    uint32_t worker_t0 = mono_ms();
    int probe_done = 0;
    int await_fresh_input = 1, await_reconnect_logged = 0;
    rc_state_t prev;
    memset(&prev, 0, sizeof prev);
    prev.mode = -1;
    while (g_run) {
        uint32_t now = mono_ms();
        if (g_handoff && !spoof_flag_present()) {
            g_handoff = 0;
            n2_log("handoff cleared (spoof disabled/killed); spoof hooks re-armed");
        }
        if (!probe_done && now - worker_t0 >= 2000) {
            probe_done = 1;
            void *sf = dlsym(RTLD_DEFAULT, "duss_event_send");
            void **gm = (void **)dlsym(RTLD_DEFAULT,
                "_ZN13GimbalManager9mInstanceE");
            void *client = NULL;
            int ok = n2_duss_client(&client);
            n2_log("probe2s: send_fn=%p gm_sym=%p gm=%p client_ok=%d client=%p",
                   sf, (void *)gm, gm ? *gm : NULL, ok, client);
        }
        if (access(N2_KILL, F_OK) == 0) {
            rc_core_set_kill(&g_core, 1);
        } else {
            rc_core_set_kill(&g_core, 0);
        }
        if (fd < 0 && now - last_scan >= 500) {
            last_scan = now;
            fd = open_bumblebee(devname, sizeof devname);
        }
        if (fd >= 0) {
            struct pollfd pfd = { .fd = fd, .events = POLLIN };
            int pr = poll(&pfd, 1, 0);
            if (pr < 0 || (pfd.revents & (POLLERR | POLLHUP | POLLNVAL))) {
                n2_log("poll error/hangup; closing evdev");
                close(fd); fd = -1;
            }
        }
        if (fd >= 0) {
            struct input_event evs[32];
            ssize_t nr = read(fd, evs, sizeof evs);
            if (nr < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
                n2_log("read error/ENODEV; closing evdev");
                close(fd); fd = -1;
            } else if (nr == 0) {
                n2_log("evdev EOF; closing evdev");
                close(fd); fd = -1;
            } else if (nr > 0) {
                int n = (int)(nr / (ssize_t)sizeof(struct input_event));
                for (int i = 0; i < n; i++) {
                    struct input_event *ev = &evs[i];
                    if (ev->type == EV_ABS) {
                        /* CH7/CH8 (ABS_THROTTLE/RUDDER) are the aux/dial inputs.
                         * Do NOT map SB (RC_AXIS_RZ) or stick axes to aux. */
                        if (ev->code == g_profile.core.axis_aux1 ||
                            ev->code == g_profile.core.axis_aux2) {
                            g_aux = rc_norm_centered(ev->value,
                                                     g_profile.core.deadband);
                        } else {
                            rc_core_set_abs(&g_core, ev->code, ev->value, now);
                        }
                    } else if (ev->type == EV_KEY) {
                        uint32_t m = rc_key_to_mask((uint32_t)ev->code);
                        if (m) rc_core_set_key(&g_core, m, ev->value ? 1 : 0);
                    }
                }
            }
        }
        if (fd < 0) g_aux = 0.0f; /* never carry a stale dial value across HID loss */
        g_hid_online = (fd >= 0) ? 1 : 0;
        rc_core_set_link(&g_core, fd >= 0);
        rc_core_update(&g_core, now, &prev);
        prev.aux = prev.failsafe ? 0.0f : g_aux;
        /* log on change (~100 ms rate) or 1 s heartbeat */
        static rc_state_t last;
        static int have_last;
        static uint32_t last_heartbeat;
        int diff = !have_last ||
            last.mode != prev.mode || last.armed != prev.armed ||
            last.arm_switch != prev.arm_switch ||
            last.failsafe != prev.failsafe ||
            last.valid != prev.valid ||
            last.buttons != prev.buttons ||
            last.roll != prev.roll || last.pitch != prev.pitch ||
            last.throttle != prev.throttle || last.yaw != prev.yaw ||
            last.aux != prev.aux;
        int log_changed = diff && now - last_state_log >= 100;
        int log_beat = now - last_heartbeat >= 1000;
        if (log_changed || log_beat) {
            if (diff) last_state_log = now;
            if (log_beat) last_heartbeat = now;
#ifdef N2_TG_MOD
            tg_status_update();
#endif
            n2_log("st valid=%d fs=%d armed=%d sw=%d mode=%d "
                   "r=%.3f p=%.3f t=%.3f y=%.3f g=%.3f btn=%08x "
                   "inj=%lu err=%lu",
                   prev.valid, prev.failsafe, prev.armed, prev.arm_switch,
                   prev.mode, prev.roll, prev.pitch, prev.throttle, prev.yaw,
                   prev.aux, prev.buttons, g_inj_ok, g_inj_err);
            write_state_file(&prev);
            last = prev;
            have_last = 1;
        }

        if (spoof_active() && fd < 0 && handoff_enabled() &&
            (g_injected || g_local_started)) {
            /* Bumblebee disappeared with handoff opt-in: do NOT send a
             * safe-neutral burst (it could fight the incoming real RC), stop
             * all spoof injection and let stock controller detection resume. */
            buttons_reset();
            g_handoff = 1;
            g_injected = 0;
            g_local_started = 0;
            n2_log("HID lost; handoff: stopped air/UI injection without neutral burst; releasing spoof hooks for real RC/Motion 3");
            release_spoof_for_handoff();
        }
        if (spoof_active()) {
            force_identity(now);
            /* Drive the local UI/OSD path once the HID is present (same timing
             * as the live-verified 2026-12-26 observer). Starting before UI /
             * CommandManager init can create GimbalManager too early and leave
             * its DUSS client slot null. This is UI-only; air frames remain
             * gated by neo2-rc-air below. */
            if ((fd >= 0 || g_local_started) && now - last_local >= 50) {
                rc_state_t tx = prev;
                if (!manual_allowed() && tx.mode == RC_MODE_MANUAL)
                    tx.mode = RC_MODE_NORMAL;
                uint8_t lpay[13];
                rc_build_stick_payload_ex(&tx, &g_profile.payload, lpay);
                if (inject_local_ui(lpay) == 0 && !g_local_started) {
                    n2_log("local UI injection started (air=%d allow_manual=%d)",
                           air_active(), manual_allowed());
                    g_local_started = 1;
                }
                last_local = now;
            }
            if (air_active()) {
                if (fd >= 0 && await_fresh_input) {
                    if (prev.valid) {
                        await_fresh_input = 0;
                        await_reconnect_logged = 0;
                        n2_log("fresh HID input received; air injection enabled");
                    } else if (!await_reconnect_logged) {
                        await_reconnect_logged = 1;
                        n2_log("HID open; waiting for fresh input before starting air injection");
                    }
                }
                if (fd >= 0 && now - last_inject >= 20) {
                    if (await_fresh_input) {
                        /* Do not send a failsafe/C2-mid frame before fresh HID
                         * events after a HID-loss fallback: it could cancel RTH
                         * or stop motors while the aircraft is returning home. */
                    } else {
                        rc_state_t tx = prev;
                        if (!manual_allowed() && tx.mode == RC_MODE_MANUAL)
                            tx.mode = RC_MODE_NORMAL;
                        uint8_t payload[13];
                        rc_build_stick_payload_ex(&tx, &g_profile.payload, payload);
                        if (buttons_active()) {
                            uint8_t s10, s11, s12b;
                            buttons_update(now, prev.buttons, 1,
                                           tx.mode == RC_MODE_MANUAL,
                                           prev.armed, prev.arm_switch,
                                           &s10, &s11, &s12b);
                            apply_button_bits(payload, s10, s11, s12b);
                        } else {
                            buttons_reset();
                        }
                        int r = inject_stick(payload);
                        if (r == 0 && !g_injected) {
                            n2_log("air injection started (air=1 allow_manual=%d buttons=%d)",
                                   manual_allowed(), buttons_active());
                            g_injected = 1;
                        }
                        last_inject = now;
                    }
                } else if (fd < 0 && g_injected) {
                    /* HID link lost: default is an explicit RTH fallback
                     * (Pause/RTH long-press bit7, centered sticks, Normal,
                     * C2 run state preserved), then stop air injection.
                     * Inputs were already cleared by rc_core_set_link(0);
                     * stale sticks cannot return. With failsafe_release or
                     * rth_fallback=0 (legacy neo2-rc-safe-neutral), fall back
                     * to skipping injection / safe-neutral burst. */
                    int c2_was_down = g_c2.down;
                    buttons_reset();
                    g_injected = 0;
                    await_fresh_input = 1;
                    await_reconnect_logged = 0;
                    if (g_local_started) {
                        inject_local_safe_neutral();
                        g_local_started = 0;
                        n2_log("HID lost; local UI neutral sent and injection stopped (link shown offline)");
                    }
                    if (failsafe_release()) {
                        n2_log("HID lost; failsafe-release: stopped air injection without neutral burst");
                    } else if (rth_fallback_enabled() &&
                               target_buttons_supported()) {
                        n2_log("HID lost; sending RTH fallback (bit7 long hold %d ms, C2=%s)",
                               N2_RTH_HOLD_MS,
                               c2_was_down ? "down" : "mid");
                        int rr = inject_rth_fallback(c2_was_down);
                        if (rr == 0) {
                            n2_log("HID lost; RTH fallback sent and air injection stopped");
                        } else if (rr == -2) {
                            n2_log("HID lost; RTH fallback failed (no frames accepted); air injection stopped");
                        } else {
                            n2_log("HID lost; RTH fallback aborted; sending safe-neutral burst");
                            inject_safe_neutral();
                        }
                    } else {
                        inject_safe_neutral();
                        n2_log("HID lost; sent safe-neutral burst and stopped air injection");
                    }
                }
            } else if (g_injected) {
                buttons_reset();
                inject_safe_neutral();
                g_injected = 0;
                n2_log("air flag removed; sent safe-neutral burst and stopped air injection");
            }
        } else {
            buttons_reset();
            if (g_local_started) {
                inject_local_safe_neutral();
                g_local_started = 0;
                n2_log("spoof disabled/rc-kill; local UI stopped with neutral");
            }
            if (g_injected) {
                /* Spoof disabled or rc-kill: safe-neutral burst in NORMAL mode. */
                inject_safe_neutral();
                g_injected = 0;
                n2_log("spoof disabled; sent safe-neutral burst");
            }
        }
        usleep(5 * 1000);
    }
    if (fd >= 0) close(fd);
    n2_log("fpv-rc3-spoof observer exit");
    return NULL;
}

static int mod_init(void)
{
    if (g_run) return 0;
    g_run = 1;
    if (pthread_create(&g_thread, NULL, worker, NULL) != 0) {
        g_run = 0;
        n2_log("pthread_create failed");
        return 1;
    }
    return 0;
}

#ifdef N2_TG_MOD
static void __attribute__((unused)) mod_exit(void)
#else
static void mod_exit(void)
#endif
{
    g_run = 0;
}

#ifdef N2_TG_MOD
TG_MOD("fpv_rc3_spoof");

__attribute__((visibility("default"))) int tg_mod_init(const tg_host *host)
{
    g_tg_host = host;
    char run[200];
    if (host && host->path(TG_PATH_KIND_RUN, NULL, run, sizeof run) > 0)
        snprintf(g_tg_status_path, sizeof g_tg_status_path, "%s/" TG_HOME_STATUS, run);
    if (mod_init() != 0) return -1;
    tg_status_update();
    n2_log("fpv-rc3-spoof Tinkerglass mod %s started (state=%s)",
           "1.3.3", N2_STATE_DIR);
    return 0;
}
#else
static int mod_register_menu(const char *label, odji_menu_cb cb, void *ud)
{
    (void)cb; (void)ud;
    n2_log("menu register requested (%s)", label ? label : "?");
    return 0;
}

static const odji_mod_t MOD = {
    .name = "fpv-rc3-spoof",
    .version = "1.3.3",
    .api_version = ODJI_MOD_API_VERSION,
    .init = mod_init,
    .exit = mod_exit,
    .register_menu = mod_register_menu,
};

ODJI_MOD_API_EXPORT const odji_mod_t *odji_mod_entry(void)
{
    return &MOD;
}
#endif
