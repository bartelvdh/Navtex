#include <limits.h>
#include <stddef.h>

#if defined(__aarch64__)
#include <arm_neon.h>
#endif

#include "fir0cpp.h"
#include "fir1cpp.h"

#define DECIMATION_FACTOR_0 4U
#define FILTER_SIZE_0 15U
#define OUTPUT_BUFFER_FRAMES 1024U

/*
static const double filter_h_0[FILTER_SIZE_0] = {
    -0.000928753083968424,
    -0.003963405116660199,
    -0.001026352883960977,
    0.012645424460821819,
    0.018172064610594858,
    -0.011391012464726999,
    -0.056423892839638744,
    -0.037394461516342188,
    0.100277568318859991,
    0.289981592769995189,
    0.380102455490051450,
    0.289981592769995189,
    0.100277568318859991,
    -0.037394461516342188,
    -0.056423892839638799,
    -0.011391012464726999,
    0.018172064610594854,
    0.012645424460821819,
    -0.001026352883960977,
    -0.003963405116660202,
    -0.000928753083968424
};
*/

/*
fiiir.com. 
sample rate 1008000
cutoff 126000
transition bw 189000
window Kaiser
attenuation 50


*/
static const double filter_h_0[FILTER_SIZE_0] = {
-0.004663069785540775,
-0.014322527489454484,
-0.019006613084036034,
0.0,
0.055985177238900299,
0.139836495876145855,
0.217523072846168564,
0.249294928795633169,
0.217523072846168564,
0.139836495876145855,
0.055985177238900299,
0.0,
-0.019006613084036034,
-0.014322527489454484,
-0.004663069785540775
};

static double history_i_0[FILTER_SIZE_0 * 2];
static double history_q_0[FILTER_SIZE_0 * 2];
static unsigned int history_index_0;
static unsigned int decimation_phase_0;

static short clamp_sample(double sample)
{
    if (sample > SHRT_MAX) {
        return SHRT_MAX;
    }
    if (sample < SHRT_MIN) {
        return SHRT_MIN;
    }
    return (short)sample;
}

void init_fir_filter0(void)
{
    for (unsigned int i = 0; i < FILTER_SIZE_0 * 2; i++) {
        history_i_0[i] = 0.0;
        history_q_0[i] = 0.0;
    }
    history_index_0 = 0;
    decimation_phase_0 = 0;
}

static void filter_current_sample(double *filtered_i, double *filtered_q)
{
    const double *window_i = &history_i_0[history_index_0];
    const double *window_q = &history_q_0[history_index_0];

#if defined(__aarch64__)
    float64x2_t accumulator_i = vdupq_n_f64(0.0);
    float64x2_t accumulator_q = vdupq_n_f64(0.0);
    float64x2_t left_i = vld1q_f64(&window_i[0]);
    float64x2_t left_q = vld1q_f64(&window_q[0]);
    float64x2_t right_i = vld1q_f64(&window_i[13]);
    float64x2_t right_q = vld1q_f64(&window_q[13]);
    float64x2_t mirrored_i = vextq_f64(right_i, right_i, 1);
    float64x2_t mirrored_q = vextq_f64(right_q, right_q, 1);
    float64x2_t coefficients = vld1q_f64(&filter_h_0[0]);

    accumulator_i = vfmaq_f64(accumulator_i,
                              vaddq_f64(left_i, mirrored_i), coefficients);
    accumulator_q = vfmaq_f64(accumulator_q,
                              vaddq_f64(left_q, mirrored_q), coefficients);

    left_i = vld1q_f64(&window_i[4]);
    left_q = vld1q_f64(&window_q[4]);
    right_i = vld1q_f64(&window_i[9]);
    right_q = vld1q_f64(&window_q[9]);
    mirrored_i = vextq_f64(right_i, right_i, 1);
    mirrored_q = vextq_f64(right_q, right_q, 1);
    coefficients = vld1q_f64(&filter_h_0[4]);

    accumulator_i = vfmaq_f64(accumulator_i,
                              vaddq_f64(left_i, mirrored_i), coefficients);
    accumulator_q = vfmaq_f64(accumulator_q,
                              vaddq_f64(left_q, mirrored_q), coefficients);

    *filtered_i = vaddvq_f64(accumulator_i);
    *filtered_q = vaddvq_f64(accumulator_q);
#else
    *filtered_i = filter_h_0[0] * (window_i[0] + window_i[14]) +
                  filter_h_0[1] * (window_i[1] + window_i[13]) +
                  filter_h_0[2] * (window_i[2] + window_i[12]) +
                  filter_h_0[4] * (window_i[4] + window_i[10]) +
                  filter_h_0[5] * (window_i[5] + window_i[9]);
    *filtered_q = filter_h_0[0] * (window_q[0] + window_q[14]) +
                  filter_h_0[1] * (window_q[1] + window_q[13]) +
                  filter_h_0[2] * (window_q[2] + window_q[12]) +
                  filter_h_0[4] * (window_q[4] + window_q[10]) +
                  filter_h_0[5] * (window_q[5] + window_q[9]);
#endif

    *filtered_i += filter_h_0[6] * (window_i[6] + window_i[8]) +
                   filter_h_0[7] * window_i[7];
    *filtered_q += filter_h_0[6] * (window_q[6] + window_q[8]) +
                   filter_h_0[7] * window_q[7];
}

void sample_in_0(const short *interleaved_samples, unsigned int frame_count)
{
    short output_samples[OUTPUT_BUFFER_FRAMES * 2];
    unsigned int output_frames = 0;

    if (interleaved_samples == NULL) {
        return;
    }

    for (unsigned int frame = 0; frame < frame_count; frame++) {
        double filtered_i = 0.0;
        double filtered_q = 0.0;
        double sample_i = interleaved_samples[frame * 2];
        double sample_q = interleaved_samples[frame * 2 + 1];

        history_i_0[history_index_0] = sample_i;
        history_i_0[history_index_0 + FILTER_SIZE_0] = sample_i;
        history_q_0[history_index_0] = sample_q;
        history_q_0[history_index_0 + FILTER_SIZE_0] = sample_q;
        history_index_0++;
        if (history_index_0 == FILTER_SIZE_0) {
            history_index_0 = 0;
        }

        decimation_phase_0++;
        if (decimation_phase_0 != DECIMATION_FACTOR_0) {
            continue;
        }
        decimation_phase_0 = 0;

        filter_current_sample(&filtered_i, &filtered_q);

        output_samples[output_frames * 2] = clamp_sample(filtered_i);
        output_samples[output_frames * 2 + 1] = clamp_sample(filtered_q);
        output_frames++;
        if (output_frames == OUTPUT_BUFFER_FRAMES) {
            sample_in_1(output_samples, output_frames);
            output_frames = 0;
        }
    }

    if (output_frames > 0) {
        sample_in_1(output_samples, output_frames);
    }
}
