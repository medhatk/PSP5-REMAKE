## What's New in PSP5 REMAKE __VERSION__

This release adds PSP Go slider standby, fixes in-game HOME menu volume handling, and brings custom UI sounds plus capped animated GIF playback to the image viewers.

### What's New

**Controls & Power**
- Added automatic Standby Screen entry when closing the PSP Go display slider, with a toggle in Settings → Power (`Standby on slider close`) (#14).
- Fixed volume control in the in-game HOME menu so it responds to both the D-pad and the hardware volume buttons without fighting re-mute (#15).

**Customization & Media**
- Added custom UI sound overrides from `<data_dir>/sounds/<name>.wav` with RIFF/WAVE PCM validation (8/16-bit, mono/stereo downmix, 8–48 kHz resampled to 44.1 kHz, chunk skipping, IMA ADPCM encoding, 512 KB / 2 s cap per sound, 1 MB / 5 s for `boot.wav`, 512 KB total pool), automatic one-time `README.txt` generation, and a read-only status list under Settings → Customize → Custom UI Sounds (#16).
- Added streaming animated GIF playback in both the Pictures tab and the File Manager image viewer (all four disposal methods, transparency, global/local color tables, interlacing, looping, and browser-style delay clamping with a 67 ms minimum). Enforces caps before decoding (`480×272` max, `2 MB` file max, `4 MB` working RAM max, `600` frames max) and falls back to the static first frame with an on-screen notice when exceeded (#16).

### Thanks

- [@Hammard13](https://github.com/Hammard13) — [#14](https://github.com/medhatk/PSP5-REMAKE/issues/14) led to PSP Go slider-close standby and its Settings toggle; [#16](https://github.com/medhatk/PSP5-REMAKE/issues/16) led to custom UI sounds and animated GIF viewer playback.
- [@BananaSplitGamer](https://github.com/BananaSplitGamer) — [#15](https://github.com/medhatk/PSP5-REMAKE/issues/15) led to fixing D-pad and hardware volume button handling in the in-game HOME menu.

### Not Included in This Release

Animated GIF custom backgrounds are deliberately left out for now: on a PSP-1000 (~17 MB usable heap shared with icons, covers, music, previews, and game art), caching 24 frames at 480×272 RGB565 takes ~6.1 MB permanently, while streaming decode costs ~1.5–3 MB RAM plus ~15–28 ms CPU per frame at 333 MHz (~22–42 ms at the default 222 MHz VSH clock).
It stays open as a separate request if real-hardware benchmarks from the GIF viewer show a viable path.

### Looking for Hardware Testers

Two changes still need confirmation on real hardware:
- **PSP Go:** confirm the display slider bit triggers Standby on close and wakes cleanly on open.
- **PSP-3000:** confirm the in-game HOME menu impose/volume behaviour with both the D-pad and hardware volume buttons.

If you test either, please report your PSP model, ARK version, and result on [#14](https://github.com/medhatk/PSP5-REMAKE/issues/14) or [#15](https://github.com/medhatk/PSP5-REMAKE/issues/15).

### Install

1. Download the zip matching your PSP and ARK version (`ARK5` or `ARK4`, `PSPGo` for PSP-N1000).
2. Copy the `PSP` folder onto your memory stick (or internal storage on PSP Go) and merge folders.
3. Launch **PSP5 REMAKE** from Game → Memory Stick (or System Storage).
4. Optional — use as ARK's launcher: rename `PSP/SAVEDATA/ARK_01234/VBOOT.PBP` to `VBOOT_ARKMENU.PBP`, then copy `ARK_LAUNCHER/VBOOT.PBP` from the zip into `PSP/SAVEDATA/ARK_01234/`.

Full install guide: [INSTALL.md](https://github.com/medhatk/PSP5-REMAKE/blob/main/INSTALL.md).

- Note: PSP5 REMAKE is a fork of [08Weber's psp5](https://github.com/08Weber/psp5); all credit for the original project goes to him.
