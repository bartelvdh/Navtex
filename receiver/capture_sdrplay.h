#ifndef CAPTURE_SDRPLAY_H
#define CAPTURE_SDRPLAY_H

#include "capture_options.h"

int capture_sdrplay(const CaptureOptions *options);
int refresh_sdrplay_devices(void);

#endif
