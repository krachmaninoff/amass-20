#include "esp.h"

#include <math.h>

static float limit(float x, float lo, float hi)
{
    return x < lo ? lo : x > hi ? hi : x;
}

static float quiet(float x)
{
    return fabsf(x) < 1e-16f ? 0.0f : x;
}

/* Linear to 0.8, continuous slope into the rail at 1.2. */
static float preamp(float x)
{
    float a = fabsf(x);
    if (a <= 0.8f) return x;
    float d = a < 1.2f ? 1.2f - a : 0.0f;
    return copysignf(1.0f - 1.25f * d * d, x);
}

static float coefficient(float hz, float rate)
{
    float g = tanf(3.14159265f * hz / rate);
    return g / (1.0f + g);
}

static float lowpass(float x, float k, float *memory)
{
    float v = k * (x - *memory);
    float y = *memory + v;
    *memory = quiet(y + v);
    return y;
}

/* Fourth-order Butterworth before decimation, pitch branch only. */
static const float damping[2] = { 1.8477591f, 0.7653669f };

static float antialias(AmEsp *s, float x)
{
    float g = s->aa_g;
    for (unsigned i = 0; i < 2; ++i) {
        float mid = (s->aa_mid[i] + g * (x - s->aa_low[i])) * s->aa_k[i];
        x = s->aa_low[i] + g * mid;
        s->aa_mid[i] = quiet(2 * mid - s->aa_mid[i]);
        s->aa_low[i] = quiet(2 * x - s->aa_low[i]);
    }
    return x;
}

/* One lag per call against a fixed frame. Analysis rate is 7.2..12 kHz;
   160 samples + <=464 lag + <=133 new writes fit without overwriting it. */
enum { WINDOW = 160, MASK = 1023 };
static const float pitch_floor = 0.003f;

static float similarity(const AmEsp *s, unsigned lag)
{
    float energy = 0.0f, error = 0.0f;
    for (unsigned i = 0; i < WINDOW; ++i) {
        unsigned j = s->frame - i;
        float a = s->history[j & MASK];
        float b = s->history[(j - lag) & MASK];
        float d = a - b;
        energy += a * a + b * b;
        error += d * d;
    }
    if (energy < 2.0f * WINDOW * pitch_floor * pitch_floor) return 0.0f;
    return 1.0f - error / energy;
}

static void analyze(AmEsp *s)
{
    if (s->lag == 0) {
        /* Don't run the lag search for a silent or disconnected source. */
        if (!s->active) {
            s->pitch_hz = s->confidence = 0.0f;
            return;
        }
        s->frame = (s->head - 1) & MASK;
        s->center = 1.0f;
        s->period = s->score = s->runner_up = 0.0f;
        s->dipped = 0;
    }
    /* A wider lag step in the bass halves work there. Reset the left
       neighbour at the join so each parabola uses equal spacing. */
    if (s->lag == 66) s->left = s->near_join;
    unsigned step = s->lag >= 66 ? 2 : 1;
    s->lag += step;
    unsigned lag = s->lag;
    float right = s->period > 0.0f && lag > 65 ? 0.0f : similarity(s, lag);
    if (lag == 64) s->near_join = right;
    if (right < 0.0f) s->dipped = 1;
    if (s->dipped && s->center > s->left && s->center >= right) {
        /* Interpolate a positive peak after the first negative lobe. */
        float slope = 0.5f * (right - s->left);
        float curvature = (s->center - s->left) + (s->center - right);
        float offset = slope / curvature;
        float period = (lag - step) + step * offset;
        float score = s->center + 0.5f * slope * offset;
        /* Strong near-repeats before a long match can be an unrelated
           pair of notes. Demand a close repeat in that ambiguous case. */
        float required = period < 10.0f ? 0.92f : 0.96f;
        if (s->runner_up > 0.70f) required = 0.995f;
        if (score >= required) {
            if (s->period == 0.0f) {
                s->period = period;
                s->score = score;
            } else if (period <= 64.0f) {
                /* Refine short periods over multiple cycles to reduce the
                   fractional-sample bias, never retune to a subharmonic. */
                unsigned cycles = (unsigned)(period / s->period + 0.5f);
                if (fabsf(period - cycles * s->period) < 0.5f) {
                    s->period = period / cycles;
                    s->score = score;
                }
            }
        } else if (score > s->runner_up) s->runner_up = score;
    }
    s->left = s->center;
    s->center = right;
    if (lag >= s->last_lag) {
        float hz = s->period > 0.0f ? s->analysis_rate / s->period : 0.0f;
        s->pitch_hz = hz >= 26.0f && hz <= 2100.0f ? hz : 0.0f;
        s->confidence = s->pitch_hz ? limit(s->score, 0.0f, 1.0f) : 0.0f;
        s->lag = 0;
    }
}

