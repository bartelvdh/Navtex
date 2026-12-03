/*
 * Navtex receiver: RTL-SDR source.
 *
 * NAVTEX is at 490 and 518 kHz, far below what the tuner of an RTL-SDR
 * reaches, so one of these is needed:
 *   - direct sampling (Nooelec NESDR SMArt v5, RTL-SDR Blog V3 and similar):
 *     the antenna goes straight into the RTL2832 converter, on the Q branch
 *     (-D 2). The SMArt v5 covers 0.1 to 25 MHz this way, with no driver or
 *     hardware change;
 *   - a dongle with a built-in upconverter (RTL-SDR Blog V4): -D 0, the
 *     driver switches it in for frequencies below 28.8 MHz;
 *   - an external upconverter: -u <its local oscillator in Hz>.
 * The dongle is asked for 1 008 000 S/s centred on 504 kHz and the samples are
 * filtered and decimated by 4 here (rtl_decim.c), down to the 252 kS/s stream
 * the SDRplay source delivers after its hardware decimation.
 *
 * Three settings of the reception come from the original receiver, where
 * bartelvdh tested them with an RTL-SDR Blog V4 (bartelvdh/Navtex, MIT):
 *   - sampling at 4x and decimating in the program (commit 5957657: "rtl-sdr
 *     gives bad results with 252k sample rate");
 *   - a fixed tuner gain near 10 dB instead of the automatic one (3b3946b:
 *     "needed with Furuno antennas");
 *   - the IF filter of the tuner at 350 kHz (442b212).
 * The last two only apply with the tuner in the path (V4, external
 * upconverter): in direct sampling the antenna does not go through it.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 Manuel - EA7JRS (fork EA7JRS/Navtex). See COPYING.md.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <pthread.h>
#include "iq_source.h"
#include "rtl_decim.h"
#include "sdr_inuse.h"

#define RTL_TUNER_IF_BANDWIDTH 350000U   /* Hz */
#define RTL_DEFAULT_GAIN_TENTHS 100      /* 10 dB */

#ifdef HAVE_LIBRTLSDR
#include <rtl-sdr.h>

static rtlsdr_dev_t *dev = NULL;
static struct rtl_decim *decim = NULL;   /* NULL: the dongle already gives 252 kS/s */

static void rtl_callback(unsigned char *buf, uint32_t len, void *ctx)
{
    static short xi[4096 / RTL_DECIM_FACTOR + 1], xq[4096 / RTL_DECIM_FACTOR + 1];   /* only this thread */
    uint32_t pairs = len / 2, done = 0;

    (void) ctx;
    if (stop_requested) return;
    if (decim == NULL)
    {
        iq_push_u8(buf, len);
        return;
    }
    while (done < pairs)
    {
        uint32_t n = pairs - done > 4096 ? 4096 : pairs - done;
        size_t made = rtl_decim_feed(decim, buf + 2 * done, n, xi, xq);
        if (made > 0) iq_push_short(xi, xq, (unsigned int) made);
        done += n;
    }
}

static void *rtl_reader(void *arg)
{
    (void) arg;
    /* Blocks until rtlsdr_cancel_async() or until the dongle disappears */
    if (rtlsdr_read_async(dev, rtl_callback, NULL, 0, 16 * 16384) != 0 && !stop_requested)
        printf("rtlsdr: the sample stream ended with an error\n");
    if (!stop_requested)
        device_lost = 1;
    return NULL;
}

/* Nearest gain the tuner really has */
static int nearest_gain(int wanted_tenths)
{
    int gains[64];
    int n = rtlsdr_get_tuner_gains(dev, NULL);
    int i, best;

    if (n <= 0 || n > 64) return wanted_tenths;
    rtlsdr_get_tuner_gains(dev, gains);
    best = gains[0];
    for (i = 1; i < n; i++)
        if (abs(gains[i] - wanted_tenths) < abs(best - wanted_tenths)) best = gains[i];
    return best;
}

