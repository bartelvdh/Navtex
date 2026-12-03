/*
 * Who has the receiver. See sdr_inuse.h.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 Manuel - EA7JRS
 */
#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "sdr_inuse.h"

static const char *notes_dir = "/tmp/aprs-lora-plus-sdr";
static const char *proc_dir = "/proc";
static char my_note[200] = "";

/* Programs of others that take these receivers: start of the process name (as in
   /proc/<pid>/comm, at most 15 characters), which receivers, and the name to show */
static const struct { const char *comm; const char *kinds; const char *name; } others[] = {
    { "SDRconnect",     "sdrplay",        "SDRconnect" },
    { "sdrpp",          "sdrplay rtlsdr hackrf", "SDR++" },
    { "gqrx",           "sdrplay rtlsdr hackrf", "gqrx" },
    { "CubicSDR",       "sdrplay rtlsdr hackrf", "CubicSDR" },
    { "SoapySDRServer", "sdrplay rtlsdr hackrf", "SoapySDR server" },
    { "hackrf_transfer", "hackrf",        "hackrf_transfer" },
    { "hackrf_sweep",   "hackrf",         "hackrf_sweep" },
    { "rsp_tcp",        "sdrplay",        "rsp_tcp" },
    { "rtl_tcp",        "rtlsdr",         "rtl_tcp" },
    { "rtl_fm",         "rtlsdr",         "rtl_fm" },
    { "rtl_sdr",        "rtlsdr",         "rtl_sdr" },
    { "rtl_433",        "rtlsdr",         "rtl_433" },
    { "rtl_ais",        "rtlsdr",         "rtl_ais" },
    { "dump1090",       "rtlsdr",         "dump1090" },
    { "readsb",         "rtlsdr",         "readsb" },
    { "AIS-catcher",    "rtlsdr sdrplay", "AIS-catcher" },
};

void sdr_inuse_set_dirs(const char *notes, const char *proc)
{
    notes_dir = notes != NULL ? notes : "/tmp/aprs-lora-plus-sdr";
    proc_dir = proc != NULL ? proc : "/proc";
}

/* Letters, digits and a few signs only: what is read here ends up on a web page */
static void clean(char *s, size_t max)
{
    size_t i;
    for (i = 0; s[i] != '\0' && i < max; i++)
        if (!isalnum((unsigned char) s[i]) && strchr(" +-_.", s[i]) == NULL) break;
    s[i] = '\0';
    while (i > 0 && s[i - 1] == ' ') s[--i] = '\0';
}

static int has_word(const char *list, const char *word)
{
    size_t n = strlen(word);
    const char *p = list;
    while ((p = strstr(p, word)) != NULL)
    {
        if ((p == list || p[-1] == ' ') && (p[n] == '\0' || p[n] == ' ')) return 1;
        p += n;
    }
    return 0;
}

static void add_name(char *out, size_t out_size, const char *name, int *count)
{
    size_t have = strlen(out);
    if (has_word(out, name)) return;                    /* each program once */
    if (have + strlen(name) + 3 > out_size) return;
    if (have > 0) strcat(out, ", ");
    strcat(out, name);
    (*count)++;
}

static int read_line(const char *path, char *buf, size_t size)
{
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    ssize_t n;
    if (fd < 0) return 0;
    n = read(fd, buf, size - 1);
    close(fd);
    if (n <= 0) return 0;
    buf[n] = '\0';
    buf[strcspn(buf, "\r\n")] = '\0';
    return 1;
}

static int alive(long pid)
{
    char path[300];
    struct stat st;
    snprintf(path, sizeof(path), "%s/%ld", proc_dir, pid);
    return stat(path, &st) == 0;
}

void sdr_inuse_clear(void)
{
    if (my_note[0] != '\0') unlink(my_note);
    my_note[0] = '\0';
}

void sdr_inuse_mark(const char *program, const char *kind, const char *serial)
{
    char text[100];
    int fd;

    sdr_inuse_clear();
    mkdir(notes_dir, 01777);
    chmod(notes_dir, 01777);                            /* whatever the umask: other users leave theirs too */
    snprintf(my_note, sizeof(my_note), "%s/%s.%ld", notes_dir, program, (long) getpid());
    unlink(my_note);
    fd = open(my_note, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644);
    if (fd < 0) { my_note[0] = '\0'; return; }          /* a hint only: carry on without it */
    snprintf(text, sizeof(text), "%s %s\n", kind, serial != NULL ? serial : "");
    if (write(fd, text, strlen(text)) < 0) { /* nothing to do about it */ }
    close(fd);
}

int sdr_inuse_who(const char *kind, char *out, size_t out_size)
{
    DIR *d;
    struct dirent *e;
    int count = 0;

    if (out_size == 0) return 0;
    out[0] = '\0';

    /* the notes of Navtex and Wefax */
    if ((d = opendir(notes_dir)) != NULL)
    {
        while ((e = readdir(d)) != NULL)
        {
            char name[64], path[400], line[100];
            const char *dot = strrchr(e->d_name, '.');
            long pid;
            if (dot == NULL || dot == e->d_name || (size_t) (dot - e->d_name) >= sizeof(name)) continue;
            pid = atol(dot + 1);
            if (pid <= 0 || pid == (long) getpid() || !alive(pid)) continue;
            snprintf(path, sizeof(path), "%s/%s", notes_dir, e->d_name);
            if (!read_line(path, line, sizeof(line))) continue;
            line[strcspn(line, " ")] = '\0';
            if (strcmp(line, kind) != 0) continue;
            memcpy(name, e->d_name, (size_t) (dot - e->d_name));
            name[dot - e->d_name] = '\0';
            clean(name, 30);
            if (name[0] != '\0') add_name(out, out_size, name, &count);
        }
        closedir(d);
    }

    /* programs of others, by their process name */
    if ((d = opendir(proc_dir)) != NULL)
    {
        while ((e = readdir(d)) != NULL)
        {
            char path[400], comm[64];
            size_t i;
            if (!isdigit((unsigned char) e->d_name[0]) || atol(e->d_name) == (long) getpid()) continue;
            snprintf(path, sizeof(path), "%s/%s/comm", proc_dir, e->d_name);
            if (!read_line(path, comm, sizeof(comm))) continue;
            for (i = 0; i < sizeof(others) / sizeof(others[0]); i++)
                if (strncmp(comm, others[i].comm, strlen(others[i].comm)) == 0 && has_word(others[i].kinds, kind))
                    add_name(out, out_size, others[i].name, &count);
        }
        closedir(d);
    }
    return count;
}
