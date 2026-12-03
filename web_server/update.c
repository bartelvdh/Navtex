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
