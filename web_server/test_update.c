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
#include <unistd.h>
#include <sys/stat.h>

#include "update.h"

static int checks, failed;
#define CHECK(c, what) do { checks++; if (!(c)) { failed++; printf("FAIL line %d: %s\n", __LINE__, what); } } while (0)

static void put(const char *path, const char *text) { FILE *f = fopen(path, "wb"); if (f != NULL) { fputs(text, f); fclose(f); } }
static int has(const char *json, const char *piece) { return json != NULL && strstr(json, piece) != NULL; }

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

    unlink(state); unlink(conf); unlink(other); rmdir(dir);
    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
