#ifndef CAPTURE_RTLSDR_H
#define CAPTURE_RTLSDR_H

#include "capture_options.h"

int capture_rtlsdr(const CaptureOptions *options);
int refresh_rtlsdr_devices(void);
void stop_rtlsdr_capture(void);

#endif
