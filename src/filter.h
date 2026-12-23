#ifndef AMASS20_FILTER_H
#define AMASS20_FILTER_H

/* One instance per stage; zero to initialize/reset. Audio-thread owned. */
typedef struct {
    float a, b;                     /* trapezoidal capacitor histories */
    float input[12], odd[18], even[17];  /* 2x resampling delays */
} AmFilter;

/* One mono sample. Cutoff is the resonance tuning in Hz; peak is normalized.
 * highpass: 0 LP, nonzero HP. variant: 0 loaded, 1 buffered. Use separate
 * states in HP -> LP order. 14 samples FIR delay per stage. Output +/-2
 * internal units, not DAC-ready. Smooth edits/crossfade switches upstream. */
float am_filter(AmFilter *state, float x, float cutoff_hz, float peak_0_to_1,
                float sample_rate, int highpass, int variant);
float am_filter_driven(AmFilter *state,float x,float cutoff,float peak,float rate,
                       int highpass,int variant,float drive);

#endif
