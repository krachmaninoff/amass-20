# Patchbay synths · local development build

The MS-20 is the startup rack unless you enable startup preset recall. The other fifteen are original modular instruments built around the same keyboard, envelopes, patch field, filters and storage. The selectable circuit replaces the modulation VCA in row five and feeds the first oscillator channel. Each has a separate output before the mixer, a signal input, a control input and an illustrated patch suggestion.

## Compare one patch on different instruments

1. Load **F01 Initial** for a clean comparison. Hold a note. **ARP → EDIT** opens Synths. Turn **PRESET** or **SELECT** to browse. PLAYING shows the active synth; the highlighted row is your candidate.
2. Press **SEL** to apply and return to the patch field. **HOME** returns to the sound list without switching. **GLO → turn SELECT** still opens the detailed rack cards.
3. Try **Prism**. Connect TRI to FOLDS. Turn K3 to Probe to watch the control voltage, then return to Patch. Switch to **Orbit** and the same cable now drives INDEX. Turn the MG rate up from HOME → LFO → K1.
4. Choose **MS-20** to return to the original circuit. The cable is now connected to CTRL. You can still undo it. Switching racks alone never changes a program, its edited flag or its history.

In the offline **Web Player**, click **Synth** at the top, choose a rack and click **Apply rack**. The preview changes before the sound does. Finish any pending cable or preset confirmation first. In the Python desktop instrument use **F11** to advance or **Shift+F11** to go back.

## Module guide

