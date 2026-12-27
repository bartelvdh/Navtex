#include <stdint.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <rtl-sdr.h>

#include "capture_options.h"
#include "iq_pipeline.h"
#include "message_store.h"

#define NAVTEX_CENTER_FREQUENCY 504000U
#define IQ_SAMPLE_RATE IQ_PIPELINE_BASE_SAMPLE_RATE
#define RTL_DECIMATION_FACTOR 4U
#define RTL_INPUT_SAMPLE_RATE IQ_PIPELINE_HIGH_SAMPLE_RATE
#define RTL_TUNER_IF_BANDWIDTH 350000U
#define CONVERSION_BUFFER_SAMPLES 2048
#define USB_STRING_SIZE 256

typedef struct {
    rtlsdr_dev_t *device;
    unsigned char pending_i;
    int has_pending_i;
    atomic_bool *cancel_requested;
} RtlSdrCallbackContext;

static pthread_mutex_t active_device_mutex = PTHREAD_MUTEX_INITIALIZER;
static rtlsdr_dev_t *active_device;

static int capture_cancelled(const CaptureOptions *options)
{
    return options->cancel_requested != NULL &&
           atomic_load(options->cancel_requested);
}

static int set_tuner_gain_near_target(rtlsdr_dev_t *device,
                                      int target_gain_tenth_db)
{
    int gain_count = rtlsdr_get_tuner_gains(device, NULL);
    int *gains;
    int selected_gain;

    if (gain_count <= 0) {
        fprintf(stderr, "Unable to query RTL-SDR tuner gains\n");
        return -1;
    }

    gains = malloc((size_t)gain_count * sizeof(*gains));
    if (gains == NULL) {
        perror("Unable to allocate RTL-SDR tuner gain list");
        return -1;
    }

    if (rtlsdr_get_tuner_gains(device, gains) != gain_count) {
        fprintf(stderr, "Unable to read RTL-SDR tuner gains\n");
        free(gains);
        return -1;
    }

    selected_gain = gains[0];
    for (int i = 1; i < gain_count; i++) {
        long current_distance = labs((long)gains[i] - target_gain_tenth_db);
        long selected_distance =
            labs((long)selected_gain - target_gain_tenth_db);
        if (current_distance < selected_distance) {
            selected_gain = gains[i];
        }
    }
    free(gains);

    if (rtlsdr_set_tuner_gain(device, selected_gain) != 0) {
        fprintf(stderr, "Unable to set RTL-SDR tuner gain to %.1f dB\n",
                selected_gain / 10.0);
        return -1;
    }

    fprintf(stderr, "RTL-SDR manual tuner gain set to %.1f dB "
                    "(nearest supported value to %.1f dB)\n",
            selected_gain / 10.0, target_gain_tenth_db / 10.0);
    return 0;
}

static int find_rtlsdr_blog_v4(uint32_t *device_index, int report_errors)
{
    uint32_t device_count = rtlsdr_get_device_count();

    for (uint32_t i = 0; i < device_count; i++) {
        char manufacturer[USB_STRING_SIZE] = {0};
        char product[USB_STRING_SIZE] = {0};
        char serial[USB_STRING_SIZE] = {0};

        if (rtlsdr_get_device_usb_strings(i, manufacturer, product, serial) != 0) {
            if (report_errors) {
                fprintf(stderr, "Unable to read USB identity for RTL-SDR device %u\n", i);
            }
            continue;
        }

        if (strcmp(manufacturer, "RTLSDRBlog") == 0 &&
            (strcmp(product, "Blog V4") == 0 ||
             strcmp(product, "Blog V4L") == 0)) {
            *device_index = i;
            return 0;
        }
    }

    if (report_errors) {
        fprintf(stderr, "No RTL-SDR Blog V4 or V4L device found\n");
    }
    return -1;
}

static int find_selected_rtlsdr(const CaptureOptions *options,
                                uint32_t *device_index)
{
    if (options->device_brand[0] == '\0') {
        return find_rtlsdr_blog_v4(device_index, 1);
    }

    uint32_t device_count = rtlsdr_get_device_count();
    for (uint32_t i = 0; i < device_count; i++) {
        char manufacturer[USB_STRING_SIZE] = {0};
        char product[USB_STRING_SIZE] = {0};
        char serial[USB_STRING_SIZE] = {0};
        const char *device_type;

        if (rtlsdr_get_device_usb_strings(i, manufacturer, product, serial) != 0) {
            fprintf(stderr, "Unable to read USB identity for RTL-SDR device %u\n", i);
            continue;
        }
        device_type = product[0] != '\0' ? product : manufacturer;
        if (strcmp(device_type, options->device_type) == 0 &&
            (options->device_serial[0] == '\0' ||
             strcmp(serial, options->device_serial) == 0)) {
            *device_index = i;
            return 0;
        }
    }

    fprintf(stderr, "Selected RTL-SDR device %s (%s) is not available\n",
            options->device_type, options->device_serial);
    return -1;
}

