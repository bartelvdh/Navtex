#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "iq_pipeline.h"
#include "fir0cpp.h"
#include "wav.h"

void sample_in_1(const short *interleaved_samples, unsigned int frame_count);

#define PIPELINE_BUFFER_SECONDS 8
#define DEBUG_RECORD_SECONDS 900

static pthread_mutex_t buffer_mutex = PTHREAD_MUTEX_INITIALIZER;
static short *sample_buffer;
static unsigned int buffer_size;
static unsigned int in_idx;
static unsigned int out_idx;
static int sample_rate;
static int stop_requested;

static void generate_random_filename(char *filename)
{
    const char charset[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    strcpy(filename, "NT");
    for (int i = 2; i < 10; i++) {
        int key = rand() % (sizeof(charset) - 1);
        filename[i] = charset[key];
    }
    filename[10] = '\0';
    strcat(filename, ".wav");
}

int iq_pipeline_init(int configured_sample_rate)
{
    srand((unsigned int)time(NULL));

    if (configured_sample_rate != IQ_PIPELINE_BASE_SAMPLE_RATE &&
        configured_sample_rate != IQ_PIPELINE_HIGH_SAMPLE_RATE) {
        fprintf(stderr, "Invalid I/Q sample rate: %d\n", configured_sample_rate);
        return -1;
    }

    buffer_size = (unsigned int)configured_sample_rate * 2 * PIPELINE_BUFFER_SECONDS;
    sample_buffer = malloc((size_t)buffer_size * sizeof(*sample_buffer));
    if (sample_buffer == NULL) {
        perror("Unable to allocate I/Q sample buffer");
        buffer_size = 0;
        return -1;
    }

    sample_rate = configured_sample_rate;
    init_fir_filter0();
    in_idx = 1;
    out_idx = 1;
    stop_requested = 0;
    return 0;
}

void iq_pipeline_submit(const short *xi, const short *xq, unsigned int num_samples)
{
    unsigned int next_idx;
    unsigned int offset = 0;

    if (sample_buffer == NULL || buffer_size == 0 || xi == NULL || xq == NULL ||
        num_samples == 0) {
        return;
    }

    pthread_mutex_lock(&buffer_mutex);
    next_idx = in_idx + 1;
    if (next_idx == buffer_size) {
        next_idx = 0;
    }

    while (offset < num_samples) {
        unsigned int available_frames = (buffer_size - next_idx) / 2;
        unsigned int frames_to_copy = num_samples - offset;
        if (frames_to_copy > available_frames) {
            frames_to_copy = available_frames;
        }

        for (unsigned int i = 0; i < frames_to_copy; i++) {
            sample_buffer[next_idx + i * 2] = xi[offset + i];
            sample_buffer[next_idx + i * 2 + 1] = xq[offset + i];
        }

        offset += frames_to_copy;
        next_idx += frames_to_copy * 2;
        if (next_idx == buffer_size) {
            next_idx = 0;
        }
    }

    in_idx = next_idx == 0 ? buffer_size - 1 : next_idx - 1;
    pthread_mutex_unlock(&buffer_mutex);
}

void iq_pipeline_submit_interleaved(const short *samples, unsigned int num_samples)
{
    unsigned int next_idx;
    unsigned int offset = 0;

    if (sample_buffer == NULL || buffer_size == 0 || samples == NULL ||
        num_samples == 0) {
        return;
    }

    pthread_mutex_lock(&buffer_mutex);
    next_idx = in_idx + 1;
    if (next_idx == buffer_size) {
        next_idx = 0;
    }

    while (offset < num_samples) {
        unsigned int available_frames = (buffer_size - next_idx) / 2;
        unsigned int frames_to_copy = num_samples - offset;
        if (frames_to_copy > available_frames) {
            frames_to_copy = available_frames;
        }

        memcpy(&sample_buffer[next_idx], &samples[offset * 2],
               (size_t)frames_to_copy * 2 * sizeof(*sample_buffer));

        offset += frames_to_copy;
        next_idx += frames_to_copy * 2;
        if (next_idx == buffer_size) {
            next_idx = 0;
        }
    }

    in_idx = next_idx == 0 ? buffer_size - 1 : next_idx - 1;
    pthread_mutex_unlock(&buffer_mutex);
}

void iq_pipeline_run(int debug_mode)
{
    unsigned int debug_frames_remaining = (unsigned int)sample_rate * DEBUG_RECORD_SECONDS;
    WavFile *wav_file = NULL;

    if (debug_mode) {
        char filename[80];
        generate_random_filename(filename);
        wav_file = wav_open(filename, WAV_OPEN_WRITE);
        if (wav_file == NULL) {
            fprintf(stderr, "Unable to open debug WAV file %s\n", filename);
        } else {
            wav_set_format(wav_file, WAV_FORMAT_PCM);
            wav_set_num_channels(wav_file, 2);
            wav_set_sample_rate(wav_file, (WavU32)sample_rate);
            wav_set_sample_size(wav_file, sizeof(short));
            fprintf(stderr, "Recording the first %d minutes of I/Q samples to %s\n",
                    DEBUG_RECORD_SECONDS / 60, filename);
        }
    }

    for (;;) {
        unsigned int current_in_idx;
        int should_stop;

        usleep(50000);
        pthread_mutex_lock(&buffer_mutex);
        current_in_idx = in_idx;
        should_stop = stop_requested;
        pthread_mutex_unlock(&buffer_mutex);

        while (out_idx != current_in_idx) {
            unsigned int from = (out_idx + 1) % buffer_size;
            unsigned int to = current_in_idx;
            unsigned int sample_count;
            unsigned int frame_count;
            unsigned int frames_to_write;

            if (from > to) {
                to = buffer_size - 1;
            }
            sample_count = to - from + 1;
            frame_count = sample_count / 2;

            if (sample_rate == IQ_PIPELINE_HIGH_SAMPLE_RATE) {
                sample_in_0(&sample_buffer[from], frame_count);
            } else {
                sample_in_1(&sample_buffer[from], frame_count);
            }

            frames_to_write = frame_count;
            if (wav_file != NULL && frames_to_write > debug_frames_remaining) {
                frames_to_write = debug_frames_remaining;
            }
            if (wav_file != NULL && frames_to_write > 0) {
                size_t written = wav_write(wav_file, &sample_buffer[from], frames_to_write);
                if (written != frames_to_write) {
                    fprintf(stderr, "Incomplete write to debug WAV file\n");
                    wav_close(wav_file);
                    wav_file = NULL;
                } else {
                    debug_frames_remaining -= frames_to_write;
                    if (debug_frames_remaining == 0) {
                        wav_close(wav_file);
                        wav_file = NULL;
                    }
                }
            }

            out_idx = to;
        }

        if (should_stop) {
            break;
        }
    }

    if (wav_file != NULL) {
        wav_close(wav_file);
    }
}

void iq_pipeline_stop(void)
{
    pthread_mutex_lock(&buffer_mutex);
    stop_requested = 1;
    pthread_mutex_unlock(&buffer_mutex);
}

void iq_pipeline_destroy(void)
{
    free(sample_buffer);
    sample_buffer = NULL;
    buffer_size = 0;
    sample_rate = 0;
}