[View all 16 patchbays at native resolution](patchbays.png) · [Print the illustrated guide (page 2)](AMASS-20-cheat-sheet.pdf#page=2)

Every rack puts its module in row five, columns four through six: **SIG, CTRL → VCA** on MS-20. Turn **SELECT** horizontally and **K1** vertically. Both skip blank cells. Light text marks inputs; reversed labels mark outputs. On switching synths, the panel colors and three module labels change while the cables and jacks stay in place.

Compare the [eight ALGO editors](algo.png) on different synths. **EDIT** opens the oscillators. PRISM fans six time-shifted traces through glass. ORBIT plots the output against itself 24 samples later; OUT A and OUT B sample the first and second halves of that same block. MURMUR weaves delayed strands, CHANCEL draws pipes, and GONG plots samples around a ring. The displays use the mixed waveform, not a frequency analysis. **ENV** shows stage and level. **LFO** shows the modulation cycle. [Page 3 of the guide](AMASS-20-cheat-sheet.pdf#page=3) covers every control.

ANCHOR stacks seven delayed traces with a shared oscillator phase marker. MURMUR draws overlapping strands on a dark grid. The scopes normalize each block for visibility; use the meters to check levels.

For a live comparison, patch **WHITE → INPUT**, then open **8/8**. PRISM uses needle meters, ORBIT shows signed voltages, MURMUR spreads the strands with signal level and CHANCEL uses four columns. The inputs are the same in each case.

**HOME** keeps the AMASS-20 logo, filter graph, paired controls and large values in the MS-20 positions. The panel finish, dials and display colors follow the selected engine. Read the rows below as filters, oscillator 1 and ESP. The header shows the revision; the alternate engines show their signal path in the graph.

![Filters, oscillator and ESP comparison](instruments.png)

The references below describe the synthesis technique or instrument family that inspired each original rack. They do not imply a circuit-accurate reproduction. The first two jack names are inputs; the third is an output. Patch the output to EXT to mix it back in, INPUT to analyze it with ESP, or a modulation input to run that destination at audio rate.

| Rack | Inspiration | Signal · control → output | Circuit and first experiment |
|---|---|---|---|
| Prism | Buchla-style West Coast complex oscillator | DRIVE · FOLDS → FOLD | Wavefolder. Patch TRI to FOLDS for swept harmonics. |
| Orbit | DX-style digital FM | MOD · INDEX → PM | Phase modulation. Send HOLD to INDEX with Glass Dice for stepped sidebands. |
| Ratchet | Prophet-style sync lead | BEND · RATIO → SYNC | Hard-sync triangle reset by oscillator 1. Sweep WHEEL into RATIO. |
| Anchor | SH-101-style bass monosynth | CROSS · DEPTH → SUB | Octave divider. Alternate sub levels with PULS into DEPTH. |
| Chancel | Hammond-style tonewheel organ | CHIME · STOPS → ORGAN | Additive drawbars. Animate the upper partials with TRI into STOPS. |
| Alloy | Additive bell synthesis | BEND · STRIK → BELL | Inharmonic oscillator pair. Try REV1 into STRIK for a sustained upper tone. |
| Trestle | Karplus-Strong string synthesis | EXCIT · DECAY → WIRE | Damped string loop. Replace white excitation with PINK. |
| Cane | Woodwind waveguides | BRETH · AIR → BORE | Nonlinear reed and delay bore. Feed TRI into AIR. |
| Throat | FOF-style vocal synthesis | THRU · MOUTH → VOX | Windowed formant oscillator. Sweep WHEEL into MOUTH. |
| Gong | West Coast complex oscillator | BEND · MASS → METAL | Cross-coupled phase and frequency modulation. Patch WHEEL into MASS. |
| Relay | CMOS logic synths | B · BIAS → XOR | Pulse comparator and exclusive OR. Feed TRI into B. |
| Loom | Modular sample-and-hold | SOUND · RATE → LATCH | Pitch-linked sample clock. Feed WHEEL into RATE. |
| Terrace | Low-bit digital synthesis | ADD · BITS → STAIR | Amplitude quantizer. Alternate resolutions with PULS into BITS. |
| Ember | Buchla-style plucked voices | FEED · OPEN → LPG | Slewed low-pass gate. Send PULS into OPEN. |
| Murmur | Analog string ensembles | DRIFT · SPACE → FLOCK | Detuned oscillator cluster. Feed TRI into SPACE for moving beats. |

**Signal path.** On alternate racks oscillator 1 supplies pitch and excitation. Its level sets the module's mixer contribution. Oscillator 2 still has a separate level; its pre-mixer signal normally drives the first module input except on Trestle (WHITE) and Cane (PINK). The second input normally receives REV1 or REV2 as shown on the card. Patching either socket overrides its normal. The controls accept 0–5 virtual volts; negative portions are clipped. The direct audio tap is bounded to ±2.5 V. Feedback follows the existing one-sample cable rule.

The filter header shows **HP>LP** for the classic series path, **LP>HP** for Alloy, Trestle, Cane and Gong, or **HP+LP** for Chancel, Throat and Murmur. Filter knob order stays the same. The two resonator loops fold their delay up by octaves below about 87 Hz at the hardware rate. Digital folding, sync, logic and sampling intentionally add bright discontinuities; start quietly.

## Save a variation

Load **F08 Glass Dice**, switch to **Prism**, then use **SAVE → PRESET → SEL** to store U01. If occupied, confirm the overwrite. U01 now loads Prism with those cables. Switch to Orbit and save over U01 to make it an Orbit sound instead. F08 always recalls the original MS-20 version. Browsing shows the destination rack before you confirm.

F01–F48 recall MS-20. F49–F63 follow the guide above in rack order, from **Bent Glass** (Prism) to **Night Flock** (Murmur). MIDI bank 0 retains PC 0–47 for the original sounds and PC 48–63 for U01–U16; PC 64–78 select F49–F63. Bank 1 still selects U01–U16 with PC 0–15.

**Compatibility:** Legacy AM20 records recall MS-20. Its records keep byte 4 at `01`. Other racks use `(rack ID << 4) | 02` in that CRC-protected byte, with IDs 1–15. Record length, bank layout and three-frame SysEx transport stay the same. A bank with any alternate-rack record cannot be loaded by pre-rack firmware. Keep a backup before saving if you plan to downgrade. Re-save any alternate sounds made in the first rack preview: those files did not contain a rack ID.
