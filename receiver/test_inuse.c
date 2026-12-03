/*
 * Test of "who has the receiver", on folders made for it instead of /tmp and /proc.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 Manuel - EA7JRS
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "sdr_inuse.h"

static int checks, failed;
#define CHECK(c, what) do { checks++; if (!(c)) { failed++; printf("FAIL: %s (line %d)\n", what, __LINE__); } } while (0)

static char base[200], notes[240], proc[240];

static void put(const char *dir, const char *name, const char *text)
{
    char p[600]; FILE *f;
    snprintf(p, sizeof(p), "%s/%s", dir, name);
    f = fopen(p, "w"); if (f) { fputs(text, f); fclose(f); }
}
static void process(long pid, const char *comm)
{
    char p[400], t[80];
    snprintf(p, sizeof(p), "%s/%ld", proc, pid); mkdir(p, 0755);
    snprintf(p, sizeof(p), "%ld/comm", pid); snprintf(t, sizeof(t), "%s\n", comm);
    put(proc, p, t);
}

int main(void)
{
    char who[80], p[600], cmd[700];
    int n;

    snprintf(base, sizeof(base), "/tmp/test_inuse.%ld", (long) getpid());
    snprintf(notes, sizeof(notes), "%s/notes", base); snprintf(proc, sizeof(proc), "%s/proc", base);
    mkdir(base, 0755); mkdir(proc, 0755);
    sdr_inuse_set_dirs(notes, proc);

    n = sdr_inuse_who("sdrplay", who, sizeof(who));
    CHECK(n == 0 && who[0] == '\0', "nobody: empty");

    /* this process leaves its note and does not see itself */
    process((long) getpid(), "test_inuse");
    sdr_inuse_mark("Wefax", "sdrplay", "24020AC370");
    snprintf(p, sizeof(p), "%s/Wefax.%ld", notes, (long) getpid());
    CHECK(access(p, R_OK) == 0, "the note is written");
    n = sdr_inuse_who("sdrplay", who, sizeof(who));
    CHECK(n == 0, "one does not count oneself");

    /* another program of ours, alive, with an SDRplay */
    process(4001, "navtexreceiver");
    put(notes, "Navtex.4001", "sdrplay 24020AC370\n");
    n = sdr_inuse_who("sdrplay", who, sizeof(who));
    CHECK(n == 1 && strcmp(who, "Navtex") == 0, "Navtex holds an SDRplay");
    n = sdr_inuse_who("rtlsdr", who, sizeof(who));
    CHECK(n == 0, "but no RTL-SDR");

    /* a note of a process that is gone does not count */
    put(notes, "Navtex.4002", "rtlsdr 00000001\n");
    n = sdr_inuse_who("rtlsdr", who, sizeof(who));
    CHECK(n == 0, "the note of a dead process is ignored");

    /* SDRconnect in the process list, under its long name cut to 15 characters */
    process(4003, "SDRconnect_head");
    n = sdr_inuse_who("sdrplay", who, sizeof(who));
    CHECK(n == 2 && strcmp(who, "Navtex, SDRconnect") == 0, "Navtex and SDRconnect");
    n = sdr_inuse_who("rtlsdr", who, sizeof(who));
    CHECK(n == 0, "SDRconnect does not take an RTL-SDR");
    process(4004, "SDRconnect");
    n = sdr_inuse_who("sdrplay", who, sizeof(who));
    CHECK(n == 2, "two SDRconnect processes are named once");

    process(4005, "rtl_tcp"); process(4006, "bash"); process(4007, "sdrpp");
    n = sdr_inuse_who("rtlsdr", who, sizeof(who));
    CHECK(n == 2 && strstr(who, "rtl_tcp") != NULL && strstr(who, "SDR++") != NULL, "rtl_tcp and SDR++ for an RTL-SDR, not bash");

    /* what a note says is not trusted: odd names are cut, and a small buffer is respected */
    process(4008, "x");
    put(notes, "<b>Evil.4008", "sdrplay x\n");
    put(notes, "Ok<script>.4008", "sdrplay x\n");
    n = sdr_inuse_who("sdrplay", who, sizeof(who));
    CHECK(strchr(who, '<') == NULL && strstr(who, "Ok") != NULL, "no markup gets through");
    n = sdr_inuse_who("sdrplay", who, 8);
    CHECK(strlen(who) < 8, "a small buffer is not overrun");

    sdr_inuse_clear();
    CHECK(access(p, R_OK) != 0, "the note is removed on release");

    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", base);
    if (system(cmd) != 0) { /* left behind in /tmp */ }
    printf("sdr_inuse: %d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
