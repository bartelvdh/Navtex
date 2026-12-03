/*
 * Who has the receiver: when an SDRplay or an RTL-SDR cannot be opened, name the
 * program that is probably holding it, instead of a bare "not available".
 *
 * Navtex and Wefax leave a note while they hold a receiver
 * (/tmp/aprs-lora-plus-sdr/<program>.<pid>: "sdrplay", "rtlsdr" or "hackrf" and its serial);
 * other programs known to take these receivers (SDRconnect, SDR++, gqrx, rtl_tcp...)
 * are looked for in the process list. It is a hint, not a lock: nothing is refused
 * because of it. The same file is in EA7JRS/Navtex and EA7JRS/Wefax; the rotor
 * (APRS-LoRa-Plus-Rotor) and S.A.T.-APRS+ (which leaves its own for its HackRF) read the same notes.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 Manuel - EA7JRS
 */
#ifndef SDR_INUSE_H
#define SDR_INUSE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* This process now holds a receiver. program: "Navtex" or "Wefax" (what a person reads);
   kind: "sdrplay", "rtlsdr" or "hackrf"; serial may be NULL. */
void sdr_inuse_mark(const char *program, const char *kind, const char *serial);
/* It let go of it (also removes a note left by an earlier call) */
void sdr_inuse_clear(void);

/* Who else may hold a receiver of that kind: writes names separated by ", " into out
   ("Navtex, SDRconnect") and returns how many. Empty and 0 when nobody is found. */
int sdr_inuse_who(const char *kind, char *out, size_t out_size);

/* For the tests: other places instead of /tmp/aprs-lora-plus-sdr and /proc (NULL = the real ones) */
void sdr_inuse_set_dirs(const char *notes_dir, const char *proc_dir);

#ifdef __cplusplus
}
#endif
#endif
