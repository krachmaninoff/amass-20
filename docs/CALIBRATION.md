# Tuning and control response

The [MS-20 service manual](https://www.synthxl.com/wp-content/uploads/2018/01/Korg-MS20-Service-Manual.pdf) gives pitch, octave doubling and filter adjustment procedures in §§7-2 to 7-4. AMASS-20 uses A4 = 440 Hz, a normalized keyboard tap of 1, 2, 4 and 8 virtual volts on successive Cs, and a 500 Hz filter midpoint. These are internal signal units, not electrical interface specifications.

With oscillators silent and both cutoff dials at 5, turn one peak to 10 and the other to zero. The active filter should oscillate at 500 Hz. The digital model compensates for the small pitch shift caused by saturation above the onset of oscillation. The same tuning target is used for both revisions. The curve between the three nominal anchors of 50, 500 and 15,000 Hz is an interpolation.

## Listen in Patch Desk

After building the [browser companion](../README.md#play-on-a-computer), run:

```powershell
python tools/check.py calibration
.\build\calibration.exe --bank
node tests/companion.mjs --calibration
```

Import `build/AMASS-20-calibration.am20bank` into a fresh tab. Import replaces that tab's 16 user slots. The export command refuses an existing file. Begin with a low monitoring level and hold a key.

| EARLY / LATE | Test |
| --- | --- |
| U01 / U09 | VCO1 8′, equal pulse duty |
| U02 / U10 | VCO2 8′ square |
| U03 / U11 | VCO1 triangle |
| U04 / U12 | VCO1 saw |
| U05 / U13 | VCO2 narrow pulse |
| U06 / U14 | Ring, VCO1 muted at the mixer, VCO2 six semitones up |
| U07 / U15 | HP oscillation at 500 Hz |
| U08 / U16 | LP oscillation at 500 Hz |

## Analog controls

GLO → FX opens the Analog page. SEL toggles the effect; the baseline is bypassed on boot. Shape bends the ramp, skews the triangle and moves the threshold shared by the pulse and ring paths. Drive changes both filter stages. Drift adds slow shared and independent pitch variation. Settings are session-local. K4 enables pot travel independently of bypass.

Pot travel moves 1% of the dial per step, 0.1% with fine adjustment. To fit a measured curve, `python -B tools/pot_fit.py --template` produces a CSV. Keep only complete control groups for an identified revision. Supply ascending and descending readings every half-mark in parameter units. Use amplitude ratios for mixer gain, normalized feedback for peak and Hz for cutoff. The fitter uses integer marks, then checks the intervening readings and the difference between directions. Run `python -B tools/pot_fit.py build/AMASS-20-pot-readings.csv` and review `build/pot_samples.h` before adopting curves in `src/pot_samples.h`. The supplied defaults are approximations.
