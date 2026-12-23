#ifndef AMASS20_ESP_H
#define AMASS20_ESP_H

/* One audio-thread-owned instance per mono stream. Initialize/reset with {0}.
   Only the first two lines are outputs; do not persist the analysis state. */
typedef struct {
    float amp, band, pitch_hz, env, confidence;
    int gate, peak;

    float rate, lowcut, highcut, hp_coeff, lp_coeff, hp_mem, lp_mem;
    float attack, release, analysis_rate, sum;
    float aa_g, aa_k[2], aa_mid[2], aa_low[2];
    unsigned peak_left, stride, count, head, frame, lag, last_lag, active;
    float history[1024];
    float left, center, near_join, period, score, runner_up;
    int dipped;
} AmEsp;

/* One sample: input/amp/band +/-1, rate in Hz (16000..192000), linear gain
   0..32, low/high cut in Hz, threshold 0..1. env 0..5 virtual V, confidence
   0..1, pitch_hz = 0 if unvoiced. gate = 1 for closure, peak = 1 for warning. */
void am_esp(AmEsp *state, float input, float rate, float gain,
            float lowcut_hz, float highcut_hz, float threshold);

#endif
