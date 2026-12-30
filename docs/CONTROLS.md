# AMASS-20 · Development controls

Start at low volume: a patch can play without a held key.

## Patchbay synths

**ARP** opens Sounds. **PRESET** starts in Mixed order, interleaving engines across the 63 factory sounds, followed by occupied user slots. The header counts your position in the list. The large number is the fixed slot, with **ROM** (factory) or **USER** centered below it. Under the large preset name, the category is on the left and the synth stays in the right column. Browsing never changes what you hear.

![All sounds, Bass filter, and synth-only selection](inventory.png)

Slot numbers, synth names and the highlight identify the engine by color. Category icons keep their own colors across engines. For example, bass icons stay coral on both MS-20 and ANCHOR. The selected row repeats the icon's meaning in text.

| Control | Sounds | Synths |
|---|---|---|
| PRESET | Scroll sounds | Scroll instruments |
| ALGO | All, Bass, Lead, Keys, Pad, Perc, FX, Demo, User | — |
| K1 | Sort: Mixed (default), Number, Synth or A–Z. Keep the selected sound. | — |
| K2 | Filter by synth instead of category. Includes user saves for the chosen synth. | — |
| ARP | Clear the filter, keeping the sound and sort order | — |
| EDIT | Open Synths at the highlighted sound's instrument | Return to Sounds |
| SEL | Load the preset and rack; confirm if discarding edits | Switch only the synth, keeping edits, cables and history |
| SELECT | Step through numbered routes when there are two or more cables | Scroll instruments |
| SEQ / LFO | MAP opens the wiring preview, LIST returns to Sounds / isolate a route | — |
| HOME | Close preview or exit | Return to filtered list |

![Tidal Bass retained while sorting by number, showing all categories and previewing the wiring](sorting.png)

**HOME** backs out. Reopen Sounds with **ARP** to resume the last selection during this session. Each category remembers its last sound. The blue-grey **MAP PREVIEW** frame marks saved wiring. **SEQ LIST** goes back; **SEL LOAD** recalls the sound.

![Glass Dice: SELECT changes HOLD to FREQ into HOLD to LPF in the route readout; MAP shows the second route](routes.png)

**K1 Synth** groups all sounds. **K2** narrows the list to one engine. Each alternate engine has one factory sound, so you will see one result until you save more for that engine. Turn K2 to the next engine or press ARP for all sounds.

![PRISM filter showing the factory sound and a saved variation, then all sounds](engine-filter.png)

The [rack picker](RACKS.md) is also available through **GLO → turn SELECT**. Pressing SEL directly in setup switches USB roles. In the Python desktop library use F11 for tabs, Page Up/Down for categories, F3/F4 for engines, minus/equals to sort, F1 for All and Enter to confirm.

## Reading the editors

![The eight ALGO screens in order](algo.png)

