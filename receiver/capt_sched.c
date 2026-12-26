#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <stdatomic.h>

#include "capture_options.h"
#include "capture_rtlsdr.h"
#include "capture_sdrplay.h"
#include "iq_pipeline.h"
#include "message_store.h"

#define CAPTURE_RETRY_DELAY_SECONDS 60
#define SETTINGS_POLL_SECONDS 10

typedef struct {
    CaptureOptions options;
    atomic_bool cancel_requested;
} NetworkCaptureTask;

static pthread_mutex_t capture_status_mutex = PTHREAD_MUTEX_INITIALIZER;
static int network_capture_finished = 1;

void init_fir_filter1(void);
void init_fir2_wrapper(void);

void init_dsp(void)
{
    init_fir_filter1();
}

static int capture_preferred_backend(const CaptureOptions *options)
{
    if (options->backend == CAPTURE_BACKEND_RTLSDR) {
        return capture_rtlsdr(options);
    }
    return capture_sdrplay(options);
}

static void *capture_devices(void *context)
{
    const CaptureOptions *options = context;

    for (;;) {
        refresh_rtlsdr_devices();
        refresh_sdrplay_devices();

        if (options->backend == CAPTURE_BACKEND_AUTO) {
            CaptureOptions rtl_options = *options;
            rtl_options.backend = CAPTURE_BACKEND_RTLSDR;
            capture_rtlsdr(&rtl_options);
            capture_sdrplay(options);
        } else {
            capture_preferred_backend(options);
        }

        fprintf(stderr, "Retrying hardware detection in %d seconds\n",
                CAPTURE_RETRY_DELAY_SECONDS);
        sleep(CAPTURE_RETRY_DELAY_SECONDS);
    }
}

static int capture_task_finished(void)
{
    int finished;
    pthread_mutex_lock(&capture_status_mutex);
    finished = network_capture_finished;
    pthread_mutex_unlock(&capture_status_mutex);
    return finished;
}

static int receiver_settings_equal(const ReceiverSettings *left,
                                   const ReceiverSettings *right)
{
    return strcmp(left->brand, right->brand) == 0 &&
           strcmp(left->type, right->type) == 0 &&
           strcmp(left->serial, right->serial) == 0 &&
           left->port == right->port &&
           left->bias_t == right->bias_t &&
           left->gain_tenth_db == right->gain_tenth_db;
}

static int make_capture_options(const ReceiverSettings *settings, int debug_mode,
                               CaptureOptions *options)
{
    memset(options, 0, sizeof(*options));
    options->debug_mode = debug_mode;
    options->antenna_port = settings->port != '\0' ? settings->port : 'A';
    options->gain_tenth_db = settings->gain_tenth_db;
    snprintf(options->device_brand, sizeof(options->device_brand), "%s",
             settings->brand);
    snprintf(options->device_type, sizeof(options->device_type), "%s",
             settings->type);
    snprintf(options->device_serial, sizeof(options->device_serial), "%s",
             settings->serial);

    if (strcmp(settings->brand, "rtl-sdr") == 0) {
        options->backend = CAPTURE_BACKEND_RTLSDR;
        options->bias_t = (unsigned char)settings->bias_t;
        return 0;
    }
    if (strcmp(settings->brand, "SDRplay") == 0) {
        options->backend = CAPTURE_BACKEND_SDRPLAY;
        if (settings->port == 'B' &&
            (strcmp(settings->type, "rspdx") == 0 ||
             strcmp(settings->type, "rspdxr2") == 0 ||
             strcmp(settings->type, "rsp2") == 0)) {
            options->bias_t = (unsigned char)settings->bias_t;
        }
        return 0;
    }
    return -1;
}

static void *capture_configured_device(void *context)
{
    NetworkCaptureTask *task = context;

    init_dsp();
    init_fir2_wrapper();
    refresh_rtlsdr_devices();
    refresh_sdrplay_devices();
    if (!atomic_load(&task->cancel_requested)) {
        capture_preferred_backend(&task->options);
    }

    pthread_mutex_lock(&capture_status_mutex);
    network_capture_finished = 1;
    pthread_mutex_unlock(&capture_status_mutex);
    return NULL;
}

static int start_configured_capture(pthread_t *thread, NetworkCaptureTask *task,
                                    const CaptureOptions *options)
{
    task->options = *options;
    atomic_init(&task->cancel_requested, 0);
    task->options.cancel_requested = &task->cancel_requested;

    pthread_mutex_lock(&capture_status_mutex);
    network_capture_finished = 0;
    pthread_mutex_unlock(&capture_status_mutex);

    int error = pthread_create(thread, NULL, capture_configured_device, task);
    if (error != 0) {
        pthread_mutex_lock(&capture_status_mutex);
        network_capture_finished = 1;
        pthread_mutex_unlock(&capture_status_mutex);
        fprintf(stderr, "Unable to start configured capture: %s\n", strerror(error));
        return -1;
    }
    return 0;
}

static int stop_configured_capture(pthread_t thread, NetworkCaptureTask *task)
{
    if (!capture_task_finished()) {
        atomic_store(&task->cancel_requested, 1);
        if (task->options.backend == CAPTURE_BACKEND_RTLSDR) {
            stop_rtlsdr_capture();
        } else {
            iq_pipeline_stop();
        }
    }
    int error = pthread_join(thread, NULL);
    if (error != 0) {
        fprintf(stderr, "Unable to join configured capture thread: %s\n",
                strerror(error));
        return -1;
    }
    return 0;
}