int refresh_rtlsdr_devices(void)
{
    uint32_t detected_count = rtlsdr_get_device_count();
    ReceiverDevice *devices = detected_count > 0
        ? calloc(detected_count, sizeof(*devices))
        : NULL;
    size_t device_count = 0;

    if (detected_count > 0 && devices == NULL) {
        fprintf(stderr, "Unable to allocate RTL-SDR device inventory\n");
        return -1;
    }

    for (uint32_t i = 0; i < detected_count; i++) {
        char manufacturer[USB_STRING_SIZE] = {0};
        char product[USB_STRING_SIZE] = {0};
        char serial[USB_STRING_SIZE] = {0};

        if (rtlsdr_get_device_usb_strings(i, manufacturer, product, serial) != 0) {
            fprintf(stderr, "Unable to read USB identity for RTL-SDR device %u\n", i);
            continue;
        }

        ReceiverDevice *device = &devices[device_count++];
        snprintf(device->brand, sizeof(device->brand), "%s", "rtl-sdr");
        snprintf(device->type, sizeof(device->type), "%s",
                 product[0] != '\0' ? product : manufacturer);
        snprintf(device->serial, sizeof(device->serial), "%s", serial);
    }

    int result = replace_devices_for_brand("rtl-sdr", devices, device_count);
    free(devices);
    return result;
}

static void rtl_sdr_callback(unsigned char *buffer, uint32_t length, void *context)
{
    RtlSdrCallbackContext *callback_context = context;
    short samples[CONVERSION_BUFFER_SAMPLES * 2];
    uint32_t output_count = 0;
    uint32_t offset = 0;

    if (callback_context->has_pending_i && length > 0) {
        samples[output_count * 2] =
            (short)(((int)callback_context->pending_i - 128) * 128);
        samples[output_count * 2 + 1] =
            (short)(((int)buffer[0] - 128) * 128);
        output_count++;
        callback_context->has_pending_i = 0;
        offset = 1;
    }

    while (offset + 1 < length) {
        samples[output_count * 2] =
            (short)(((int)buffer[offset] - 128) * 128);
        samples[output_count * 2 + 1] =
            (short)(((int)buffer[offset + 1] - 128) * 128);
        output_count++;
        offset += 2;

        if (output_count == CONVERSION_BUFFER_SAMPLES) {
            iq_pipeline_submit_interleaved(samples, output_count);
            output_count = 0;
        }
    }

    if (offset != length) {
        callback_context->pending_i = buffer[offset];
        callback_context->has_pending_i = 1;
    }

    if (output_count > 0) {
        iq_pipeline_submit_interleaved(samples, output_count);
    }
}

static void *read_rtlsdr_samples(void *context)
{
    RtlSdrCallbackContext *callback_context = context;
    int result = 0;

    if (callback_context->cancel_requested == NULL ||
        !atomic_load(callback_context->cancel_requested)) {
        result = rtlsdr_read_async(callback_context->device, rtl_sdr_callback,
                                   callback_context, 0, 0);
    }

    if (result != 0) {
        fprintf(stderr, "RTL-SDR asynchronous capture failed (error %d)\n", result);
    }
    iq_pipeline_stop();
    return NULL;
}

void stop_rtlsdr_capture(void)
{
    pthread_mutex_lock(&active_device_mutex);
    if (active_device != NULL && rtlsdr_cancel_async(active_device) != 0) {
        fprintf(stderr, "Unable to cancel RTL-SDR asynchronous capture\n");
    }
    pthread_mutex_unlock(&active_device_mutex);
    iq_pipeline_stop();
}

