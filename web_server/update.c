/*
 * Updating the program from its own web page: the request and the state. See update.h.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 Manuel - EA7JRS
 */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <cjson/cJSON.h>

#include <pthread.h>
#include <time.h>

#include "update.h"

#define MAX_STATE 8192

char *update_state_json(const char *data_dir, const char *helper_conf)
{
    char path[600], *text = NULL, *out;
    cJSON *j = NULL;
    FILE *f;

    snprintf(path, sizeof(path), "%s/%s", data_dir, UPDATE_STATE_FILE);
    if ((f = fopen(path, "rb")) != NULL) {
        if ((text = malloc(MAX_STATE + 1)) != NULL) {
            size_t n = fread(text, 1, MAX_STATE, f);
            text[n] = '\0';
            /* a file longer than it should be, or one that is not an object, tells nothing */
            if (n < MAX_STATE) j = cJSON_Parse(text);
            if (j != NULL && !cJSON_IsObject(j)) { cJSON_Delete(j); j = NULL; }
            free(text);
        }
        fclose(f);
    }
    if (j == NULL) {
        if ((j = cJSON_CreateObject()) == NULL) return NULL;
        cJSON_AddStringToObject(j, "state", "none");
    }
    cJSON_DeleteItemFromObject(j, "helper");
    cJSON_DeleteItemFromObject(j, "pending");
    cJSON_AddBoolToObject(j, "helper", access(helper_conf, R_OK) == 0);
    snprintf(path, sizeof(path), "%s/%s", data_dir, UPDATE_REQUEST_FILE);
    cJSON_AddBoolToObject(j, "pending", access(path, F_OK) == 0);
    out = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    return out;
}

int update_request(const char *data_dir, const char *helper_conf, const char *what)
{
    char path[600];
    const char *word;
    int fd;
    ssize_t n;

    if (strcmp(what, "check") == 0) word = "comprobar\n";
    else if (strcmp(what, "install") == 0) word = "instalar\n";
    else return -2;
    if (access(helper_conf, R_OK) != 0) return -1;
    snprintf(path, sizeof(path), "%s/%s", data_dir, UPDATE_REQUEST_FILE);
    /* never through a link someone left there */
    if ((fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0644)) < 0) return -3;
    n = write(fd, word, strlen(word));
    close(fd);
    return n == (ssize_t) strlen(word) ? 0 : -3;
}


/* --- looking and installing by itself --- */

static int hour_of(const char *text, int fallback)
{
    char *end;
    long v;

    if (text[0] == '\0') return fallback;
    v = strtol(text, &end, 10);
    return (*end == '\0' && v >= 0 && v <= 23) ? (int) v : fallback;
}

void update_read_settings(update_get_setting get, struct update_settings *s)
{
    char v[16];

    s->notify = 1; s->automatic = 0; s->from = 3; s->to = 5;
    if (get == NULL) return;
    if (get("update.notify", v, sizeof(v)) && strcmp(v, "off") == 0) s->notify = 0;
    if (get("update.mode", v, sizeof(v)) && strcmp(v, "auto") == 0) s->automatic = 1;
    if (get("update.from", v, sizeof(v))) s->from = hour_of(v, 3);
    if (get("update.to", v, sizeof(v))) s->to = hour_of(v, 5);
}

int update_in_window(int hour, int from, int to)
{
    if (hour < 0 || hour > 23 || from == to) return 0;
    if (from < to) return hour >= from && hour < to;
    return hour >= from || hour < to;
}

int update_check_due(const struct update_schedule *sch, const struct update_settings *s, long now)
{
    if (!s->notify && !s->automatic) return 0;
    if (sch->last_check == 0) return now - sch->started >= UPDATE_FIRST_CHECK_S;
    return now - sch->last_check >= UPDATE_CHECK_EVERY_S;
}

int update_install_due(const struct update_schedule *sch, const struct update_settings *s, const char *state_json, int hour, int year)
{
    cJSON *j, *state, *commit, *behind;
    int due = 0;

    if (!s->automatic || year < 2024 || !update_in_window(hour, s->from, s->to)) return 0;
    if ((j = cJSON_Parse(state_json)) == NULL) return 0;
    state = cJSON_GetObjectItem(j, "state");
    commit = cJSON_GetObjectItem(j, "available_commit");
    behind = cJSON_GetObjectItem(j, "behind");
    if (cJSON_IsString(state) && strcmp(state->valuestring, "available") == 0
        && cJSON_IsNumber(behind) && behind->valueint > 0
        && cJSON_IsString(commit) && commit->valuestring[0] != '\0' && strcmp(commit->valuestring, sch->tried) != 0
        && cJSON_IsTrue(cJSON_GetObjectItem(j, "helper")) && cJSON_IsFalse(cJSON_GetObjectItem(j, "pending")))
        due = 1;
    cJSON_Delete(j);
    return due;
}

int update_tick(struct update_schedule *sch, const struct update_settings *s, const char *data_dir, const char *helper_conf, long now)
{
    time_t t = (time_t) now;
    struct tm lt;
    char *state;
    int what = 0;

    if (access(helper_conf, R_OK) != 0) return 0;
    if (update_check_due(sch, s, now)) {
        sch->last_check = now;
        return update_request(data_dir, helper_conf, "check") == 0 ? 1 : 0;
    }
    if (!s->automatic || localtime_r(&t, &lt) == NULL) return 0;
    if ((state = update_state_json(data_dir, helper_conf)) == NULL) return 0;
    if (update_install_due(sch, s, state, lt.tm_hour, lt.tm_year + 1900)) {
        cJSON *j = cJSON_Parse(state);
        cJSON *commit = j != NULL ? cJSON_GetObjectItem(j, "available_commit") : NULL;
        /* remembered before asking: the same version is never tried twice by itself */
        snprintf(sch->tried, sizeof(sch->tried), "%s", cJSON_IsString(commit) ? commit->valuestring : "");
        cJSON_Delete(j);
        if (update_request(data_dir, helper_conf, "install") == 0) {
            printf("Automatic update: installing %s\n", sch->tried);
            fflush(stdout);
            what = 2;
        }
    }
    free(state);
    return what;
}

static const char *thread_dir, *thread_conf;
static update_get_setting thread_get;

static void *update_thread(void *arg)
{
    struct update_schedule sch;
    struct update_settings s;

    (void) arg;
    memset(&sch, 0, sizeof(sch));
    sch.started = (long) time(NULL);
    for (;;) {
        sleep(30);
        update_read_settings(thread_get, &s);
        update_tick(&sch, &s, thread_dir, thread_conf, (long) time(NULL));
    }
    return NULL;
}

int update_start(const char *data_dir, const char *helper_conf, update_get_setting get)
{
    pthread_t th;

    thread_dir = data_dir; thread_conf = helper_conf; thread_get = get;
    if (pthread_create(&th, NULL, update_thread, NULL) != 0) return -1;
    pthread_detach(th);
    return 0;
}