static void monitor_receiver_settings(int debug_mode)
{
    ReceiverSettings previous_settings = {0};
    int have_previous_settings = 0;
    int capture_started = 0;
    pthread_t capture_thread;
    NetworkCaptureTask capture_task;

    for (;;) {
        ReceiverSettings current_settings;
        if (get_receiver_settings(&current_settings) != 0) {
            if (capture_started &&
                stop_configured_capture(capture_thread, &capture_task) == 0) {
                capture_started = 0;
            }
            sleep(SETTINGS_POLL_SECONDS);
            continue;
        }

        if (!have_previous_settings ||
            !receiver_settings_equal(&previous_settings, &current_settings)) {
            if (capture_started) {
                if (stop_configured_capture(capture_thread, &capture_task) != 0) {
                    sleep(SETTINGS_POLL_SECONDS);
                    continue;
                }
                capture_started = 0;
            }
            previous_settings = current_settings;
            have_previous_settings = 1;
        } else if (capture_started && capture_task_finished()) {
            int error = pthread_join(capture_thread, NULL);
            if (error != 0) {
                fprintf(stderr, "Unable to join completed capture thread: %s\n",
                        strerror(error));
                sleep(SETTINGS_POLL_SECONDS);
                continue;
            }
            capture_started = 0;
        }

        if (current_settings.brand[0] == '\0') {
            refresh_rtlsdr_devices();
            refresh_sdrplay_devices();
        } else if (!capture_started) {
            CaptureOptions configured_options;
            if (make_capture_options(&current_settings, debug_mode,
                                     &configured_options) == 0 &&
                start_configured_capture(&capture_thread, &capture_task,
                                         &configured_options) == 0) {
                capture_started = 1;
            }
        }
        sleep(SETTINGS_POLL_SECONDS);
    }
}

static int has_option(int argc, char *argv[], char option)
{
    for (int i = 1; i < argc; i++) {
        const char *argument = argv[i];
        if (argument[0] != '-' || argument[1] == '\0' ||
            argument[1] == '-') {
            continue;
        }
        for (const char *current = argument + 1; *current != '\0'; current++) {
            if (*current == option) {
                return 1;
            }
            if (*current == 'p') {
                if (current[1] == '\0' && i + 1 < argc) {
                    i++;
                }
                break;
            }
        }
    }
    return 0;
}

int main(int argc, char *argv[])
{
    CaptureOptions options = {0};
    pthread_t capture_thread;
    char c;
    int rtl_option_used = 0;
    int sdrplay_option_used = 0;
    int antenna_option_used = 0;
    int database_settings_mode = has_option(argc, argv, 'n');

    options.antenna_port = 'A';
    options.gain_tenth_db = 100;

    opterr = 0;
    while ((c = (char)getopt(argc, argv, "brsdp:n")) != (char)-1) {
        if (database_settings_mode) {
            if (c == 'd') {
                options.debug_mode = 1;
                printf("debug mode enabled; a WAV file of the first 15 minutes of I/Q samples will be produced\n");
            }
            continue;
        }

        switch (c) {
        case 'b':
            options.bias_t = 1;
            printf("set BiasT active\n");
            break;
        case 'r':
            rtl_option_used = 1;
            options.backend = CAPTURE_BACKEND_RTLSDR;
            break;
        case 's':
            sdrplay_option_used = 1;
            options.backend = CAPTURE_BACKEND_SDRPLAY;
            break;
        case 'd':
            options.debug_mode = 1;
            printf("debug mode enabled; a WAV file of the first 15 minutes of I/Q samples will be produced\n");
            break;
        case 'p':
            antenna_option_used = 1;
            if (strcmp(optarg, "A") == 0) {
                options.antenna_port = 'A';
            } else if (strcmp(optarg, "B") == 0) {
                options.antenna_port = 'B';
            } else if (strcmp(optarg, "C") == 0 || strcmp(optarg, "Z") == 0) {
                options.antenna_port = 'C';
            } else {
                fprintf(stderr, "invalid antenna port option\n");
                return 1;
            }
            printf("Antenna port selected: %c\n", options.antenna_port);
            break;
        case 'n':
            break;
        case '?':
            if (optopt == 'p') {
                fprintf(stderr, "Option -%c requires an argument.\n", optopt);
            } else if (isprint(optopt)) {
                fprintf(stderr, "Unknown option `-%c'.\n", optopt);
            } else {
                fprintf(stderr, "Unknown option character `\\x%x'.\n", optopt);
            }
            return 1;
        default:
            abort();
        }
    }

    if (!database_settings_mode && rtl_option_used && sdrplay_option_used) {
        fprintf(stderr, "Options -r and -s cannot be used together\n");
        return 1;
    }

    if (!database_settings_mode && rtl_option_used && antenna_option_used) {
        fprintf(stderr, "Option -p is only supported by the SDRplay backend\n");
        return 1;
    }
    if (!database_settings_mode && antenna_option_used &&
        options.backend == CAPTURE_BACKEND_AUTO) {
        options.backend = CAPTURE_BACKEND_SDRPLAY;
    }

    if (database_settings_mode) {
        printf("Using Rx1 settings from the database; polling every %d seconds\n",
               SETTINGS_POLL_SECONDS);
        monitor_receiver_settings(options.debug_mode);
        return 0;
    }

    init_dsp();
    init_fir2_wrapper();

    int thread_error = pthread_create(&capture_thread, NULL, capture_devices, &options);
    if (thread_error != 0) {
        fprintf(stderr, "Unable to start capture thread: %s\n",
                strerror(thread_error));
        return 1;
    }

    for (;;) {
        sleep(61);
    }

    return 0;
}