/* Direct sampling mode that suits the dongle, from its USB strings */
static int direct_sampling_for(const char *manufact, const char *product, const char **why)
{
    if (iq_opt.rtl_upconverter_hz > 0)
    {
        *why = "external upconverter";
        return 0;
    }
    if (strstr(product, "Blog V4") != NULL)
    {
        *why = "RTL-SDR Blog V4: built-in upconverter";
        return 0;
    }
    if (strstr(product, "SMArt v5") != NULL || (strstr(manufact, "Nooelec") != NULL && strstr(product, "v5") != NULL))
    {
        *why = "Nooelec NESDR SMArt v5: HF on the Q branch";
        return 2;
    }
    *why = "Q branch, the usual HF input; use -D to change it";
    return 2;
}

int rtlsdr_source_run(void)
{
    const char *why = "set with -D";
    int direct;
    pthread_t reader;
    char manufact[256] = "", product[256] = "", serial[256] = "";
    uint32_t count = rtlsdr_get_device_count();
    uint32_t freq = (uint32_t) (iq_centre_hz() + iq_opt.rtl_upconverter_hz);
    int failed = 1;
    int r;
    uint32_t rate = iq_opt.rtl_rate_x1 ? IQ_SAMPLE_RATE : RTL_DECIM_IN_RATE;

    if (count == 0)
    {
        printf("rtlsdr: no RTL-SDR device found\n");
        return 1;
    }
    if (iq_opt.rtl_serial != NULL)
    {
        int idx = rtlsdr_get_index_by_serial(iq_opt.rtl_serial);
        if (idx < 0)
        {
            printf("rtlsdr: no device with serial number '%s'\n", iq_opt.rtl_serial);
            return 1;
        }
        iq_opt.rtl_index = idx;
    }
    if (iq_opt.rtl_index < 0 || (uint32_t) iq_opt.rtl_index >= count)
    {
        printf("rtlsdr: there is no device %d (%u found)\n", iq_opt.rtl_index, count);
        return 1;
    }
    rtlsdr_get_device_usb_strings((uint32_t) iq_opt.rtl_index, manufact, product, serial);
    printf("rtlsdr: device %d: %s %s, serial %s\n", iq_opt.rtl_index, manufact, product, serial);

    if ((r = rtlsdr_open(&dev, (uint32_t) iq_opt.rtl_index)) < 0)
    {
        printf("rtlsdr: cannot open the device (error %d). Is another program using it, or the DVB kernel driver loaded?\n", r);
        return 1;
    }

    sdr_inuse_mark("Navtex", "rtlsdr", serial);

    direct = iq_opt.rtl_direct_sampling;
    if (direct < 0)
        direct = direct_sampling_for(manufact, product, &why);
    if (rtlsdr_set_direct_sampling(dev, direct) != 0)
    {
        printf("rtlsdr: cannot set direct sampling mode %d\n", direct);
        goto close_dev;
    }
    printf("rtlsdr: direct sampling %s (%s)\n", direct == 0 ? "off" : direct == 1 ? "on, I branch" : "on, Q branch", why);

    if (rtlsdr_set_sample_rate(dev, rate) != 0)
    {
        printf("rtlsdr: cannot set the sample rate to %u S/s\n", rate);
        goto close_dev;
    }
    if (direct == 0)
    {
#ifdef HAVE_RTLSDR_TUNER_BANDWIDTH
        if (rtlsdr_set_tuner_bandwidth(dev, RTL_TUNER_IF_BANDWIDTH) != 0)
            printf("rtlsdr: cannot set the IF filter of the tuner to %u Hz (continuing)\n", RTL_TUNER_IF_BANDWIDTH);
        else
            printf("rtlsdr: IF filter of the tuner %u Hz\n", RTL_TUNER_IF_BANDWIDTH);
#else
        printf("rtlsdr: this librtlsdr cannot set the IF filter of the tuner (continuing)\n");
#endif
    }
    if (iq_opt.rtl_ppm != 0 && rtlsdr_set_freq_correction(dev, iq_opt.rtl_ppm) < 0)
        printf("rtlsdr: cannot set the frequency correction (continuing)\n");
    if (rtlsdr_set_center_freq(dev, freq) != 0)
    {
        printf("rtlsdr: cannot tune to %u Hz. Below the tuner range a dongle needs direct sampling (-D 1 or -D 2) or an upconverter (-u)\n", freq);
        goto close_dev;
    }
    if (iq_opt.rtl_rate_x1)
        printf("rtlsdr: tuned to %u Hz, %d S/s\n", rtlsdr_get_center_freq(dev), (int) rtlsdr_get_sample_rate(dev));
    else
        printf("rtlsdr: tuned to %u Hz, %d S/s, decimated by %d to %d S/s\n", rtlsdr_get_center_freq(dev),
               (int) rtlsdr_get_sample_rate(dev), RTL_DECIM_FACTOR, IQ_SAMPLE_RATE);

    if (direct != 0)
    {
        /* No tuner in the path: the only level control is the AGC of the RTL2832 */
        rtlsdr_set_agc_mode(dev, 1);
    }
    else if (iq_opt.rtl_gain_tenths == -2)
    {
        rtlsdr_set_tuner_gain_mode(dev, 0);
        printf("rtlsdr: automatic tuner gain\n");
    }
    else
    {
        /* Not set: a fixed gain near 10 dB, as in the original receiver */
        int g = nearest_gain(iq_opt.rtl_gain_tenths >= 0 ? iq_opt.rtl_gain_tenths : RTL_DEFAULT_GAIN_TENTHS);
        rtlsdr_set_agc_mode(dev, 0);
        if (rtlsdr_set_tuner_gain_mode(dev, 1) != 0 || rtlsdr_set_tuner_gain(dev, g) != 0)
            printf("rtlsdr: cannot set the tuner gain (continuing)\n");
        else
            printf("rtlsdr: tuner gain %.1f dB%s\n", g / 10.0, iq_opt.rtl_gain_tenths >= 0 ? "" : " (the default; -g or the web page change it)");
    }

    if (iq_opt.bias_t)
    {
#ifdef HAVE_RTLSDR_BIAS_TEE
        if (rtlsdr_set_bias_tee(dev, 1) != 0)
            printf("rtlsdr: cannot switch the bias T on (continuing)\n");
#else
        printf("rtlsdr: this librtlsdr has no bias T control (continuing)\n");
#endif
    }

    rtlsdr_reset_buffer(dev);
    if (!iq_opt.rtl_rate_x1 && (decim = rtl_decim_new()) == NULL)
    {
        printf("out of memory\n");
        goto close_dev;
    }
    if (iq_ring_init() != 0)
    {
        printf("out of memory\n");
        goto close_dev;
    }
    if (pthread_create(&reader, NULL, rtl_reader, NULL) != 0)
    {
        printf("rtlsdr: cannot start the reader thread\n");
        iq_ring_free();
        goto close_dev;
    }

    consume_loop();
    failed = device_lost ? 1 : 0;
    if (stop_requested) printf("Stop requested - releasing the receiver\n");

    rtlsdr_cancel_async(dev);
    pthread_join(reader, NULL);
    iq_ring_free();
#ifdef HAVE_RTLSDR_BIAS_TEE
    if (iq_opt.bias_t) rtlsdr_set_bias_tee(dev, 0);
#endif

close_dev:
    sdr_inuse_clear();
    rtlsdr_close(dev);
    dev = NULL;
    rtl_decim_free(decim);
    decim = NULL;
    return failed;
}

#else  /* !HAVE_LIBRTLSDR */

int rtlsdr_source_run(void)
{
    printf("This build has no RTL-SDR support (librtlsdr-dev was not found when it was compiled)\n");
    return 1;
}

#endif
