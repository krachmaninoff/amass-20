# <img src="docs/boot-logo.png" alt="AMASS-20" width="368"> for M-VAVE FM-1

**[Play v1.3 online](https://krachmaninoff.github.io/amass-20/) · [Controls, synths and editors (3-page PDF)](docs/AMASS-20-cheat-sheet.pdf) · [Rack guide](docs/RACKS.md) · [Play offline](#play-on-a-computer) · [Installation](#installation) · [Build from source](#build-from-source)**

AMASS-20 is an independent digital replica of the Korg MS-20 for the M-VAVE FM-1. Mix two oscillators, push a resonant high-pass filter into a low-pass filter, and change the signal path with virtual patch cables.

**[v1.3 prerelease](https://github.com/krachmaninoff/amass-20/releases/tag/v1.3)** adds 15 optional patchbay synths alongside the default MS-20, for **63 factory sounds and 16 user slots**. Try the racks in the [Web Player](https://krachmaninoff.github.io/amass-20/) or [play offline](#play-on-a-computer).

Start with **F08 Glass Dice**. Hold a note. The pulse generator clocks white noise into sample-and-hold. Each new value changes both pitch and brightness. Select **FREQ**, press **EDIT**, then **SEL** to remove its cable. The pitch settles while the filter keeps stepping. Press **FX** to undo.

![Native display captures: Glass Dice patch field, filters, oscillator, envelope, modulation and the sound browser](docs/pages.png)

## Find a sound or change just the synth

Press **ARP** to resume browsing. **PRESET** starts in Mixed order, with alternate engines spread through the factory sounds. **K1** sorts by Mixed, Number, Synth or A–Z. **K2** shows just one synth's sounds, including user saves. **ALGO** filters by category instead. Press **ARP** to clear either filter and keep your sort and selection.

![Mixed sounds, the Bass category and the Synths tab with Anchor selected](docs/inventory.png)

- **SOUNDS → SEL LOAD** recalls the highlighted preset, including its synth and cables.
- **SEQ MAP** previews wiring inside a thin blue-grey frame. With multiple cables, turn **SELECT** to step through numbered routes or press **LFO** to isolate one. **SEQ LIST** returns to the list.
- **EDIT → SYNTHS → SEL SWITCH** applies only the synth. Turn PRESET or SELECT to choose one. HOME goes back to your filtered list. EDIT here switches tabs; it does not pull a cable.

## Save a sound on another rack

**Switching racks keeps your edits and cables. Loading a preset recalls its rack, settings and wiring.** The slot number and highlight use the synth's color. The icon shows the category in its own color, with a matching text label on the selected row.

1. Load **F08 Glass Dice**. Press **ARP**, then **EDIT**. Turn **PRESET** one step to PRISM and press **SEL**. The four Glass Dice cables stay connected.
2. Release the keys and wait for silence. Press **SAVE**, choose **U01** with **PRESET**, then press **SEL**. If occupied, confirm only if you want to replace it.
3. Load **F08** to hear the MS-20 original, then **U01** to hear your PRISM variation. To change U01 again, switch to another rack and save over U01.

![Selecting PRISM, browsing U01 Glass Dice with PRISM shown, and recalling its patch field with DRIVE, FOLDS and FOLD jacks](docs/rack-recall.png)

**F01–F48** recall MS-20. **F49–F63** each recall one of the [15 alternate racks](docs/RACKS.md#module-guide). [All 16 patchbays](docs/patchbays.png) use the MS-20 grid. The last three jacks in row five change function. On PRISM, patch **TRI → FOLDS** to sweep the harmonics.

Hold a note and press **EDIT**. Watch the waveform split into six beams in PRISM, stack into offset traces in ANCHOR or weave into a luminous ribbon in MURMUR. Press **ENV** for the envelope stage and level or **LFO** for the modulation cycle.

![Live pixel-art displays from the alternate instruments](docs/editors.png)

Turn **ALGO** outside the library to cycle through [eight numbered editors](docs/algo.png). [Page 3 of the guide](docs/AMASS-20-cheat-sheet.pdf#page=3) explains the knobs on each screen.

![HOME filters, Oscillator 1 and ESP across Prism, Orbit, Murmur and Chancel, with WHITE patched to INPUT for ESP](docs/instruments.png)

Legacy patches load on MS-20. **Back up before saving an alternate rack:** earlier firmware cannot read a bank containing an alternate-rack patch. See [format and MIDI compatibility](docs/RACKS.md#save-a-variation).

## Play on a computer

The offline **AMASS-20 Web Player** runs the C synth and display in WebAssembly. With Python 3, [uv](https://docs.astral.sh/uv/) and Git installed, run these commands from a clone of this repository:

```sh
uv run --no-project --with ziglang==0.14.1 python -m ziglang version
python -B tools/companion.py
```

Open `build/AMASS-20.html` in a desktop browser at low volume. The player starts automatically. Hold **A** or press an on-screen key to play. Click a page thumbnail to open it. **Display** enlarges the screen. Click **Synth**, choose a rack and click **Apply rack**. The separate sound menu shows each preset's rack.

In the patch field, turn **SELECT** for the column and **K1** for the row. Press **SEL** at each end of a cable, or drag between jacks. Right-click a connected input, then press **SEL** to disconnect or **HOME** to cancel. Press **LFO** to isolate a route. **Settings** includes MIDI input, sound controls and bank files. Store captures a sound in tab memory. **Export bank** before closing the tab.

For the desktop instrument, run `uv run --no-project --with pygame-ce==2.5.6 python tools/play.py`. Use **F11** or **Shift+F11** to change racks, **F6** to browse presets, **Tab** for the map, **F2** to isolate, **Enter** to load and **F12** to mute. Back up `presets/user.am20bank` and its `.bak` copy. Neither program writes to an FM-1.

## Controls

See [patch views, ESP monitor and saved settings](docs/CONTROLS.md). Back up the device before saving preferences: firmware before v1.2 cannot read the extended device bank.

| FM-1 control | Action |
| --- | --- |
| GLO → turn SELECT → SEL | Change rack while keeping the current patch. HOME cancels. |
| PRESET / ALGO / K1 / K2 in Sounds | Browse / filter by category / sort / filter by synth. ARP clears the filter. Empty slots appear only when saving. |
| EDIT in Sounds | Switch to Synths. SEL changes the synth and keeps your patch. |
| SELECT / SEQ / LFO while browsing | Inspect routes / show wiring / isolate one cable. SEL loads the sound with that input selected. |
| HOME | Cancel a pending operation or return to filters. K1–4 control HP cutoff, HP peak, LP cutoff and LP peak. Hold FX for fine adjustment. |
| EDIT / ENV / LFO from filters | Open oscillators, envelopes or modulation and external signal processor pages. ALGO cycles all eight edit pages. |
| SEQ from filters | Open the patch field. SELECT and K1 move between jacks. SEL picks either end, then confirms the other. K2 steps through connected inputs. |
| K3 in the patch field | Cycle Patch, Probe and Routes. FX undoes on Patch and Probe; FX redoes on Routes. |
| EDIT in the patch field | Request cable removal. SEL removes it, HOME cancels, FX undoes the removal. |
| LFO / SEQ in the patch field | Isolate a route / request a full clear. HOME cancels. |
| GLO → LFO | ESP monitor. Turn SELECT for fast or smoothed tracking. |
| GLO → ENV | Preferences, optional MIDI feedback and USB patch transfer. SAVE twice when quiet to persist settings. |
| K4 / REC in the patch field | Manual wheel / momentary trigger. |
| SAVE | When quiet, choose a user slot with PRESET. Name it with K1 and K2. SEL stores the active rack and patch; confirm again to overwrite. |
| GLO → FX | Analog response: SEL toggles it. K1 adjusts waveform shape, K2 drive, K3 drift and K4 knob travel. |
| GLO twice | MIDI channel, clock source, tempo and modulation sync. SELECT chooses a learn target, EDIT arms it and LFO clears it. |
| PLAY | Panic. Play a new note to resume. |

All 15 patch inputs can be connected at once. One output can feed several inputs. The filter models are approximations; see [filter design](docs/FILTERS.md) and [calibration](docs/CALIBRATION.md). The firmware supports USB device or host mode and TRS MIDI input. Use external power for bus-powered controllers in host mode. USB audio input to the signal processor is available in device mode only.

## Installation

Download the `.fwsc`, notices archive and `SHA256SUMS` from [GitHub Releases](https://github.com/krachmaninoff/amass-20/releases). Read the testing notes for your version. The firmware retains the product identifier `FM-1_43000`.

On Windows, run `Get-FileHash .\AMASS-20-v1.3.fwsc -Algorithm SHA256` with the filename you downloaded. Compare the entire digest with its entry in `SHA256SUMS`. The paths in automated checksums include the build directory.

Switching firmware can erase projects. AMASS-20 does not import projects or sample banks from other firmware. Back up your own unit and verify a recovery path with [M-Flasher](https://github.com/jvitkauskas/m-flasher) before changing firmware. Keep backups private. Use the normal firmware update procedure with a verified release for your device. Never select **Flash Bootloader**. Stop on any model, flash or verification error. Returning to stock does not restore user data.

The maker verified v1.0 on one FM-1, including installation from V15 and custom firmware, USB identity and switching back to custom firmware. The new startup animation was tested before the final timing and cable display edits. Both the Puya P25Q80 and UC25HQ80 flash paths passed simulated checks. The tested unit's flash revision was not recorded. Physical coverage of both revisions, sustained audio and MIDI load, cold-boot saves, upgrades and recovery remains incomplete.

## Build from source

The device build uses Windows x64, standard CPython 3.14, Git with `clone --revision`, and a short NTFS path. The source and tool pins are in [tools/baseline.py](tools/baseline.py). Use a clean checkout. For the board simulator:

```powershell
git clone --revision=f5a9d4f89765a285c2d32b9acdf99bae33dc76ec https://github.com/charlesvestal/fm1-base.git build/fm1-base
git -C build/fm1-base submodule update --init bsp
python -B tools/firmware.py --host --fetch
```

For a development package, retrieve the three SDK inputs separately. The two revisions printed below must both be `d179b4484759423312073f5fbb232501aa491047`. The builder verifies the file hashes and fetches the pinned Pi32v2 LLVM toolchain on the first run.

```powershell
git clone --filter=blob:none --no-checkout --no-recurse-submodules --depth 1 --branch AC79NN_SDK_V1.2.1_2023-12-13 https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git build/baseline-sdk
git -C build/baseline-sdk rev-parse HEAD 'refs/tags/AC79NN_SDK_V1.2.1_2023-12-13^{}'
git -C build/baseline-sdk cat-file -s HEAD:cpu/wl82/tools/cfg/eq_cfg_hw.bin
git -C build/baseline-sdk cat-file -s HEAD:cpu/wl82/tools/uboot.boot
git -C build/baseline-sdk cat-file -s HEAD:cpu/wl82/tools/cfg_tool.bin
git -C build/baseline-sdk restore --source=d179b4484759423312073f5fbb232501aa491047 --worktree -- cpu/wl82/tools/uboot.boot cpu/wl82/tools/cfg_tool.bin cpu/wl82/tools/cfg/eq_cfg_hw.bin
python -B tools/baseline.py check
python -B tools/firmware.py --candidate --fetch
python -B tools/firmware.py --candidate
```

The second build checks byte identity. Find `AMASS-20-dev.fwsc`, `manifest.json` and `SHA256SUMS` under `build/candidates/<commit-prefix>/`. The builder checks the application and loader against the package. No device connection is required.

### Signed firmware and Hub updates

The [release workflow](.github/workflows/release.yml) uses [fm1-build v1](https://github.com/zvenson/fm1-build) on Ubuntu x86-64 with Python 3.12, Pillow 13.0.0, the AC79 SDK and the Linux version of the same pinned LLVM compiler. Both platforms use the original Windows-style source label for reproducibility.

1. Build and test a candidate. Record the approved `vX.Y.Z` tag and package SHA-256 in [release.json](release.json) and update [release notes](docs/RELEASE_NOTES.md).
2. Push to `main`. **Signed firmware** builds twice, tests and attests a preview in Actions. Check that the preview matches the expected package before tagging.
3. Push the matching version tag at the approved commit. The workflow uploads the firmware, notices and checksums to a draft, verifies the downloaded files and tag-specific provenance, then publishes a prerelease. A new tag must match the release plan. The Firmware Hub follows published releases automatically, including prereleases.

Verify a download with `gh attestation verify AMASS-20-v1.3.fwsc --repo krachmaninoff/amass-20 --signer-workflow zvenson/fm1-build/.github/workflows/build.yml --source-ref refs/tags/v1.3`. An attestation establishes build provenance, not hardware compatibility.

### Tests

With the base checkout above, uv and Node.js 26:

```powershell
python tools/check.py
python tools/check.py fm1
python -B tests/staging.py
python -B tests/loader.py
python -B tests/pot_fit.py -v
python tools/play.py --test
uv run --no-project --with pillow==13.0.0 python -B tools/card.py --check
```

After building the Web Player, run `node tests/companion.mjs`. For the offline installation plan, check out [M-Flasher](https://github.com/jvitkauskas/m-flasher) at `018e3de02f7395f576a5b49f183102e045d09535` and run `node tests/mflasher.mjs <path-to-fwsc> <m-flasher-checkout>`. `tests/package.py` uses the unmodified upstream USB template generated by `python -B tools/baseline.py target --fetch`; that template is not AMASS-20.

## Credits and licence

AMASS-20 by **krachmaninoff**. Original code, panel artwork and synthesized presets are available under the [Mozilla Public License 2.0](LICENSE). Built on [fm1-base](https://github.com/charlesvestal/fm1-base) and the [Felucca BSP](https://github.com/hugelton/felucca-bsp). See [third-party notices](THIRD_PARTY.md) for the platform, fonts and SDK. SDK binaries are fetched separately at build time. Keep the notices archive with the firmware when sharing it.

Independent project. No affiliation with Korg or M-VAVE.
