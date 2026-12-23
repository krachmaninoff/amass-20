# AMASS-20 · third-party software and notices

AMASS-20 is independent of Korg, M-VAVE and JieLi. The [project licence](LICENSE)
applies to the original source, artwork and synthesized presets. Dependencies
retain the licences and attributions below.

## Platform and update loader · MPL-2.0

The following source and modifications to it are subject to the
[Mozilla Public License, v. 2.0](LICENSE).

- **[fm1-base](https://github.com/charlesvestal/fm1-base/tree/f5a9d4f89765a285c2d32b9acdf99bae33dc76ec)**
  — Copyright (C) 2026 the fm1-base contributors. Charles Vestal's platform,
  including work from Leo Kuroshita's Felucca and contributions by Henri David:
  device runtime, graphics and system screens, input, storage, audio, TRS MIDI,
  announcements and build tools. See the [original NOTICE](licensing-notices/fm1-base-NOTICE.txt),
  [credits](https://github.com/charlesvestal/fm1-base/blob/f5a9d4f89765a285c2d32b9acdf99bae33dc76ec/CREDITS.md)
  and [licensing record](https://github.com/charlesvestal/fm1-base/blob/f5a9d4f89765a285c2d32b9acdf99bae33dc76ec/LICENSING.md).
- **[felucca-bsp](https://github.com/hugelton/felucca-bsp/tree/3b42718c7987da38df2fa1f74c78d764a286e0ab)**
  — Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments.
  Chip and board support, freestanding C routines, USB, flash, update entry
  and the source-built OTA loader. Additional 2026 credits include Charles
  Vestal (loader display), Drew Robinson (LCD initialization), Julius Vitkauskas
  (flash completion), Henri David / hdavid (loader bounds and USB audio options),
  Kerem Kilic / Ellic Studio (flash policy, USB device integration and sync),
  and Adrien Tibi / Recursive Field Instruments and Kerem Kilic (USB MIDI host).
  See the [original NOTICE](licensing-notices/felucca-bsp-NOTICE.txt) and
  [licensing record](https://github.com/hugelton/felucca-bsp/blob/3b42718c7987da38df2fa1f74c78d764a286e0ab/LICENSING.md).

The upstream records describe specific MPL permissions, including the Melodee
USB host port. They do not relicense separate GPL copies in Felucca or Melodee.
The complete NOTICE files describe their respective trees, including optional
radio components absent from this firmware. Their paths refer to those trees.

**Source for the modifications.** The [build procedure](README.md#build-from-source)
uses [pinned sources](tools/baseline.py) and [stages](tools/firmware.py)
these changes before compilation:

| Source relative to fm1-base | AMASS-20 change |
|---|---|
| `device/main_fm1.c` | Animate the splash during the 400 ms startup wait after boot chord handling. |
| `device/panel.c` | Validate stored controls and keep calibration changes session-only. |
| `device/storage.c` | Require authorization before writing a store sector. |
| `bsp/chip/ota.c` | Check ownership before OTA staging or cleanup. |
| `bsp/loader/loader.c`, `bsp/loader/ldr_core.c` | Guard flash operations by part ID and stop on rejection. |

The edits are in [guard_store.py](tools/guard_store.py), [staging.h](platform/loader/staging.h),
[guard_loader.py](tools/guard_loader.py) and [guard.h](platform/loader/guard.h).
Retain the original headers. The build leaves the modified sources in the printed
staging directory. When distributing binaries, provide corresponding covered
sources under MPL-2.0 and tell recipients where to obtain them.

## System font · SIL Open Font License 1.1

Barlow Semi Condensed 1.408 — Copyright 2017 The Barlow Project Authors
(https://github.com/jpt/barlow). fm1-base converts the fonts to bitmap tables;
the executable retains Bold and Medium. The font data, including the converted
glyphs, remains under the [Barlow copyright and full OFL](licensing-notices/Barlow-OFL.txt).
Include that file with every copy. The font cannot be sold on its own. The
OFL does not extend to documents merely rendered using the font.

## JieLi AC79 AIoT SDK · Apache-2.0 at repository root

Zhuhai Jieli Technology Co., Ltd. — [SDK revision d179b4484759423312073f5fbb232501aa491047](https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK/tree/d179b4484759423312073f5fbb232501aa491047).
The package carries `cpu/wl82/tools/uboot.boot` (SPL), `cpu/wl82/tools/cfg_tool.bin`
and `cpu/wl82/tools/cfg/eq_cfg_hw.bin` (configuration). fm1-base packages these
inputs in encoded form in `flash.bin`; the SPL is separate from the BSP OTA
loader. The upstream BSP notice's statement about files not distributed there
refers to the BSP repository, **not** to the `.fwsc`.

Both upstream licensing records classify these inputs under the
[Apache License, Version 2.0](licensing-notices/Apache-2.0.txt). Include that
text with the package, preserve applicable notices and prominently identify
modified files. The repository license alone does not establish file-specific
provenance or availability of source for these binaries. The SDK inputs are
fetched separately. The maker has confirmed redistribution of these three
components in the v1.0 package with the accompanying notices.

## Source and notices for v1.0

The [v1.0 source tree](https://github.com/krachmaninoff/amass-20/tree/v1.0)
contains the AMASS-20 sources, build scripts and pinned upstream references.
The release includes `AMASS-20-v1.0-notices.zip` with the licence texts,
upstream notices and the five modified platform files listed above. These
modified files are distributed under MPL-2.0. Keep this archive with the `.fwsc`.
