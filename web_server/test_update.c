/*
 * Navtex · test of the update request and state the web page uses (web_server/update.c).
 * Nothing is updated here: only the two files of a folder made for the test.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 Manuel - EA7JRS
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>

#include "update.h"

static int checks, failed;
#define CHECK(c, what) do { checks++; if (!(c)) { failed++; printf("FAIL line %d: %s\n", __LINE__, what); } } while (0)

static void put(const char *path, const char *text) { FILE *f = fopen(path, "wb"); if (f != NULL) { fputs(text, f); fclose(f); } }
static int has(const char *json, const char *piece) { return json != NULL && strstr(json, piece) != NULL; }

static int fake_get(const char *tag, char *out, size_t n)
{
    const char *v = strcmp(tag, "update.notify") == 0 ? "off" : strcmp(tag, "update.mode") == 0 ? "auto"
                  : strcmp(tag, "update.from") == 0 ? "22" : strcmp(tag, "update.to") == 0 ? "25" : NULL;
    if (v == NULL) return 0;
    snprintf(out, n, "%s", v);
    return 1;
}

int main(void)
{
    char dir[] = "/tmp/update_test_XXXXXX", conf[300], req[300], state[300], other[300], buf[64], *j;
    FILE *f;

    if (mkdtemp(dir) == NULL) { printf("no temporary folder\n"); return 1; }
    snprintf(conf, sizeof(conf), "%s/actualizar.conf", dir);
    snprintf(req, sizeof(req), "%s/%s", dir, UPDATE_REQUEST_FILE);
    snprintf(state, sizeof(state), "%s/%s", dir, UPDATE_STATE_FILE);
    snprintf(other, sizeof(other), "%s/otro", dir);

    /* no helper on this machine */
    j = update_state_json(dir, conf);
    CHECK(has(j, "\"state\":\"none\"") && has(j, "\"helper\":false") && has(j, "\"pending\":false"), "nothing installed, nothing told");
    free(j);
    CHECK(update_request(dir, conf, "install") == -1 && access(req, F_OK) != 0, "without the helper no request is left");

    /* with it */
    put(conf, "REPO=/x\n");
    CHECK(update_request(dir, conf, "reboot") == -2 && update_request(dir, conf, "") == -2 && access(req, F_OK) != 0, "only the two known requests");
    CHECK(update_request(dir, conf, "check") == 0, "a check is asked for");
    f = fopen(req, "rb"); buf[0] = '\0'; if (f != NULL) { if (fgets(buf, sizeof(buf), f) == NULL) buf[0] = '\0'; fclose(f); }
    CHECK(strcmp(buf, "comprobar\n") == 0, "with its word");
    j = update_state_json(dir, conf);
    CHECK(has(j, "\"helper\":true") && has(j, "\"pending\":true"), "and the page sees it waits");
    free(j);
    CHECK(update_request(dir, conf, "install") == 0, "an installation replaces it");
    f = fopen(req, "rb"); buf[0] = '\0'; if (f != NULL) { if (fgets(buf, sizeof(buf), f) == NULL) buf[0] = '\0'; fclose(f); }
    CHECK(strcmp(buf, "instalar\n") == 0, "with its word");
    unlink(req);

    /* the request is never written through a link */
    put(other, "untouched");
    CHECK(symlink(other, req) == 0 && update_request(dir, conf, "install") == -3, "a link in its place is not followed");
    f = fopen(other, "rb"); buf[0] = '\0'; if (f != NULL) { if (fgets(buf, sizeof(buf), f) == NULL) buf[0] = '\0'; fclose(f); }
    CHECK(strcmp(buf, "untouched") == 0, "and what it pointed to stays as it was");
    unlink(req);

    /* what the helper tells */
    put(state, "{\"state\":\"available\",\"installed\":\"0.5.0\",\"available\":\"0.6.0\",\"behind\":3,\"helper\":false,\"pending\":true}");
    j = update_state_json(dir, conf);
    CHECK(has(j, "\"state\":\"available\"") && has(j, "\"available\":\"0.6.0\"") && has(j, "\"behind\":3"), "the state of the helper is passed on");
    CHECK(has(j, "\"helper\":true") && has(j, "\"pending\":false") && !has(j, "\"helper\":false"), "but helper and pending are the server's own");
    free(j);
    put(state, "[1,2,3]");
    j = update_state_json(dir, conf);
    CHECK(has(j, "\"state\":\"none\""), "a file that is not an object tells nothing");
    free(j);
    put(state, "{\"state\":\"ok\"");
    j = update_state_json(dir, conf);
    CHECK(has(j, "\"state\":\"none\""), "nor one cut short");
    free(j);
    {
        static char big[20000];
        memset(big, ' ', sizeof(big) - 1); memcpy(big, "{\"state\":\"ok\"}", 14);
        put(state, big);
        j = update_state_json(dir, conf);
        CHECK(has(j, "\"state\":\"none\""), "nor one far too long");
        free(j);
    }

    /* looking and installing by itself */
    {
        struct update_settings st;
        struct update_schedule sch;
        const char *avail = "{\"state\":\"available\",\"available_commit\":\"abc1234\",\"behind\":2,\"helper\":true,\"pending\":false}";

        update_read_settings(NULL, &st);
        CHECK(st.notify == 1 && st.automatic == 0 && st.from == 3 && st.to == 5, "defaults: notice on, manual, 3 to 5");
        update_read_settings(fake_get, &st);
        CHECK(st.notify == 0 && st.automatic == 1 && st.from == 22 && st.to == 5, "settings read; an hour that is not one keeps its default");

        CHECK(update_in_window(3, 3, 5) && update_in_window(4, 3, 5) && !update_in_window(5, 3, 5) && !update_in_window(2, 3, 5), "window 3 to 5");
        CHECK(update_in_window(23, 22, 2) && update_in_window(1, 22, 2) && !update_in_window(2, 22, 2) && !update_in_window(12, 22, 2), "window across midnight");
        CHECK(!update_in_window(3, 3, 3) && !update_in_window(24, 0, 23) && !update_in_window(-1, 0, 23), "no window; impossible hours");

        memset(&sch, 0, sizeof(sch)); sch.started = 1000;
        update_read_settings(NULL, &st);
        CHECK(!update_check_due(&sch, &st, 1060) && update_check_due(&sch, &st, 1000 + UPDATE_FIRST_CHECK_S), "first look two minutes after starting");
        sch.last_check = 5000;
        CHECK(!update_check_due(&sch, &st, 5000 + UPDATE_CHECK_EVERY_S - 1) && update_check_due(&sch, &st, 5000 + UPDATE_CHECK_EVERY_S), "then every six hours");
        st.notify = 0;
        CHECK(!update_check_due(&sch, &st, 9999999), "neither notice nor automatic: it does not look");
        st.automatic = 1;
        CHECK(update_check_due(&sch, &st, 9999999), "automatic alone looks too");

        CHECK(update_install_due(&sch, &st, avail, 3, 2026), "automatic, new version, inside the window: install");
        CHECK(!update_install_due(&sch, &st, avail, 12, 2026), "not outside the window");
        CHECK(!update_install_due(&sch, &st, avail, 3, 1970), "not without a clock");
        st.automatic = 0;
        CHECK(!update_install_due(&sch, &st, avail, 3, 2026), "not in manual mode");
        st.automatic = 1;
        CHECK(!update_install_due(&sch, &st, "{\"state\":\"uptodate\",\"available_commit\":\"abc1234\",\"behind\":0,\"helper\":true,\"pending\":false}", 3, 2026), "not when up to date");
        CHECK(!update_install_due(&sch, &st, "{\"state\":\"error\",\"available_commit\":\"abc1234\",\"behind\":2,\"helper\":true,\"pending\":false}", 3, 2026), "not after an error");
        CHECK(!update_install_due(&sch, &st, "{\"state\":\"available\",\"available_commit\":\"abc1234\",\"behind\":2,\"helper\":true,\"pending\":true}", 3, 2026), "not with a request waiting");
        CHECK(!update_install_due(&sch, &st, "nonsense", 3, 2026), "not from a state that is not one");
        snprintf(sch.tried, sizeof(sch.tried), "abc1234");
        CHECK(!update_install_due(&sch, &st, avail, 3, 2026), "never twice the same version");

        /* a step of the schedule, with the files */
        put(conf, "REPO=/x\n");
        memset(&sch, 0, sizeof(sch)); sch.started = 1000;
        update_read_settings(NULL, &st);
        CHECK(update_tick(&sch, &st, dir, conf, 1010) == 0 && access(req, F_OK) != 0, "too early: nothing asked");
        CHECK(update_tick(&sch, &st, dir, conf, 1200) == 1 && sch.last_check == 1200, "then a check");
        f = fopen(req, "rb"); buf[0] = '\0'; if (f != NULL) { if (fgets(buf, sizeof(buf), f) == NULL) buf[0] = '\0'; fclose(f); }
        CHECK(strcmp(buf, "comprobar\n") == 0, "with its word");
        unlink(req);
        put(state, "{\"state\":\"available\",\"available_commit\":\"abc1234\",\"behind\":2}");
        CHECK(update_tick(&sch, &st, dir, conf, 1300) == 0 && access(req, F_OK) != 0, "manual mode: a new version is only told");
        st.automatic = 1; st.from = 0; st.to = 0;
        CHECK(update_tick(&sch, &st, dir, conf, 1796479748L) == 1, "(six hours later it looks again)");
        unlink(req);
        CHECK(update_tick(&sch, &st, dir, conf, 1796479800L) == 0 && access(req, F_OK) != 0, "automatic without a window: nothing installed");
        {
            time_t t = 1796479800L; struct tm lt; localtime_r(&t, &lt);
            st.from = lt.tm_hour; st.to = (lt.tm_hour + 1) % 24;
        }
        CHECK(update_tick(&sch, &st, dir, conf, 1796479800L) == 2 && strcmp(sch.tried, "abc1234") == 0, "automatic inside the window: installation asked");
        f = fopen(req, "rb"); buf[0] = '\0'; if (f != NULL) { if (fgets(buf, sizeof(buf), f) == NULL) buf[0] = '\0'; fclose(f); }
        CHECK(strcmp(buf, "instalar\n") == 0, "with its word");
        unlink(req);
        CHECK(update_tick(&sch, &st, dir, conf, 1796479830L) == 0 && access(req, F_OK) != 0, "and not asked again for the same version");
        unlink(conf);
        memset(&sch, 0, sizeof(sch)); sch.started = 1000;
        CHECK(update_tick(&sch, &st, dir, conf, 99999) == 0 && sch.last_check == 0, "without the helper nothing is done");
    }

    unlink(state); unlink(conf); unlink(other); rmdir(dir);
    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
