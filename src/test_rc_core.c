/* Host tests for neo2-rc-spoof pure core (Gate 0). */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "rc_core.h"
#include "rc_profile.h"

static int feq(float a, float b)
{
    return fabsf(a - b) < 1e-5f;
}

static void test_defaults_and_axes(void)
{
    rc_config_t cfg;
    rc_config_default(&cfg);
    assert(cfg.axis_roll == RC_AXIS_X);
    assert(cfg.axis_pitch == RC_AXIS_Y);
    assert(cfg.axis_throttle == RC_AXIS_Z);
    assert(cfg.axis_yaw == RC_AXIS_RX);
    assert(cfg.axis_arm == RC_AXIS_RY);
    assert(cfg.axis_mode == RC_AXIS_RZ);
    assert(cfg.axis_aux1 == RC_AXIS_THROTTLE);
    assert(cfg.axis_aux2 == RC_AXIS_RUDDER);
    assert(cfg.arm_threshold == 1024);

    rc_core_t c;
    rc_core_init(&c, &cfg);
    rc_state_t st;
    rc_core_update(&c, 0, &st);
    assert(feq(st.roll, 0.0f) && feq(st.pitch, 0.0f));
    assert(feq(st.throttle, 0.0f) && feq(st.yaw, 0.0f));
    assert(st.mode == RC_MODE_NORMAL);
    assert(!st.armed && !st.arm_switch);

    rc_core_set_abs(&c, RC_AXIS_X, 2048, 10);
    rc_core_set_abs(&c, RC_AXIS_Y, 0, 10);
    rc_core_set_abs(&c, RC_AXIS_Z, 1024, 10);
    rc_core_set_abs(&c, RC_AXIS_RX, 0, 10);
    rc_core_update(&c, 10, &st);
    assert(feq(st.roll, 1.0f));
    assert(feq(st.pitch, -1.0f));
    assert(feq(st.throttle, 0.5f));
    assert(feq(st.yaw, -1.0f));
}

static void test_deadband_invert(void)
{
    rc_config_t cfg;
    rc_config_default(&cfg);
    cfg.deadband = 0.05f;
    cfg.invert_pitch = 1;
    cfg.invert_throttle = 1;
    rc_core_t c;
    rc_core_init(&c, &cfg);
    rc_state_t st;
    rc_core_set_abs(&c, RC_AXIS_X, 1040, 10); /* 0.0156 < 0.05 */
    rc_core_set_abs(&c, RC_AXIS_Y, 2048, 10);
    rc_core_set_abs(&c, RC_AXIS_Z, 0, 10);
    rc_core_update(&c, 10, &st);
    assert(feq(st.roll, 0.0f));
    assert(feq(st.pitch, -1.0f));
    assert(feq(st.throttle, 1.0f));
}

static void test_mode_debounce(void)
{
    rc_config_t cfg;
    rc_config_default(&cfg);
    cfg.mode_debounce_ms = 80;
    rc_core_t c;
    rc_core_init(&c, &cfg);
    rc_state_t st;
    rc_core_set_abs(&c, RC_AXIS_RZ, 0, 0);
    rc_core_update(&c, 0, &st);
    assert(st.mode == RC_MODE_NORMAL);
    rc_core_set_abs(&c, RC_AXIS_RZ, 2048, 10);
    rc_core_update(&c, 10, &st);
    assert(st.mode == RC_MODE_NORMAL);
    rc_core_update(&c, 80, &st);
    assert(st.mode == RC_MODE_NORMAL);
    rc_core_update(&c, 90, &st);
    assert(st.mode == RC_MODE_MANUAL);
    rc_core_set_abs(&c, RC_AXIS_RZ, 1024, 100);
    rc_core_update(&c, 110, &st);
    assert(st.mode == RC_MODE_MANUAL);
    rc_core_update(&c, 190, &st);
    assert(st.mode == RC_MODE_SPORT);
}

