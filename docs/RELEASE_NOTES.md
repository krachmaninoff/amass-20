AMASS-20 for M-VAVE FM-1 | v1.1.1 prerelease

- The boot cable starts moving during display startup. The completed patch stays visible for an extra second. Play a note or touch a control to skip it.
- Cables cross over jack hardware while the labels stay readable, including in preset previews.
- [Printable controls and Glass Dice walkthrough](https://raw.githubusercontent.com/krachmaninoff/amass-20/v1.1.1/docs/AMASS-20-cheat-sheet.pdf)

This is the first automated, attested release. The application and loader are the same as the v1.1 source tag. The release build must match the locally verified v1.1 package byte for byte. Product: `FM-1_43000`.

**Testing:** The maker checked the new boot sequence on one FM-1 before the final hold and cable-layer changes. Those changes passed simulator tests. The final package has passed offline installation planning; physical validation of the final bytes and both flash revisions is incomplete.

Back up your device before updating. Use the normal firmware update procedure, never Flash Bootloader. See [installation and recovery](https://github.com/krachmaninoff/amass-20/blob/v1.1.1/README.md#installation). Keep the notices archive with the firmware.

[Source and build instructions](https://github.com/krachmaninoff/amass-20/tree/v1.1.1) · [MPL-2.0](https://github.com/krachmaninoff/amass-20/blob/v1.1.1/LICENSE) · [Third-party notices](https://github.com/krachmaninoff/amass-20/blob/v1.1.1/THIRD_PARTY.md)