The header shows your position from **1/8** to **8/8**. Turn past either end to wrap around. [Print the editor guide](AMASS-20-cheat-sheet.pdf#page=3) for all 32 knob assignments.

**HOME** always opens the MS-20 filter layout with the current instrument's panel and knobs. K1/K2 set high-pass cutoff and peak; K3/K4 set low-pass cutoff and peak. The solid line is high pass, the broken line low pass. The graph is a qualitative sketch.

Turn **ALGO** through the eight editors. **Oscillator 1/2** show the mixed output and the selected oscillator's phase. **Pitch** and **Filter modulation** meter the labeled signals. **EG1/EG2** show a schematic contour: widths represent knob travel, not elapsed seconds. The stage name and level bar follow the actual envelope. **MG** shows shape and phase. **ESP** meters the input, amplifier, band and follower. The filter page shows the rack's filter order or parallel path.

## Patch field

The footer shows the selected jack in amber, the signal type in white and a connected source in teal. Below the divider, the filled label names the physical control and the outline shows its current action.

Press **SEQ** from a sound page. Turn **SELECT** for the column and **K1** for the row. Press **SEL** at either end of a proposed cable. Teal labels show the opposite jack type; dim labels indicate the same type. The dashed lead is a preview. Press **SEL** at the other end, then confirm if replacing a cable. **HOME** cancels. A source may drive several destinations.

Turn **K3** to switch views. **K2** visits connected inputs, and **K4** moves the wheel.

| View | What it shows | FX |
|---|---|---|
| Patch | Cable grid. EDIT requests removal; LFO isolates a route visually. | Undo |
| Probe | Selected jack's signed virtual voltage, normal source and override, or all destinations. Values are point samples, not RMS or physical voltages. | Undo |
| Routes | One line per cable, with the original normal beside it. | Redo |

To remove one cable, use **K2** to select a connected input and press **EDIT**. At **PULL?**, press **SEL** to remove or **HOME** to keep it. Press **FX** immediately after removal to restore it. Confirmed removals in Routes return to Patch so FX undoes the change. On the Python desktop use Delete, Enter to confirm, Escape to cancel and Backspace to undo.

History keeps twelve wiring changes, including confirmed clear-all. Editing after undo drops later steps. Loading a new sound starts fresh. **SEQ** while already in the field requests clear-all; **SEL** confirms.

Try **Random Steps**: hold a note and press EDIT then SEL to remove HOLD from FREQ. The pitch settles while the filter continues stepping. Press FX to undo. Try **Wind Machine** to monitor the internal noise source, or **External Follower** with a single pitched USB signal. After panic, play a note to resume processing.

The Web Player supports the patch views. Its settings and sound bank live in the tab. Hardware I/O and saved global preferences below are FM-1 functions.

## ESP monitor

**GLO → LFO** opens the monitor. **K1** gain, **K2** low cut, **K3** high cut, **K4** trigger threshold. Hold FX for fine edits. Turn SELECT left for fast tracking, right for smoothing (about 31 ms). Unvoiced input clears pitch. The detector's confidence is a periodicity score, not a guarantee of tuning.

INPUT, AMP and BAND show sampled signal magnitude; ENV shows the follower. The amber mark is the trigger threshold. The gate releases below 75% of that threshold. CLIP warns when preamp output reaches 95% of the rail. The screen also shows pitch in Hz, adjusted virtual CV and trigger state.

An internal cable to INPUT overrides USB. Otherwise, in USB device mode use **GLO → EDIT** to enable computer playback into ESP. Routing does not guarantee that the computer is sending audio. There is no physical analogue input. USB host mode cannot receive computer audio.

## Preferences and MIDI

**GLO → ENV** opens Preferences. The left setting is selected by turning counterclockwise, the right by turning clockwise.

| Knob | Left | Right |
|---|---|---|
| K1 | Highest note wins | Lowest note wins |
| K2 | Ignore sustain and clear latched notes | Follow CC64 |
| K3 | Freeze synced MG on clock loss | Coast at the last measured rate |
| K4 | Start with Initial | Recall the selected program at settings save |

Coasting applies only to the MG. Transport stops on clock loss and waits for Start or Continue. Stop ends coasting. **FX** enables USB parameter feedback for the current link only. Local turns send learned CCs or the fixed LP controls (71, 74) on the input channel, channel 1 in omni. Received CCs are not echoed. Feedback can be dropped to preserve note releases.

**SAVE twice** while quiet stores MIDI channel, source, tempo, sync division, program-change enable, CC assignments, analogue settings, pot travel, pitch tracking mode and the preferences above. Program recall points to a slot; it does not save edits. To change the boot sound, load the desired program and explicitly save preferences again. USB role, USB audio routing, clock output, feedback and transport are never auto-enabled. No flash write on knob movement or recall.

**Back up before saving preferences.** A first settings save extends device object 1 from 2,956 to 3,016 bytes, keeping the AMBK bank followed by a versioned, CRC-checked AMPS trailer. Firmware before v1.2 cannot read this extended object. Keep a verified pre-migration backup for downgrade. The new firmware reads both lengths. Existing banks stay in their original format until settings are explicitly saved. The two guarded sectors and read-only calibration object keep their original addresses. A failed validation blocks writes. Wait for SETTINGS VERIFIED before powering off. Browser bank files and single-patch AM20 records retain their original sizes.

## USB MIDI patch transfer

In Preferences with a USB device connection, **EDIT** sends the current sound to a listening SysEx recorder. **SEL** arms reception for 15 seconds. Play the three messages in order, then press **SEL** to replace the current sound in RAM or **HOME** to cancel. A received sound is marked edited. Use ordinary slot save to retain it. Patch transfer excludes names, banks and preferences.

Each message is `F0 7D 41 4D 32 30 01 ii [112 data bytes] F7` (hex). `ii` is 00, 01, 02. Each frame carries 56 consecutive bytes of a 168-byte AM20 record, high nibble then low nibble, one nibble per data byte. Length, order, nibble range, record version, parameters, jack IDs and record CRC must validate before confirmation. Session changes and timeouts cancel the transaction. This is a local experimental noncommercial protocol, without an acknowledgement or automatic response. A queued send does not prove receipt.