static void test_arm_interlock_and_failsafe(void)
{
    rc_config_t cfg;
    rc_config_default(&cfg);
    cfg.failsafe_timeout_ms = 200;
    rc_core_t c;
    rc_core_init(&c, &cfg);
    rc_state_t st;
    /* First sample with SF held ON at boot must NOT arm. */
    rc_core_set_abs(&c, RC_AXIS_Z, 0, 100);
    rc_core_set_abs(&c, RC_AXIS_RY, 2048, 100);
    rc_core_update(&c, 100, &st);
    assert(st.arm_switch && !st.armed && !st.failsafe);
    /* Release SF, then rising edge with throttle low -> armed. */
    rc_core_set_abs(&c, RC_AXIS_RY, 0, 110);
    rc_core_update(&c, 110, &st);
    assert(!st.arm_switch && !st.armed);
    rc_core_set_abs(&c, RC_AXIS_RY, 2048, 115);
    rc_core_update(&c, 115, &st);
    assert(st.arm_switch && st.armed && !st.failsafe);
    /* throttle high then drop arm switch -> disarm */
    rc_core_set_abs(&c, RC_AXIS_Z, 1024, 120);
    rc_core_update(&c, 120, &st);
    assert(st.armed);
    rc_core_set_abs(&c, RC_AXIS_RY, 0, 130);
    rc_core_update(&c, 130, &st);
    assert(!st.armed);
    /* re-arm while throttle high must be refused */
    rc_core_set_abs(&c, RC_AXIS_RY, 2048, 140);
    rc_core_update(&c, 140, &st);
    assert(st.arm_switch && !st.armed);
    /* evdev emits events only on change: a long event gap while the HID link
     * stays open (sticks held / idle) must NOT trip failsafe. */
    rc_core_update(&c, 5000, &st);
    assert(!st.failsafe && st.valid);
    /* explicit HID loss/unplug -> failsafe neutral, disarmed, mode Normal */
    rc_core_set_abs(&c, RC_AXIS_X, 2048, 5000);
    rc_core_set_abs(&c, RC_AXIS_RZ, 2048, 5000);
    rc_core_update(&c, 5090, &st);
    assert(st.mode == RC_MODE_MANUAL);
    rc_core_set_link(&c, 0);
    rc_core_update(&c, 5100, &st);
    assert(st.failsafe && !st.armed && !st.valid);
    assert(st.mode == RC_MODE_NORMAL);
    assert(feq(st.roll, 0) && feq(st.throttle, 0));
    /* Reconnect with no fresh events must stay fail-safe (no stale roll/mode). */
    rc_core_set_link(&c, 1);
    rc_core_update(&c, 5200, &st);
    assert(st.failsafe && !st.valid && st.mode == RC_MODE_NORMAL);
    assert(feq(st.roll, 0) && feq(st.pitch, 0) && feq(st.yaw, 0));
    /* First fresh event clears failsafe; missing axes default to neutral. */
    rc_core_set_abs(&c, RC_AXIS_Z, 0, 5210);
    rc_core_update(&c, 5210, &st);
    assert(!st.failsafe && st.valid && st.mode == RC_MODE_NORMAL);
    assert(feq(st.roll, 0) && feq(st.pitch, 0) && feq(st.yaw, 0));
    /* kill forces neutral Normal too */
    rc_core_set_kill(&c, 1);
    rc_core_update(&c, 5220, &st);
    assert(st.failsafe && !st.armed && !st.valid && st.mode == RC_MODE_NORMAL);
}

