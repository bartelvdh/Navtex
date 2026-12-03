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

#ifdef __cplusplus
}
#endif
#endif
