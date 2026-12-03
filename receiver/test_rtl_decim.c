/*
 * make check: the decimator of the RTL-SDR source. Tones of known frequency
 * go in at 1 008 000 S/s; what comes out at 252 000 S/s is measured.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 Manuel - EA7JRS (fork EA7JRS/Navtex). See COPYING.md.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "rtl_decim.h"

static int checks = 0, failures = 0;
#define CHECK(c, what) do { checks++; if (!(c)) { failures++; printf("FAIL: %s (line %d)\n", what, __LINE__); } } while (0)

#define N_IN 40320           /* 40 ms */
#define SKIP 64              /* outputs left out while the filter fills */

/* A complex tone of the given amplitude (1 = full scale) through the decimator.
   Returns the RMS level out, in dB relative to full scale of 16 bits; *hz gets
   the frequency it comes out at, from the mean phase step. In pieces of
   `piece` pairs, to see that the state survives between calls. */
static double tone(double f, double amp, size_t piece, double *hz, size_t *count)
{
    static unsigned char in[2 * N_IN];
    static short xi[N_IN / 4 + 8], xq[N_IN / 4 + 8];
    struct rtl_decim *d = rtl_decim_new();
    size_t i, made = 0, done = 0;
    double power = 0, re = 0, im = 0;

    for (i = 0; i < N_IN; i++)
    {
        double ph = 2.0 * M_PI * f * (double) i / RTL_DECIM_IN_RATE;
        in[2 * i]     = (unsigned char) lrint(127.5 + 127.5 * amp * cos(ph));
        in[2 * i + 1] = (unsigned char) lrint(127.5 + 127.5 * amp * sin(ph));
    }
    while (done < N_IN)
    {
        size_t n = N_IN - done < piece ? N_IN - done : piece;
        made += rtl_decim_feed(d, in + 2 * done, n, xi + made, xq + made);
        done += n;
    }
    rtl_decim_free(d);
    if (count) *count = made;
    for (i = SKIP; i < made; i++)
    {
        power += (double) xi[i] * xi[i] + (double) xq[i] * xq[i];
        if (i > SKIP)
        {   /* this sample times the conjugate of the one before */
            re += (double) xi[i] * xi[i - 1] + (double) xq[i] * xq[i - 1];
            im += (double) xq[i] * xi[i - 1] - (double) xi[i] * xq[i - 1];
        }
    }
    if (hz) *hz = atan2(im, re) / (2.0 * M_PI) * 252000.0;
    power /= (double) (made - SKIP);
    return power > 0 ? 10.0 * log10(power / (32767.0 * 32767.0)) : -200.0;
}

int main(void)
{
    double hz, ref, db;
    size_t count;

    /* one sample out of every four, whatever the size of the pieces */
    tone(14000, 0.5, N_IN, &hz, &count);
    CHECK(count == N_IN / 4, "40320 pairs in, 10080 out");
    tone(14000, 0.5, 1001, &hz, &count);
    CHECK(count == N_IN / 4, "the same in pieces of 1001 pairs");

    /* the two channels pass untouched, at their frequency */
    ref = tone(1000, 0.5, 4096, &hz, NULL);
    CHECK(fabs(ref - (-12.1)) < 0.3, "half scale in comes out at -12 dBFS: the level the samples had without the decimator");
    db = tone(14000, 0.5, 4096, &hz, NULL);
    CHECK(fabs(db - ref) < 0.1 && fabs(hz - 14000) < 5, "+14 kHz (518 kHz) passes flat, at +14 kHz");
    db = tone(-14000, 0.5, 4096, &hz, NULL);
    CHECK(fabs(db - ref) < 0.1 && fabs(hz + 14000) < 5, "-14 kHz (490 kHz) passes flat, at -14 kHz");
    db = tone(30000, 0.5, 4096, &hz, NULL);
    CHECK(fabs(db - ref) < 0.2, "flat to 30 kHz");
    db = tone(14000, 0.5, 777, &hz, NULL);
    CHECK(fabs(db - ref) < 0.1 && fabs(hz - 14000) < 5, "the same in pieces of 777 pairs");

    /* what would fold onto the channels is taken off: 252 kHz +- 14 kHz and its multiples.
       With 8 bit samples the rounding alone leaves about -58 dB, so 50 dB is asked for. */
    ref = tone(1000, 1.0, 4096, &hz, NULL);
    db = tone(252000 + 14000, 1.0, 4096, &hz, NULL);
    CHECK(db < ref - 50, "266 kHz (would land on +14 kHz) at least 50 dB down");
    db = tone(252000 - 14000, 1.0, 4096, &hz, NULL);
    CHECK(db < ref - 50, "238 kHz (would land on -14 kHz) at least 50 dB down");
    db = tone(-252000 + 14000, 1.0, 4096, &hz, NULL);
    CHECK(db < ref - 50, "-238 kHz at least 50 dB down");
    db = tone(504000 - 14000, 1.0, 4096, &hz, NULL);
    CHECK(db < ref - 50, "490 kHz off centre at least 50 dB down");
    db = tone(222000, 1.0, 4096, &hz, NULL);
    CHECK(db < ref - 50, "222 kHz (would land on -30 kHz) at least 50 dB down");

    /* full scale does not overflow */
    db = tone(14000, 1.0, 4096, &hz, NULL);
    CHECK(fabs(db - (-6.1)) < 0.3 && fabs(hz - 14000) < 5, "full scale in: -6 dBFS out, no wrap");

    printf("rtl_decim: %d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
