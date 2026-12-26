#ifndef CAPTURE_OPTIONS_H
#define CAPTURE_OPTIONS_H

#include <stdatomic.h>

typedef enum {
    CAPTURE_BACKEND_AUTO,
    CAPTURE_BACKEND_RTLSDR,
    CAPTURE_BACKEND_SDRPLAY
} CaptureBackend;

typedef struct {
    int debug_mode;
    unsigned char bias_t;
    char antenna_port;
    CaptureBackend backend;
    char device_brand[32];
    char device_type[128];
    char device_serial[128];
    int gain_tenth_db;
    atomic_bool *cancel_requested;
} CaptureOptions;

#endif
