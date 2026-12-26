# Filter models

The mixer and external audio feed the high-pass stage, then the low-pass stage, then the main VCA. Both filters employ positive feedback. The EARLY model loads the first integrator with the second and saturates its forward path. LATE isolates the two nodes and drives a nonlinear feedback path. The model selector applies to the pair.

The starting points are [Korg's developer interview](https://www.korg.com/us/products/synthesizers/ms_20mini/page_4.php) and [Tim Stinchcombe's circuit analysis](https://www.timstinchcombe.co.uk/index.php?pge=korg). These are reduced models, not measured replicas of particular units.

In [filter.c](../src/filter.c), `u` and `y` are the two RC nodes and `F` is the instantaneous return. With normalized time, LP input `l` and HP input `h` (one active at a time):

```text
d(u - F)/dt = l - u - r*(u - y)
d(y - h)/dt = u - y
```

Loading `r` is 1/3 for EARLY and zero for LATE. The second capacitor receives the high-pass input, giving a first-order low-frequency skirt with two poles. The cutoff denotes the natural frequency, not a universal −3 dB point.

The solver uses prewarped trapezoidal steps at twice the input rate and a closed-form nonlinear root. The interpolation and decimation filters add 14 samples of delay per stage. Drive applies separate soft knees before each stage, so the high-pass output changes the distortion heard from the low-pass stage.

Run `python tools/check.py filter analog calibration` to measure frequency response, harmonics, intermodulation and [tuning](CALIBRATION.md). For an RMS-matched listening comparison, build the Web Player and run `node tools/audition.mjs`. The WAV alternates bypass and active versions of each sound.
