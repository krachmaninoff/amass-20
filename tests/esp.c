#include "esp.h"

#undef NDEBUG /* Zig cc defines this at -O2; keep fixture checks enabled. */
#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

static const float rate = 24000000.0f / 544.0f;

static float tone(double hz, int n, float fs)
{
    return (float)sin(6.283185307179586 * hz * n / fs);
}

static double cents(float hz, double target)
{
    return hz > 0 ? fabs(1200 * log2(hz / target)) : INFINITY;
}

static void check(const AmEsp *s)
{
    assert(fabsf(s->amp) <= 1 && fabsf(s->band) <= 1);
    assert(s->env >= 0 && s->env <= 5);
    assert(s->confidence >= 0 && s->confidence <= 1);
    assert(s->pitch_hz >= 0 && s->pitch_hz <= 2100);
    assert((s->pitch_hz > 0) == (s->confidence > 0));
    assert((s->gate == 0 || s->gate == 1) && (s->peak == 0 || s->peak == 1));
}

static void levels(void)
{
    AmEsp s = {0};
    for (int i = 0; i < 4096; ++i) {
        am_esp(&s, 0, rate, 32, 50, 5000, 0);
        assert(!s.gate && !s.peak && !s.env && !s.pitch_hz && !s.confidence);
    }
    int up = 0, down = 0;
    for (int i = 1; i <= 1000; ++i) {
        am_esp(&s, -0.25f, rate, 2, 50, 5000, 0.25f);
        if (s.gate && !up) up = i;
        assert(s.amp == -0.5f && !s.peak);
    }
    assert(up >= 45 && up <= 48 && fabsf(s.env - 2.5f) < 0.001f);
    for (int i = 1; i <= 3000; ++i) {
        am_esp(&s, 0, rate, 1, 50, 5000, 0.25f);
        if (!s.gate && !down) down = i;
    }
    assert(down >= 1940 && down <= 1960);
    printf("gate step: on %d, off %d samples\n", up, down);

    for (int i = 0; i < 12000; ++i) {
        float threshold = (i & 1) ? 0.54f : 0.46f;
        am_esp(&s, 0.5f, rate, 1, 50, 5000, threshold);
        if (i > 500) assert(s.gate); /* stay on within hysteresis */
    }
    assert(!s.pitch_hz && fabsf(s.band) < 0.0001f);
    am_esp(&s, 1, rate, 1, 50, 5000, 1);
    assert(s.peak && !s.gate && s.amp > 0.94f && s.amp < 1);
    am_esp(&s, -1, rate, 32, 50, 5000, 1);
    assert(s.amp == -1 && s.peak);
    for (int i = 1; i <= 2400; ++i) {
        am_esp(&s, 1, rate, 0, 50, 5000, 1);
        assert(s.amp == 0 && s.peak == (i < (int)(rate * 0.05f)));
    }
}

static void cuts(void)
{
    AmEsp open = {0}, narrow = {0}, crossed = {0};
    double a = 0, b = 0, c = 0;
    for (int i = 0; i < 8800; ++i) {
        float x = 0.08f * tone(440, i, rate);
        am_esp(&open, x, rate, 1, 50, 5000, 0.05f);
        am_esp(&narrow, x, rate, 1, 50, 100, 0.05f);
        am_esp(&crossed, x, rate, 1, 2500, 100, 0.05f);
        assert(open.amp == crossed.amp && open.env == crossed.env);
        assert(open.gate == crossed.gate && open.peak == crossed.peak);
        if (i >= 4400) {
            a += open.band * open.band;
            b += narrow.band * narrow.band;
            c += crossed.band * crossed.band;
        }
    }
    printf("440 Hz band RMS: %.5f, %.5f, %.5f\n", sqrt(a/4400), sqrt(b/4400), sqrt(c/4400));
    assert(a > 0.003 * 4400 && b < a * 0.06 && c < b * 0.04);
    assert(cents(open.pitch_hz, 440) < 3 && !crossed.pitch_hz && crossed.gate);
}

