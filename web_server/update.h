/*
 * Updating the program from its own web page.
 *
 * The web server never updates anything itself: it runs without privileges and locked in its
 * folder. It only leaves a request (one word in a file of its data folder) and reads the state
 * another file tells. A helper installed by tools/instalar-servicios.sh, started by systemd as
 * root when the request appears, does the work: git, compiling and installing.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 Manuel - EA7JRS
 */
#ifndef WEB_UPDATE_H
#define WEB_UPDATE_H

#ifdef __cplusplus
extern "C" {
#endif

#define UPDATE_REQUEST_FILE "actualizar.pedido"
#define UPDATE_STATE_FILE "actualizacion.json"

/* The state as JSON (to be freed): what the helper last wrote, plus "helper" (is it installed?)
   and "pending" (a request waits to be taken). Never NULL unless out of memory. */
char *update_state_json(const char *data_dir, const char *helper_conf);

/* Leaves a request: what is "check" or "install". 0 done, -1 no helper on this machine,
   -2 not a request, -3 the file cannot be written. */
int update_request(const char *data_dir, const char *helper_conf, const char *what);

/* --- Looking and installing by itself, as the WebUI of the APRS LoRa+ iGate does ---
   Four settings: "update.notify" (on / off; on when not set), "update.mode" (manual / auto; manual when
   not set), "update.from" and "update.to" (local hours 0-23; 3 and 5 when not set). With the notice or
   the automatic mode the server asks the helper to look two minutes after it starts and every six
   hours; in automatic mode it asks it to install inside [from, to), with the clock set, and never
   twice the same version. */

#define UPDATE_FIRST_CHECK_S 120
#define UPDATE_CHECK_EVERY_S (6 * 3600)

struct update_settings { int notify, automatic, from, to; };
struct update_schedule { long started, last_check; char tried[16]; };

/* how a setting is read: 1 when found, the text in out */
typedef int (*update_get_setting) (const char *tag, char *out, size_t out_size);

/* The settings, with their defaults for whatever is missing or wrong. get may be NULL. */
void update_read_settings(update_get_setting get, struct update_settings *s);

/* Is the local hour inside [from, to)? It may cross midnight; from = to is no window at all. */
int update_in_window(int hour, int from, int to);

/* Is it time to look? */
int update_check_due(const struct update_schedule *sch, const struct update_settings *s, long now);

/* Is it time to install what the state (the JSON of update_state_json) tells there is? hour is the
   local hour and year the local year (no window without a clock). */
int update_install_due(const struct update_schedule *sch, const struct update_settings *s, const char *state_json, int hour, int year);

/* One step of the schedule: asks the helper for whatever is due. Returns 0 nothing, 1 a check, 2 an installation. */
int update_tick(struct update_schedule *sch, const struct update_settings *s, const char *data_dir, const char *helper_conf, long now);

/* Starts the thread that does it (a step every 30 s). The strings must outlive it. 0 started. */
int update_start(const char *data_dir, const char *helper_conf, update_get_setting get);

#ifdef __cplusplus
}
#endif
#endif
