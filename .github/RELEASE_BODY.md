## What's New in PSP5 REMAKE __VERSION__

This release is a comprehensive stability, safety, memory, and performance overhaul across the launcher, kernel HOME plugin, media/video engine, file manager, settings, and localization.

### Data Safety & Stability Fixes

- **Atomic plugin config writes:** `PLUGINS.TXT` is now saved atomically via temporary file + rename with a fallback path when `ARK_01234` is unavailable, preventing plugin list loss on power interruption.
- **Safer File Manager moves:** Fixed cross-device and conflict-rename moves (`Replace` / `Merge`) so source files are never deleted before the copy succeeds, and ensured read-only attributes are cleared across recursive deletes.
- **Concurrency & crash prevention:** Synchronized background icon loader view swaps, guarded music list rebuilds against mid-playback races, eliminated a Settings page use-after-free, fixed Search filter buffer bounds, and prevented crashes on empty/missing storage.
- **PSP Go fixes:** Corrected `ef0:` detection (case-insensitive), savedata paths, and ARK plugin/home config paths when launched from internal storage.
- **Video parser & decoder hardening:** Added strict bounds and overflow validation to the MP4, MPEG-PS, H.264, and AAC parsers/decoders, plus safer Media Engine boot/shutdown and playback teardown.

### In-Game HOME Plugin, Hardware & Memory Improvements

- **In-game HOME plugin (`psp5_home.prx`):** Hardened kernel thread freeze/resume safety, VRAM/framebuffer address validation, battery/AC detection, and reliable teardown across games and homebrew.
- **PSP-1000 RAM & resource efficiency:** Eliminated ~256 KB of unused per-selection `PIC0.PNG` texture decoding/I/O, prevented animated GIF / custom wallpaper memory leaks and peak allocation spikes, and protected the music cover LRU cache from evicting active-frame textures.
- **Sleep/Wake & audio reliability:** Fixed wake-from-sleep state recovery, audio channel cleanup, MP3/M4A seek edge cases (`O(1)` fixed-size M4A seek + 64-bit bounds checks), deterministic custom UI sound reload synchronization, and silent MP4 playback support.

### Standby Screen, Pictures, UX & Performance

- **Standby Screen & battery life:** Preserved manual L/R brightness adjustments during Standby, eliminated Pocket Mode display flash before Sleep/Shutdown, added a direct RTC clock fallback when the year is outside `1980..2043`, cleared seek state when opening the PSP Go slider, and throttled idle/darkened Standby redraws to save battery.
- **Pictures, GIF & TIFF viewer:** Fixed static single-frame GIFs triggering the animated-GIF cap notice, preserved the active picture/GIF when background media rescans finish, and hardened BMP mask extraction and TIFF multi-strip/mixed-depth decoding.
- **ISO delete, Settings & File Manager polish:** Cleaned up ISO delete modal animation and persisted metadata (`pins`, `order`, `played`, `tabs`) on removal, allowed filenames with consecutive dots (e.g. `Wait...What.iso`), removed duplicate USB Mode entry in Settings, gated ARK-only CFW toggles when ARK is absent, allowed HOME to exit Info/Savedata, and enabled CJK font loading in File Manager.
- **Faster video open & scan caching:** Removed the unnecessary 500 ms delay when opening videos while music is already stopped, and persisted `list.bin` cache updates after game deletions.

### Localization, Tooling & Cleanup

- **Localization fixes:** Fixed EN/NL top-bar tab width caching (preventing `"Bibliotheek"` truncation), localized `"Console Information"`, CPU `"Auto"`, `S_USB_USBNET`, and `S_STANDBY` across all 10 languages, and guarded UTF-8 wrapping against truncated sequences.
- **Tests, build & docs:** Repaired the host `m4a` unit tests, wired `home_vol` and `m4a` tests into GitHub Actions CI, linked automatic `home_plugin` rebuilds into `Makefile`, added `.dax` and `PSP/GAME/<category>/` support to `tools/covers.py`, updated `README.md` / `README.ar.md`, unified duplicated helpers into `src/util.c`, and removed dead code and tracked test artifacts.

### Install

1. Download the zip matching your PSP and ARK version (`ARK5` or `ARK4`, `PSPGo` for PSP-N1000).
2. Copy the `PSP` folder onto your memory stick (or internal storage on PSP Go) and merge folders.
3. Launch **PSP5 REMAKE** from Game → Memory Stick (or System Storage).
4. Optional — use as ARK's launcher: rename `PSP/SAVEDATA/ARK_01234/VBOOT.PBP` to `VBOOT_ARKMENU.PBP`, then copy `ARK_LAUNCHER/VBOOT.PBP` from the zip into `PSP/SAVEDATA/ARK_01234/`.

Full install guide: [INSTALL.md](https://github.com/medhatk/PSP5-REMAKE/blob/main/INSTALL.md).

- Note: PSP5 REMAKE is a fork of [08Weber's psp5](https://github.com/08Weber/psp5); all credit for the original project goes to him.