static void test_payload_golden(void)
{
    rc_state_t st;
    memset(&st, 0, sizeof st);
    st.mode = RC_MODE_NORMAL;
    st.throttle = 0.5f; /* center = 1024 */
    uint8_t p[13], neutral[13];
    rc_build_stick_payload(&st, p);
    /* Live-verified neutral payload: byte12 bits2..3=2 (Normal). */
    const uint8_t golden_hex[13] = {
        0x00, 0x00, 0x04, 0x20, 0x00, 0x01, 0x08, 0x40,
        0x00, 0x0c, 0x00, 0x00, 0x08
    };
    memcpy(neutral, golden_hex, 13);
    for (int i = 0; i < 13; i++) {
        if (p[i] != neutral[i]) {
            fprintf(stderr, "payload mismatch at %d: got %02x want %02x\n",
                    i, p[i], neutral[i]);
            assert(0);
        }
    }
    rc_build_neutral_payload(p);
    assert(memcmp(p, neutral, 13) == 0);
    assert(rc_axis_to_11bit_centered(1.0f) == 1684);
    assert(rc_axis_to_11bit_centered(-1.0f) == 364);
    assert(rc_axis_to_11bit_throttle(0.0f) == 364);
    assert(rc_axis_to_11bit_throttle(1.0f) == 1684);

    /* Mode switch bits: live mapping 1=Manual, 2=Normal, 3=Sport. */
    st.mode = RC_MODE_MANUAL;
    rc_build_stick_payload(&st, p);
    assert(((p[12] >> 2) & 3) == 1);
    st.mode = RC_MODE_SPORT;
    rc_build_stick_payload(&st, p);
    assert(((p[12] >> 2) & 3) == 3);
    st.mode = RC_MODE_NORMAL;
    rc_build_stick_payload(&st, p);
    assert(((p[12] >> 2) & 3) == 2);
    /* Target-specific payload map via profile. */
    rc_payload_cfg_t map = { .stick_mode = 5, .mode_normal = 0,
                             .mode_sport = 1, .mode_manual = 2 };
    st.mode = RC_MODE_MANUAL;
    rc_build_stick_payload_ex(&st, &map, p);
    assert(((p[9] >> 2) & 7) == 5);
    assert(((p[12] >> 2) & 3) == 2);
    st.mode = RC_MODE_SPORT;
    rc_build_stick_payload_ex(&st, &map, p);
    assert(((p[12] >> 2) & 3) == 1);
    st.mode = RC_MODE_NORMAL;
    rc_build_stick_payload_ex(&st, &map, p);
    assert(((p[12] >> 2) & 3) == 0);
}

static void test_rth_payload(void)
{
    uint8_t p[13], neutral[13];
    rc_state_t st;
    memset(&st, 0, sizeof st);
    st.mode = RC_MODE_NORMAL;
    st.throttle = 0.5f;
    rc_build_stick_payload(&st, neutral);

    /* HID-loss RTH hold: centered sticks, Normal, bit7 long press, C2 preserved. */
    rc_build_rth_payload_ex(NULL, 0, 1, p);
    assert(memcmp(p, neutral, 9) == 0); /* bytes 0..8 match neutral sticks */
    assert(p[9] == 0x0c);              /* stick mode 3 */
    assert(p[10] == 0x40);             /* C2 mid when not armed */
    assert(p[11] == 0x0c);
    assert(p[12] == ((2u << 2) | 0x80)); /* Normal + Pause/RTH long bit7 */

    /* Running Manual flight: C2 must stay down during RTH fallback. */
    rc_build_rth_payload_ex(NULL, 1, 1, p);
    assert(p[10] == 0x80);
    assert(p[12] == ((2u << 2) | 0x80));

    /* Release frame drops only bit7, preserving C2 and Normal mode. */
    rc_build_rth_payload_ex(NULL, 1, 0, p);
    assert(p[10] == 0x80);
    assert(p[12] == (2u << 2));

    /* Target-specific mode map is honored. */
    rc_payload_cfg_t map = { .stick_mode = 3, .mode_normal = 1,
                             .mode_sport = 2, .mode_manual = 3 };
    rc_build_rth_payload_ex(&map, 0, 1, p);
    assert(p[12] == ((1u << 2) | 0x80));
}

static int c2_step(rc_core_t *c, rc_c2_state_t *c2, uint32_t now,
                   rc_state_t *st)
{
    rc_core_update(c, now, st);
    return rc_c2_update(c2, st->mode == RC_MODE_MANUAL, st->armed,
                        st->arm_switch);
}

