/*
 * Navtex receiver: from the 1 008 000 S/s asked of an RTL-SDR to the 252 000 S/s
 * the rest of the program works with. A low-pass filter and one sample kept of
 * every 4.
 *
 * Sampling the dongle four times faster and filtering here, instead of asking
 * it for 252 kS/s, is an improvement by bartelvdh in the original receiver
 * (bartelvdh/Navtex, MIT, commit 5957657: "rtl-sdr gives bad results with 252k
 * sample rate"). This file is a new implementation of that idea.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 Manuel - EA7JRS (fork EA7JRS/Navtex). See COPYING.md.
 */
#ifndef RTL_DECIM_H
#define RTL_DECIM_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RTL_DECIM_FACTOR 4
#define RTL_DECIM_IN_RATE (252000 * RTL_DECIM_FACTOR)

struct rtl_decim;

struct rtl_decim *rtl_decim_new(void);
void rtl_decim_free(struct rtl_decim *d);

/* iq: pairs I, Q of unsigned 8 bit samples, as the dongle gives them.
   xi, xq: room for n_pairs / 4 + 1 samples each. Returns how many were written. */
size_t rtl_decim_feed(struct rtl_decim *d, const unsigned char *iq, size_t n_pairs, short *xi, short *xq);

#ifdef __cplusplus
}
#endif
#endif
