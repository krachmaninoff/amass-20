#include "filter.h"

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) do { if (!(c)) { \
    fprintf(stderr, "filter.c:%d: %s\n", __LINE__, #c); exit(1); \
} } while (0)

static const double tau = 6.283185307179586;
static const float rate = 24000000.0f / 544.0f;

static float sample(AmFilter *s, float x, float fc, float peak, float fs, int hp, int v)
{
    float y = am_filter(s, x, fc, peak, fs, hp, v);
    CHECK(isfinite(y) && fabsf(y) <= 2.0f);
    CHECK(isfinite(s->a) && fabsf(s->a) <= 16.0f);
    CHECK(isfinite(s->b) && fabsf(s->b) <= 16.0f);
    return y;
}

typedef struct { double gain, thd, fold3, residual; } Tone;

/* Coherent projection after one full warmup window. The third bin may be
 * above Nyquist, in which case this measures its folded component. */
static Tone tone(int v, int hp, float fc, float peak, float drive, int bin)
{
    enum { N = 8192 };
    AmFilter s = {0};
    double re[9] = {0}, im[9] = {0}, energy = 0;
    for (int i = -N; i < N; ++i) {
        double phase = tau * bin * i / N;
        float y = sample(&s, drive*sin(phase), fc, peak, rate, hp, v);
        if (i < 0) continue;
        energy += (double)y*y;
        for (int h = 1; h <= 8 && (h <= 3 || 2*h*bin < N); ++h) {
            re[h] += y*cos(h*phase);
            im[h] += y*sin(h*phase);
        }
    }
    double fundamental = hypot(re[1], im[1]);
    CHECK(fundamental > 0);
    double harmonics = 0;
    for (int h = 2; h <= 8 && 2*h*bin < N; ++h)
        harmonics += re[h]*re[h] + im[h]*im[h];
    double rest = N*energy/2 - fundamental*fundamental - harmonics;
    return (Tone){20*log10(2*fundamental/(N*drive)), 100*sqrt(harmonics)/fundamental,
                  20*log10(hypot(re[3], im[3])/fundamental),
                  10*log10(fmax(1e-16, rest/(fundamental*fundamental)))};
}

static void response(int v, int hp)
{
    float fc = rate/32;
    double worst = 0;
    for (int p = 0; p <= 4; ++p) {
        float peak = p * 0.2f;
        double gain[9];
        for (int i = 0; i < 9; ++i) {
            int bin = 8 << i;
            gain[i] = tone(v, hp, fc, peak, 0.0001f, bin).gain;
            /* Independent continuous small-signal transfer evaluated at
             * warped frequency. Ignore FIR ripple and finite drive. */
            double f = tan(tau*bin/32768) / tan(tau/128);
            double a = v ? 1 : 4.0/3;
            double numerator = hp ? f*hypot(f,a) : 1;
            double expected = 20*log10(numerator/hypot(1-f*f, f*(1+a)*(1-1.06*peak)));
            worst = fmax(worst, fabs(gain[i] - expected));
        }
        if (!p) {
            printf("  dB f/32 %.3f f %.3f 8f %.3f\n", gain[0], gain[5], gain[8]);
            if (hp) CHECK(gain[1]-gain[0] > 5.8 && gain[1]-gain[0] < 6.1);
            else CHECK(gain[7]-gain[8] > 11 && gain[7]-gain[8] < 14);
        }
        if (p == 4) CHECK(gain[5] > 8);
    }
    printf("  worst response error %.4f dB\n", worst);
    CHECK(worst < 0.12);
    for (int p = 0; p <= 1; ++p) {
        float peak = 0.8f*p;
        Tone quiet = tone(v, hp, fc, peak, 0.025f, 256);
        Tone hot = tone(v, hp, fc, peak, 0.75f, 256);
        Tone high = tone(v, hp, 12000, peak, 0.75f, 1483);
        printf("  peak %.1f quiet/hot %.3f/%.3f dB THD %.4f/%.4f %% high H3/rest %.2f/%.2f dBc\n",
               peak, quiet.gain, hot.gain, quiet.thd, hot.thd, high.fold3, high.residual);
        if (p || !v) {
            CHECK(quiet.gain > hot.gain + 0.1);
            CHECK(hot.thd > quiet.thd && hot.thd > 0.1);
        } else CHECK(hot.thd < 0.01);
        CHECK(high.fold3 < -45);
    }
}

static void transients(int v, int hp)
{
    AmFilter s = {0};
    float y = 0;
    for (int i = 0; i < 8192; ++i)
        y = sample(&s, 0.125f, 500, 0, rate, hp, v);
    CHECK(hp ? fabsf(y) < 1e-5f : (y > 0.12f && y < 0.126f));

    /* A real ping must decay just below the model threshold and grow above
     * it. Check the last quarter-second, independent of startup seeding. */
    for (int p = 0; p < 2; ++p) {
        s = (AmFilter){0};
        double power = 0;
        for (int i = 0; i < 48000; ++i) {
            y = sample(&s, i == 0 ? 0.01f : 0, 1000, p ? 0.95f : 0.94f, 48000, hp, v);
            if (i >= 36000) power += (double)y*y;
        }
        double rms = sqrt(power/12000);
        printf("  ping peak %.2f tail RMS %.8f\n", p ? 0.95 : 0.94, rms);
        CHECK(p ? rms > 0.01 : rms < 1e-7);
    }
}

static void oscillation(int v, int hp)
{
    const float freqs[] = {50, 110, 440, 1000, 4000, 8000, 12000, 15000};
    const float rates[] = {rate, 48000, 96000};
    double worst = 0, min_rms = 2, max_rms = 0;
    for (size_t j = 0; j < sizeof rates/sizeof *rates; ++j) {
        float fs = rates[j];
        for (size_t f = 0; f < sizeof freqs/sizeof *freqs; ++f) {
            float fc = freqs[f], last = 0;
            AmFilter s = {0};
            int n = (int)fs, count = 0;
            double first = 0, end = 0, power = 0;
            for (int i = -n; i < n; ++i) {
                float y = sample(&s, 0, fc, 1, fs, hp, v);
                if (i >= 0) {
                    power += (double)y*y;
                    if (last < 0 && y >= 0) {
                        end = i - y/(y-last);
                        if (!count++) first = end;
                    }
                }
                last = y;
            }
            CHECK(count > 40);
            double rms = sqrt(power/n);
            double cents = 1200*log2((count-1)*(double)fs/(end-first)/fc);
            min_rms = fmin(min_rms, rms);
            max_rms = fmax(max_rms, rms);
            worst = fmax(worst, fabs(cents));
            for (int i = 0; i < n; ++i) last = sample(&s, 0, fc, 0.8f, fs, hp, v);
            CHECK(fabsf(last) < 1e-8f);
        }
    }
    printf("  free oscillation %.4f..%.4f RMS worst %.4f cents\n", min_rms, max_rms, worst);
    CHECK(min_rms > 0.1 && max_rms < 0.6 && worst < 3);
}

static void sweep(int v)
{
    AmFilter hp = {0}, lp = {0}, rh = {0}, rl = {0};
    double sum = 0, diff = 0, max = 0;
    for (int i = 0; i < 88236; ++i) {
        float t = (float)fabs(1.0-i/44118.0);
        float x = 0.55f*sin(tau*233*i/rate) + 0.32f*sin(tau*699*i/rate);
        float h = 50*powf(300,t), l = 50*powf(300,1-t);
        float a = sample(&hp, x, h, 0.96f, rate, 1, v);
        float y = sample(&lp, a, l, 0.88f, rate, 0, v);
        float b = sample(&rl, x, l, 0.88f, rate, 0, v);
        float z = sample(&rh, b, h, 0.96f, rate, 1, v);
        sum += y*y;
        diff += (y-z)*(y-z);
        max = fmax(max, fabs(y));
    }
    printf("  HP->LP sweep RMS %.4f peak %.4f order delta RMS %.4f\n",
           sqrt(sum/88236), max, sqrt(diff/88236));
    CHECK(sum > 100 && diff > 10 && max < 2);
}

static void stress(int v)
{
    AmFilter hp = {0}, lp = {0};
    uint32_t seed = 41;
    float y = 0, max = 0;
    for (int i = 0; i < 250000; ++i) {
        seed = seed * 1664525u + 1013904223u;
        float x = (seed >> 8) * (16.0f / 16777216) - 8 + 5*y;
        float fc = i & 1 ? FLT_MAX : -1;
        float p = (seed & 256) ? 2 : -1;
        float a = sample(&hp, i%991 ? x : NAN, fc, p, rate, 1, v);
        y = sample(&lp, i%997 ? a : INFINITY, i%211 ? fc : NAN,
                   i%199 ? 1 : NAN, rate, 0, v);
        max = fmaxf(max, fabsf(y));
    }
    printf("  stress peak %.4f\n", max);
    CHECK(max > 0.25f);
    for (int i = 0; i < 8192; ++i) {
        float a = sample(&hp, 0, 500, 0, rate, 1, v);
        y = sample(&lp, a, 3000, 0, rate, 0, v);
    }
    CHECK(y == 0);
    CHECK(sample(&hp, FLT_MAX, 500, 1, NAN, 1, v) == 0);
    CHECK(sample(&lp, FLT_MAX, 500, 1, 0, 0, v) == 0);
}

int main(void)
{
    printf("filter stage: %zu bytes; sample rate %.4f Hz\n", sizeof(AmFilter), rate);
    for (int v = 0; v <= 1; ++v) {
        for (int hp = 0; hp <= 1; ++hp) {
            printf("variant %d %s\n", v, hp ? "HP" : "LP");
            response(v, hp);
            transients(v, hp);
            oscillation(v, hp);
        }
        sweep(v);
        stress(v);
    }
    puts("filter: PASS");
    return 0;
}
