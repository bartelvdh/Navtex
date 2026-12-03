/*
 * Navtex receiver: low-pass filter and decimation by 4 for an RTL-SDR.
 *
 * The filter is a sinc with a Kaiser window, 32 coefficients, cut at 120 kHz:
 * it leaves the +-30 kHz around the centre untouched (the channels are at
 * +-14 kHz) and takes more than 60 dB off everything that would fold onto
 * them (from 222 kHz up). A sample of the dongle is taken as 2 * byte - 255
 * (-255 to 255) and the gain of the filter is 64: the same level the samples
 * had without the decimator (full scale of the dongle = half the 16 bits).
 *
 * The idea (4x sampling, then filter) is by bartelvdh: see rtl_decim.h.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 Manuel - EA7JRS (fork EA7JRS/Navtex). See COPYING.md.
 */
#include <math.h>
#include <stdlib.h>

#include "rtl_decim.h"

#define TAPS 32

struct rtl_decim {
    float h[TAPS];
    float hi[2 * TAPS], hq[2 * TAPS];   /* the last samples, written twice so a run of TAPS is always in one piece */
    int pos, phase;
};

static double bessel_i0(double x)
{
    double sum = 1.0, term = 1.0;
    int k;
    for (k = 1; k < 40; k++) { term *= (x / (2.0 * k)) * (x / (2.0 * k)); sum += term; }
    return sum;
}

struct rtl_decim *rtl_decim_new(void)
{
    struct rtl_decim *d = calloc(1, sizeof(*d));
    const double cut = 120000.0 / RTL_DECIM_IN_RATE, beta = 7.0;
    double sum = 0;
    int i;

    if (d == NULL) return NULL;
    for (i = 0; i < TAPS; i++)
    {
        double x = i - (TAPS - 1) / 2.0, r = 2.0 * x / (TAPS - 1);
        double s = sin(2.0 * M_PI * cut * x) / (M_PI * x);      /* TAPS is even: x is never 0 */
        double w = bessel_i0(beta * sqrt(1.0 - r * r)) / bessel_i0(beta);
        d->h[i] = (float) (s * w);
        sum += s * w;
    }
    for (i = 0; i < TAPS; i++) d->h[i] = (float) (d->h[i] * 64.0 / sum);
    return d;
}

void rtl_decim_free(struct rtl_decim *d) { free(d); }

static short clip16(float v)
{
    return (short) (v > 32767.f ? 32767 : v < -32768.f ? -32768 : lrintf(v));
}

size_t rtl_decim_feed(struct rtl_decim *d, const unsigned char *iq, size_t n_pairs, short *xi, short *xq)
{
    size_t i, made = 0;

    for (i = 0; i < n_pairs; i++)
    {
        float vi = (float) (iq[2 * i] * 2 - 255), vq = (float) (iq[2 * i + 1] * 2 - 255);
        d->hi[d->pos] = d->hi[d->pos + TAPS] = vi;
        d->hq[d->pos] = d->hq[d->pos + TAPS] = vq;
        if (++d->pos == TAPS) d->pos = 0;
        if (++d->phase == RTL_DECIM_FACTOR)
        {
            const float *pi = d->hi + d->pos, *pq = d->hq + d->pos;
            float si = 0, sq = 0;
            int k;
            d->phase = 0;
            for (k = 0; k < TAPS; k++) { si += d->h[k] * pi[k]; sq += d->h[k] * pq[k]; }
            xi[made] = clip16(si);
            xq[made] = clip16(sq);
            made++;
        }
    }
    return made;
}