int capture_rtlsdr(const CaptureOptions *capture_options)
{
    uint32_t device_index;
    rtlsdr_dev_t *device = NULL;
    RtlSdrCallbackContext callback_context = {0};
    pthread_t reader_thread;
    int thread_error;
    int result;
    int pipeline_initialized = 0;
    int capture_started = 0;

    if (capture_cancelled(capture_options) ||
        find_selected_rtlsdr(capture_options, &device_index) != 0) {
        return 0;
    }

    result = rtlsdr_open(&device, device_index);
    if (result != 0) {
        fprintf(stderr, "Unable to open RTL-SDR Blog V4 (error %d)\n", result);
        return 0;
    }
    callback_context.device = device;
    callback_context.cancel_requested = capture_options->cancel_requested;
    pthread_mutex_lock(&active_device_mutex);
    active_device = device;
    pthread_mutex_unlock(&active_device_mutex);

    if (capture_cancelled(capture_options)) {
        goto cleanup;
    }

    if (rtlsdr_set_direct_sampling(device, 0) != 0) {
        fprintf(stderr, "Unable to disable RTL-SDR direct sampling mode\n");
        goto cleanup;
    }

    if (rtlsdr_set_bias_tee(device, capture_options->bias_t != 0) != 0) {
        fprintf(stderr, "Unable to %s RTL-SDR bias tee\n",
                capture_options->bias_t ? "enable" : "disable");
        goto cleanup;
    }
    if (capture_cancelled(capture_options)) {
        goto cleanup;
    }
    fprintf(stderr, "RTL-SDR bias tee %s\n",
            capture_options->bias_t ? "enabled" : "disabled");

    if (rtlsdr_set_sample_rate(device, RTL_INPUT_SAMPLE_RATE) != 0) {
        fprintf(stderr, "Unable to set RTL-SDR sample rate to %u Hz\n",
                RTL_INPUT_SAMPLE_RATE);
        goto cleanup;
    }

    if (rtlsdr_set_tuner_bandwidth(device, RTL_TUNER_IF_BANDWIDTH) != 0) {
        fprintf(stderr, "Unable to set RTL-SDR tuner IF bandwidth to %u Hz\n",
                RTL_TUNER_IF_BANDWIDTH);
        goto cleanup;
    }

    if (rtlsdr_set_center_freq(device, NAVTEX_CENTER_FREQUENCY) != 0) {
        fprintf(stderr, "Unable to tune RTL-SDR to %u Hz\n", NAVTEX_CENTER_FREQUENCY);
        goto cleanup;
    }
    fprintf(stderr, "RTL-SDR tuner IF bandwidth set to %u Hz\n",
            RTL_TUNER_IF_BANDWIDTH);

    fprintf(stderr, "RTL-SDR center frequency: %u Hz\n",
            rtlsdr_get_center_freq(device));

    if (rtlsdr_set_tuner_gain_mode(device, 1) != 0) {
        fprintf(stderr, "Unable to enable RTL-SDR manual tuner gain\n");
        goto cleanup;
    }
    if (rtlsdr_set_agc_mode(device, 0) != 0) {
        fprintf(stderr, "Unable to disable RTL-SDR digital AGC\n");
        goto cleanup;
    }
    if (set_tuner_gain_near_target(device,
                                   capture_options->gain_tenth_db) != 0) {
        goto cleanup;
    }

    if (capture_cancelled(capture_options)) {
        goto cleanup;
    }
    if (iq_pipeline_init((int)RTL_INPUT_SAMPLE_RATE) != 0) {
        goto cleanup;
    }
    pipeline_initialized = 1;

    if (rtlsdr_reset_buffer(device) != 0) {
        fprintf(stderr, "Unable to reset RTL-SDR sample buffer\n");
        goto cleanup;
    }

    if (capture_cancelled(capture_options)) {
        goto cleanup;
    }
    fprintf(stderr,
            "RTL-SDR Blog V4 tuned to %u Hz at %u samples/s, decimated by %u to %u samples/s\n",
            NAVTEX_CENTER_FREQUENCY, RTL_INPUT_SAMPLE_RATE,
            RTL_DECIMATION_FACTOR, IQ_SAMPLE_RATE);
    thread_error = pthread_create(&reader_thread, NULL, read_rtlsdr_samples,
                                  &callback_context);
    if (thread_error != 0) {
        fprintf(stderr, "Unable to start RTL-SDR reader thread: %s\n",
                strerror(thread_error));
        goto cleanup;
    }

    iq_pipeline_run(capture_options->debug_mode);
    thread_error = pthread_join(reader_thread, NULL);
    if (thread_error != 0) {
        fprintf(stderr, "Unable to join RTL-SDR reader thread: %s\n",
                strerror(thread_error));
    }
    capture_started = 1;

cleanup:
    if (pipeline_initialized) {
        iq_pipeline_destroy();
    }
    pthread_mutex_lock(&active_device_mutex);
    if (active_device == device) {
        active_device = NULL;
    }
    pthread_mutex_unlock(&active_device_mutex);
    if (rtlsdr_close(device) != 0) {
        fprintf(stderr, "Unable to close RTL-SDR device cleanly\n");
    }
    return capture_started;
}