static void chromatic(float fs)
{
    AmEsp s = {0};
    double worst = 0, slowest = 0;
    float least = 1;
    for (int note = 21; note <= 83; ++note) {
        double hz = 440 * exp2((note - 69) / 12.0);
        int last_bad = 0;
        for (int i = 0; i < (int)(0.11 * fs); ++i) {
            am_esp(&s, 0.45f * tone(hz, i, fs), fs, 1, 50, 5000, 0.8f);
            check(&s);
            assert(!s.gate); /* threshold must not mute pitch */
            double error = cents(s.pitch_hz, hz);
            if (error >= 3) last_bad = i + 1;
            if (i > 0.09 * fs) {
                worst = fmax(worst, error);
                least = fminf(least, s.confidence);
            }
        }
        slowest = fmax(slowest, 1000.0 * last_bad / fs);
        if (last_bad >= 0.09 * fs)
            printf("bad %.3f => %.3f, score %f, at %d\n", hz, s.pitch_hz, s.confidence, last_bad);
    }
    printf("%.3f Hz: worst %.3f cents, settled by %.2f ms, min confidence %.3f\n",
           fs, worst, slowest, least);
    assert(worst < 3 && slowest < 90 && least > 0.95f);
}

/* Comparator: mean period between positive zero crossings on the same band. */
static void compare(void)
{
    AmEsp s = {0};
    int first = -1, last = 0, crossings = 0;
    for (int i = 0; i < 22000; ++i) {
        float x = 0.2f * tone(220, i, rate) + 0.5f * tone(440, i, rate);
        float previous = s.band;
        am_esp(&s, x, rate, 1, 50, 5000, 0.2f);
        if (i > 4400 && previous <= 0 && s.band > 0) {
            if (first < 0) first = i;
            last = i;
            ++crossings;
        }
        if (i > 4400) assert(cents(s.pitch_hz, 220) < 3 && s.gate);
    }
    assert(crossings > 1);
    float crossing_hz = rate * (crossings - 1) / (last - first);
    printf("dominant second: crossings %.2f, ESP %.2f Hz\n", crossing_hz, s.pitch_hz);
    assert(cents(crossing_hz, 440) < 10);
    int changed = 0, lost = 0;
    for (int i = 1; i <= 4400; ++i) {
        am_esp(&s, 0.4f * tone(659.255, i, rate), rate, 1, 50, 5000, 0.2f);
        if (cents(s.pitch_hz, 659.255) >= 3) changed = i;
    }
    for (int i = 1; i <= 12000; ++i) {
        am_esp(&s, 0, rate, 1, 50, 5000, 0.2f);
        if (s.pitch_hz) lost = i;
    }
    printf("step settled %.2f ms, pitch cleared %.2f ms\n", 1000*(changed+1)/rate, 1000*(lost+1)/rate);
    assert(changed < 0.04 * rate && lost < 0.04 * rate && !s.gate);
}

static void rejection(void)
{
    uint32_t seed = 7;
    for (int kind = 0; kind < 5; ++kind) {
        AmEsp s = {0};
        int voiced = 0;
        for (int i = 0; i < 22000; ++i) {
            seed = seed * 1664525u + 1013904223u;
            float x;
            switch (kind) {
            case 0: x = 0.001f * tone(220, i, rate); break;
            case 1: x = (seed >> 8) / 8388608.0f - 1; break;
            case 2: x = 0.3f * (tone(220, i, rate) + tone(311.127, i, rate)); break;
            case 3: x = i == 1300 ? 1 : 0; break;
            default: x = 0.6f * tone(10000, i, rate); break;
            }
            am_esp(&s, x, rate, 1, 50, 5000, 0.01f);
            check(&s);
            if (s.pitch_hz && voiced == 0)
                printf("false %.3f score %.6f runner-up %.6f\n", s.pitch_hz, s.confidence, s.runner_up);
            voiced += s.pitch_hz > 0;
            if (kind == 0 || kind == 3) assert(!s.gate);
        }
        printf("reject %d: %d voiced samples\n", kind, voiced);
        assert(!voiced);
    }
}

static void extremes(void)
{
    AmEsp s = {0};
    float values[] = { NAN, INFINITY, -INFINITY, FLT_MAX, -FLT_MAX, 0, 1, -1, 0.5f };
    for (int i = 0; i < 30000; ++i) {
        am_esp(&s, values[i%9], 48000, values[(i/9)%9], values[(i/81)%9],
               values[(i/729)%9], values[(i/6561)%9]);
        check(&s);
    }
    am_esp(&s, 1, 192000, 32, 0, 0, 0);
    assert(s.peak && s.band > 0);
    am_esp(&s, 1, NAN, 1, 50, 5000, 0);
    assert(!s.peak && !s.amp && !s.band && !s.gate && !s.pitch_hz && !s.env);
}

int main(void)
{
    setbuf(stdout, NULL);
    printf("AmEsp %zu bytes\n", sizeof(AmEsp));
    levels();
    cuts();
    chromatic(rate);
    chromatic(48000);
    chromatic(16000);
    compare();
    rejection();
    extremes();
    puts("ESP-01 host fixtures passed");
    return 0;
}
