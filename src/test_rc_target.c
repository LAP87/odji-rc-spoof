/* Host tests for FPV RC3 Spoofer target profiles (strict, fail-closed). */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rc_target.h"

static char *read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    assert(f != NULL);
    assert(fseek(f, 0, SEEK_END) == 0);
    long n = ftell(f);
    assert(n > 0);
    rewind(f);
    char *buf = calloc(1, (size_t)n + 1);
    assert(buf != NULL);
    assert(fread(buf, 1, (size_t)n, f) == (size_t)n);
    fclose(f);
    return buf;
}

int main(void)
{
    rc_target_t def;
    rc_target_default(&def);
    assert(rc_target_validate(&def) == 0);
    assert(!strcmp(def.id, "neo2_n3"));
    assert(!strcmp(def.platform, "zv300"));
    assert(!strcmp(def.firmware, "1.0.1500"));
    assert(!strcmp(def.identity, "rc171"));
    assert(!strcmp(def.identity_update, "updateRCInfo"));
    assert(def.identity_type == 6);
    assert(def.identity_offset == 0x134);
    assert(!strcmp(def.backend, "duss_0e00"));
    assert(def.duss_host == 0x0e00);
    assert(def.payload.stick_mode == 3);
    assert(def.payload.mode_normal == 2);
    assert(def.payload.mode_sport == 3);
    assert(def.payload.mode_manual == 1);
    assert(!strcmp(def.buttons, "rc3_s13"));
    assert(def.manual_fswitch == 0x00);

    /* The checked-in target file must match the built-in neo2_n3 profile. */
    char *txt = read_file("../targets/neo2_n3.conf");
    rc_target_t from_file;
    rc_target_clear(&from_file);
    assert(rc_target_parse(txt, &from_file) == 0);
    assert(rc_target_validate(&from_file) == 0);
    assert(!strcmp(from_file.id, def.id));
    assert(!strcmp(from_file.platform, def.platform));
    assert(!strcmp(from_file.firmware, def.firmware));
    assert(!strcmp(from_file.backend, def.backend));
    assert(!strcmp(from_file.identity, def.identity));
    assert(!strcmp(from_file.identity_update, def.identity_update));
    assert(from_file.identity_type == def.identity_type);
    assert(from_file.identity_offset == def.identity_offset);
    assert(from_file.duss_host == def.duss_host);
    assert(from_file.payload.stick_mode == def.payload.stick_mode);
    assert(from_file.payload.mode_normal == def.payload.mode_normal);
    assert(from_file.payload.mode_sport == def.payload.mode_sport);
    assert(from_file.payload.mode_manual == def.payload.mode_manual);
    assert(!strcmp(from_file.buttons, def.buttons));
    assert(from_file.manual_fswitch == def.manual_fswitch);
    free(txt);

    /* Resolve built-in without any directory/file. */
    rc_target_t r;
    assert(rc_target_resolve(NULL, NULL, &r) == 0);
    assert(!strcmp(r.id, "neo2_n3"));
    assert(rc_target_resolve("neo2_n3", "/nonexistent", &r) == 0);
    assert(rc_target_resolve("neo2_n3", "../targets", &r) == 0);
    /* Built-in G3/G2 targets and their checked-in files. */
    assert(rc_target_resolve("neo2_g3", NULL, &r) == 0);
    assert(!strcmp(r.platform, "zv902") && !strcmp(r.firmware, "1.0.1600"));
    assert(r.identity_offset == 0x134);
    assert(!strcmp(r.identity_update, "updateRCInfo"));
    assert(rc_target_resolve("neo2_g3", "../targets", &r) == 0);
    assert(rc_target_resolve("neo2_g2", NULL, &r) == 0);
    assert(!strcmp(r.platform, "zv900") && !strcmp(r.firmware, "1.15.0"));
    assert(r.identity_offset == 0x114);
    assert(!strcmp(r.identity_update, "updateRCProductType"));
    assert(rc_target_resolve("neo2_g2", "../targets", &r) == 0);
    char *g2txt = read_file("../targets/neo2_g2.conf");
    rc_target_clear(&from_file);
    assert(rc_target_parse(g2txt, &from_file) == 0);
    assert(rc_target_validate(&from_file) == 0);
    assert(from_file.identity_offset == 0x114);
    assert(!strcmp(from_file.identity_update, "updateRCProductType"));
    free(g2txt);
    /* Unknown/unsafe ids and missing external files fail closed. */
    assert(rc_target_resolve("avata2_n3", NULL, &r) < 0);
    assert(rc_target_resolve("../neo2_n3", NULL, &r) < 0);
    assert(rc_target_resolve("Bad", NULL, &r) < 0);

    /* Strict parser rejects unknown keys, bad ranges and incomplete targets. */
    rc_target_clear(&r);
    assert(rc_target_parse("target.id=neo2_n3\nunknown.key=1\n", &r) < 0);
    rc_target_clear(&r);
    assert(rc_target_parse("identity.type=99\n", &r) < 0);
    rc_target_clear(&r);
    assert(rc_target_parse("payload.mode.manual=4\n", &r) < 0);
    rc_target_clear(&r);
    assert(rc_target_parse("target.id=neo2_n3\n", &r) == 0);
    assert(rc_target_validate(&r) < 0); /* missing required fields */

    /* Target application: target wins over legacy profile target keys, but a
     * controller profile can still force safe observer mode with none. */
    rc_profile_t p;
    rc_profile_default(&p);
    assert(rc_profile_parse("backend=duss_0e00\nidentity=rc171\n"
                            "payload.stick_mode=4\n", &p) == 0);
    assert(rc_target_apply(&def, &p) == 0);
    assert(p.payload.stick_mode == 3);
    assert(p.duss_host == 0x0e00);
    assert(!strcmp(p.backend, "duss_0e00"));
    assert(!strcmp(p.identity, "rc171"));

    rc_profile_default(&p);
    assert(rc_profile_parse("backend=none\nidentity=none\n", &p) == 0);
    assert(rc_target_apply(&def, &p) == 0);
    assert(!strcmp(p.backend, "none"));
    assert(!strcmp(p.identity, "none"));
    assert(p.payload.stick_mode == 3);

    /* Checked-in verified Bumblebee controller profile parses cleanly. */
    char *prof = read_file("../profiles/bumblebee_usb_hid.conf");
    rc_profile_default(&p);
    assert(rc_profile_parse(prof, &p) == 0);
    assert(!strcmp(p.target, "neo2_n3"));
    assert(p.device_vid == 0x1209 && p.device_pid == 0x4f54);
    assert(rc_target_resolve(p.target, "../targets", &r) == 0);
    assert(rc_target_apply(&r, &p) == 0);
    assert(!strcmp(p.backend, "duss_0e00") && p.duss_host == 0x0e00);
    assert(p.payload.mode_manual == 1);
    free(prof);

    printf("test_rc_target: OK\n");
    return 0;
}