static void test_arm_requires_observed_sf_off(void)
{
    rc_config_t cfg;
    rc_config_default(&cfg);
    cfg.mode_debounce_ms = 0;
    rc_core_t c;
    rc_core_init(&c, &cfg);
    rc_state_t st;

    /* After reconnect, other axes may arrive before the arm axis. The missing
     * arm axis must not be treated as an observed SF-off sample. */
    rc_core_set_abs(&c, RC_AXIS_Z, 0, 10);
    rc_core_set_abs(&c, RC_AXIS_RZ, 2048, 10);
    rc_core_update(&c, 10, &st);
    assert(st.mode == RC_MODE_MANUAL && !st.armed && !st.arm_switch);

    /* First observed arm value is SF high: capture without arming. */
    rc_core_set_abs(&c, RC_AXIS_RY, 2048, 20);
    rc_core_update(&c, 20, &st);
    assert(st.arm_switch && !st.armed);

    /* Only a real observed SF off->on edge can arm. */
    rc_core_set_abs(&c, RC_AXIS_RY, 0, 30);
    rc_core_update(&c, 30, &st);
    assert(!st.arm_switch && !st.armed);
    rc_core_set_abs(&c, RC_AXIS_RY, 2048, 40);
    rc_core_update(&c, 40, &st);
    assert(st.arm_switch && st.armed && !st.failsafe);
}

static void test_c2_latched_across_mode_change(void)
{
    rc_config_t cfg;
    rc_config_default(&cfg);
    cfg.mode_debounce_ms = 0;
    rc_core_t c;
    rc_core_init(&c, &cfg);
    rc_c2_state_t c2;
    rc_c2_reset(&c2);
    rc_state_t st;

    /* Boot in Manual with SF held ON: capture SF, never start. */
    rc_core_set_abs(&c, RC_AXIS_RZ, 2048, 0);
    rc_core_set_abs(&c, RC_AXIS_Z, 0, 0);
    rc_core_set_abs(&c, RC_AXIS_RY, 2048, 0);
    assert(c2_step(&c, &c2, 0, &st) == 0);
    assert(st.mode == RC_MODE_MANUAL && !st.armed && st.arm_switch);

    /* SF off -> on in Manual with throttle low starts (C2 down). */
    rc_core_set_abs(&c, RC_AXIS_RY, 0, 10);
    assert(c2_step(&c, &c2, 10, &st) == 0);
    rc_core_set_abs(&c, RC_AXIS_RY, 2048, 20);
    assert(c2_step(&c, &c2, 20, &st) == 1);
    assert(st.armed && st.mode == RC_MODE_MANUAL);

    /* Regression: Manual -> Normal previously forced C2 mid (motor stop)
     * while SF stayed armed. C2 must remain latched down across all SB mode
     * changes until SF is actually opened/disarmed. */
    rc_core_set_abs(&c, RC_AXIS_RZ, 0, 30);
    assert(c2_step(&c, &c2, 30, &st) == 1);
    assert(st.mode == RC_MODE_NORMAL && st.armed && st.arm_switch);
    rc_core_set_abs(&c, RC_AXIS_RZ, 1024, 40);
    assert(c2_step(&c, &c2, 40, &st) == 1);
    assert(st.mode == RC_MODE_SPORT && st.armed && st.arm_switch);
    rc_core_set_abs(&c, RC_AXIS_RZ, 2048, 50);
    assert(c2_step(&c, &c2, 50, &st) == 1);
    assert(st.mode == RC_MODE_MANUAL && st.armed && st.arm_switch);

    /* SF off in Normal disarms and clears C2 to mid. */
    rc_core_set_abs(&c, RC_AXIS_RZ, 0, 60);
    assert(c2_step(&c, &c2, 60, &st) == 1);
    rc_core_set_abs(&c, RC_AXIS_RY, 0, 70);
    assert(c2_step(&c, &c2, 70, &st) == 0);
    assert(!st.armed && st.mode == RC_MODE_NORMAL);

    /* Arming in Normal then switching to Manual must still NOT start. */
    rc_core_set_abs(&c, RC_AXIS_RY, 2048, 80);
    assert(c2_step(&c, &c2, 80, &st) == 0);
    assert(st.armed && st.arm_switch && st.mode == RC_MODE_NORMAL);
    rc_core_set_abs(&c, RC_AXIS_RZ, 2048, 90);
    assert(c2_step(&c, &c2, 90, &st) == 0);
    assert(st.mode == RC_MODE_MANUAL && st.armed && st.arm_switch);

    /* A fresh SF off -> on cycle in Manual starts again. */
    rc_core_set_abs(&c, RC_AXIS_RY, 0, 100);
    assert(c2_step(&c, &c2, 100, &st) == 0);
    rc_core_set_abs(&c, RC_AXIS_RY, 2048, 110);
    assert(c2_step(&c, &c2, 110, &st) == 1);
    assert(st.armed && st.mode == RC_MODE_MANUAL);

    /* HID loss/disable resets the latch; a held SF cannot auto-restart. */
    rc_c2_reset(&c2);
    assert(c2.down == 0);
    assert(rc_c2_update(&c2, 1, 1, 1) == 0);
    assert(c2.down == 0);
}

