#include "filter.h"

#include <math.h>

static float bound(float x, float limit)
{
    if (!isfinite(x) || fabsf(x) < 1e-20f) return 0.0f;
    if (x > limit) return limit;
    if (x < -limit) return -limit;
    return x;
}

/* Nontrivial phase of a symmetric 23-tap half-band FIR, normalized for DC.
 * The complementary phase is just a delay. See FILTERS.md for design. */
static float midpoint(const float v[12])
{
    return 0.631373528f * (v[5] + v[6]) - 0.189296762f * (v[4] + v[7])
         + 0.091211843f * (v[3] + v[8]) - 0.045884626f * (v[2] + v[9])
         + 0.021227431f * (v[1] + v[10]) - 0.008631413f * (v[0] + v[11]);
}

/* A narrower stop-band transition on the way down catches harmonics just
 * beyond host Nyquist. Pair symmetric samples within each phase. */
static float decimate(const float a[18], const float b[17])
{
    return 0.461144884f * b[8]
         + 0.314802469f * (a[8] + a[9]) + 0.038937571f * (b[7] + b[9])
         - 0.093654038f * (a[7] + a[10]) - 0.035058722f * (b[6] + b[10])
         + 0.044265883f * (a[6] + a[11]) + 0.029331742f * (b[5] + b[11])
         - 0.021352956f * (a[5] + a[12]) - 0.022663783f * (b[4] + b[12])
         + 0.008923232f * (a[4] + a[13]) + 0.016013538f * (b[3] + b[13])
         - 0.002354170f * (a[3] + a[14]) - 0.010183097f * (b[2] + b[14])
         - 0.000566283f * (a[2] + a[15]) + 0.005610617f * (b[1] + b[15])
         + 0.001538433f * (a[1] + a[16]) - 0.003286198f * (b[0] + b[16])
         - 0.000876681f * (a[0] + a[17]);
}

/* u and y are the two RC nodes. The capacitor voltages are u-feedback
 * and y-hp. The loaded variant draws another r*(u-y) from node one.
 * Solve both nodes and the nonlinear return at the current sub-sample. */
static float step(AmFilter *s, float x, float g, float k, int hp, int buffered,float drive)
{
    /* Bend the mixer and interstage signals separately at 2x. The rational
       knee has unit small-signal slope and a flat tangent at either rail.
       Raising HP peak therefore changes the LP's input distortion. */
    if (drive>0) {
        float push=drive*(buffered?1.4f:2.f)*(hp?1.f:.8f);
        float u=x*(1+push);
        float square=fminf(u*u,9.f);
        float clipped=fminf(3.f,fmaxf(-3.f,u))*(27+square)/(27+9*square);
        x+=drive*(clipped-x);
    }
    float r = buffered ? 0.0f : 1.0f/3.0f;
    float l = hp ? 0.0f : x;
    float h = hp ? x : 0.0f;
    float m = 1.0f + g * (1.0f + r);
    float d = m + g * (1.0f + g);
    float n = m * (s->b + h) + g * (s->a + g*l);

    /* d*y = n + g*k*z, z = y/(1 + alpha*|y|). Solve for z with the
     * conjugate quadratic root, also well-defined for k=0. In the buffered
     * circuit the peak gain drives the saturator, not the output. */
    float alpha = buffered ? k * 0.0625f : 0.16f;
    /* z has the sign of n, so unequal knees still have one closed-form
       solution. The loaded forward path bends even with PEAK at zero. */
    float imbalance=drive*(buffered?.08f:.32f);
    alpha*=n<0?1-imbalance:1+imbalance;
    float w = alpha * fabsf(n);
    float q = d - g*k + w;
    float z = 2.0f*n / (q + sqrtf(q*q + 4.0f*g*k*w));
    float feedback = k*z;
    float y = (n + g*feedback) / d;
    float u = (s->a + feedback + g*(l + r*y)) / m;
    float delta = u - y;
    s->a = bound(s->a + 2.0f*g*(l - u - r*delta), 16.0f);
    s->b = bound(s->b + 2.0f*g*delta, 16.0f);
    /* Separate overload guard before decimation; unity below the knee. */
    float out = buffered ? y : z;
    float excess = fabsf(out) - 1.25f;
    if (excess > 0.0f)
        out = copysignf(1.25f + 0.75f*excess/(0.75f + excess), out);
    return bound(out, 2.0f);
}

float am_filter_driven(AmFilter *state, float x, float cutoff_hz, float peak_0_to_1,
                       float sample_rate, int highpass, int variant,float drive)
{
    drive=drive>0?(drive<1?drive:1):0;
    if (!(sample_rate >= 8000.0f && sample_rate <= 384000.0f)) {
        *state = (AmFilter){0};
        return 0.0f;
    }
    float fc = fminf(fmaxf(cutoff_hz, 10.0f), 0.4f*sample_rate);
    float peak = fminf(fmaxf(peak_0_to_1, 0.0f), 1.0f);
    float g = tanf(1.570796327f * fc / sample_rate);
    int buffered = variant == 1;
    float loss = buffered ? 2.0f : 7.0f/3.0f;
    float k = loss * (1.06f * peak);
    /* Service §7-4: compensate nonlinear frequency pull at full PEAK.
       Trim the prewarped integrator only above the oscillation threshold.
       Measured 499.7917 / 499.8470 Hz for a nominal 500 Hz; see CALIBRATION.md. */
    if (k>loss) {
        float excess=(1.06f*peak-1.f)*(1.f/.06f);
        g*=1.f+(buffered?.0003061f:.0004168f)*excess*excess;
    }
    /* Give the unstable equilibrium a deterministic perturbation, including
     * when PEAK rises after a long digital silence. No oscillator source. */
    if (k > loss && fabsf(state->a) + fabsf(state->b) < 1e-10f)
        state->a = 1e-5f;

    for (int i = 11; i > 0; --i) state->input[i] = state->input[i-1];
    for (int i = 17; i > 0; --i) state->odd[i] = state->odd[i-1];
    for (int i = 16; i > 0; --i) state->even[i] = state->even[i-1];
    state->input[0] = bound(x, 4.0f);
    state->even[0] = step(state, midpoint(state->input), g, k, highpass, buffered,drive);
    state->odd[0] = step(state, state->input[5], g, k, highpass, buffered,drive);
    return bound(decimate(state->odd, state->even), 2.0f);
}

float am_filter(AmFilter *s,float x,float fc,float peak,float rate,int hp,int model)
{
    return am_filter_driven(s,x,fc,peak,rate,hp,model,0);
}