void am_esp(AmEsp *s, float input, float rate, float gain,
            float lowcut_hz, float highcut_hz, float threshold)
{
    if (!(rate >= 16000.0f && rate <= 192000.0f)) {
        if (s->rate != 0.0f) *s = (AmEsp){0};
        return;
    }
    if (s->rate != rate) {
        if (s->rate != 0.0f) *s = (AmEsp){0};
        s->rate = rate;
        s->attack = 1.0f / (1.0f + 0.0015f * rate);
        s->release = 1.0f / (1.0f + 0.045f * rate);
        s->stride = (unsigned)(rate / 9600.0f + 0.5f);
        s->analysis_rate = rate / s->stride;
        s->last_lag = (unsigned)(s->analysis_rate / 26.0f) + 3;
        float g = s->aa_g = tanf(3.14159265f * 2000.0f / rate);
        for (unsigned i = 0; i < 2; ++i)
            s->aa_k[i] = 1.0f / (1.0f + g * (g + damping[i]));
    }
    lowcut_hz = isfinite(lowcut_hz) ? limit(lowcut_hz, 50, 2500) : 50;
    highcut_hz = isfinite(highcut_hz) ? limit(highcut_hz, 100, 5000) : 5000;
    if (lowcut_hz != s->lowcut) {
        s->lowcut = lowcut_hz;
        s->hp_coeff = coefficient(s->lowcut, rate);
    }
    if (highcut_hz != s->highcut) {
        s->highcut = highcut_hz;
        s->lp_coeff = coefficient(s->highcut, rate);
    }

    input = isfinite(input) ? limit(input, -1, 1) : 0;
    gain = isfinite(gain) ? limit(gain, 0, 32) : 0;
    threshold = isfinite(threshold) ? limit(threshold, 0.001f, 1) : 1;
    s->amp = quiet(preamp(input * gain));
    float level = fabsf(s->amp);
    if (level >= 0.95f) s->peak_left = (unsigned)(rate * 0.05f);
    else if (s->peak_left) --s->peak_left;
    s->peak = s->peak_left != 0;

    /* Follower and trigger branch before either cut. */
    float delta = 5.0f * level - s->env;
    /* Confirm another attack sample above threshold before closing the
       contact: a single spike can move the follower but must not latch it. */
    if (!s->gate && delta >= 0 && s->env >= 5.0f * threshold) s->gate = 1;
    s->env = quiet(s->env + delta * (delta > 0 ? s->attack : s->release));
    if (s->env < 3.75f * threshold) s->gate = 0;

    float hp = s->amp - lowpass(s->amp, s->hp_coeff, &s->hp_mem);
    s->band = quiet(limit(lowpass(hp, s->lp_coeff, &s->lp_mem), -1, 1));
    s->sum += antialias(s, s->band);
    if (++s->count == s->stride) {
        float sample = quiet(s->sum / s->stride);
        if (fabsf(sample) >= pitch_floor) s->active = WINDOW;
        else if (s->active) --s->active;
        s->history[s->head] = sample;
        s->head = (s->head + 1) & MASK;
        s->count = 0;
        s->sum = 0;
    }
    analyze(s);
}