static void test_key_to_mask(void)
{
    assert(rc_key_to_mask(0x130) == (1u << 0));   /* HID btn1 */
    assert(rc_key_to_mask(0x13f) == (1u << 15));  /* HID btn16 */
    assert(rc_key_to_mask(0x2c0) == (1u << 16));  /* HID btn17, no alias */
    assert(rc_key_to_mask(0x2c7) == (1u << 23));  /* HID btn24 */
    assert(rc_key_to_mask(0x2bf) == 0);
    assert(rc_key_to_mask(0x2c8) == 0);
}

static void test_profile(void)
{
    rc_profile_t p;
    rc_profile_default(&p);
    assert(p.device_vid == 0x1209 && p.device_pid == 0x4f54);
    assert(strstr(p.device_name, "Bumblebee"));
    assert(p.payload.stick_mode == 3);
    assert(p.payload.mode_normal == 2 && p.payload.mode_sport == 3 &&
           p.payload.mode_manual == 1);
    assert(p.duss_host == 0x0e00);
    assert(!strcmp(p.backend, "duss_0e00"));
    assert(!strcmp(p.identity, "rc171"));

    const char *good =
        "# generic EdgeTX USB-HID template\n"
        "device.vid=0x1209\n"
        "device.pid=0x4f54\n"
        "device.name=Joystick\n"
        "axis.roll=3\n"
        "axis.pitch=1\n"
        "axis.throttle=0\n"
        "axis.yaw=2\n"
        "axis.arm=4\n"
        "axis.mode=5\n"
        "axis.aux1=6\n"
        "axis.aux2=7\n"
        "axis.deadband=0.05\n"
        "invert.pitch=1\n"
        "payload.stick_mode=4\n"
        "payload.mode.normal=0\n"
        "payload.mode.sport=1\n"
        "payload.mode.manual=2\n"
        "duss.host=0x0e01\n"
        "backend=duss_0e00\n"
        "identity=rc171\n";
    rc_profile_default(&p);
    assert(rc_profile_parse(good, &p) == 0);
    assert(p.device_pid == 0x4f54 && !strcmp(p.device_name, "Joystick"));
    assert(p.core.axis_throttle == 0 && p.core.axis_roll == 3);
    assert(p.core.invert_pitch == 1 && feq(p.core.deadband, 0.05f));
    assert(p.payload.stick_mode == 4 && p.payload.mode_manual == 2);
    assert(p.duss_host == 0x0e01);
    /* unknown key / out-of-range / bad backend fail closed */
    rc_profile_default(&p);
    assert(rc_profile_parse("device.vid=0x1209\nunknown.key=1\n", &p) < 0);
    rc_profile_default(&p);
    assert(rc_profile_parse("axis.roll=9\n", &p) < 0);
    rc_profile_default(&p);
    assert(rc_profile_parse("backend=rf_raw\n", &p) < 0);
    rc_profile_default(&p);
    assert(rc_profile_parse("payload.mode.manual=4\n", &p) < 0);
    /* identity/backend can be disabled */
    rc_profile_default(&p);
    assert(rc_profile_parse("identity=none\nbackend=none\n", &p) == 0);
    assert(!strcmp(p.identity, "none") && !strcmp(p.backend, "none"));
}

int main(void)
{
    test_defaults_and_axes();
    test_deadband_invert();
    test_mode_debounce();
    test_arm_interlock_and_failsafe();
    test_arm_requires_observed_sf_off();
    test_c2_latched_across_mode_change();
    test_rth_payload();
    test_key_to_mask();
    test_payload_golden();
    test_profile();
    printf("test_rc_core: OK\n");
    return 0;
}
