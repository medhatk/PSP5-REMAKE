## What's New in PSP5 REMAKE __VERSION__

- **Customization Settings (`Settings → Customization`):** Added a dedicated Customization category to tailor the launcher:
  - **Top Bar Tabs & Media Sections:** Show or hide `Apps`, `Library`, and `Media` tabs, and choose which cards (`Music`, `Pictures`, `Videos`) appear in Media.
  - **Button Shortcuts:** Remap home-screen actions for `△` (Search / Settings / Off), `START` (Quick Settings / Launch / Off), and `SELECT` (Categories / Music).
  - **Launch Confirmation:** Toggle the confirmation popup before launching games and apps.
  - **Backdrop Effects & Reduce Motion:** Toggle backdrop `Waves` and `Watermark`, or enable `Reduce Motion` to speed up/skip UI transitions and animations.
  - **UI Sound Volume:** Adjust interface sound volume from `Off` to `100%` in 10% steps.
- **Auto Standby (`Settings → Power and USB → Auto Standby`):** Automatically enter Standby Screen after `1 min`, `3 min`, or `5 min` of inactivity.
- **Standby Screen Pocket Mode & Sleep Timer:**
  - **Screen-Off (Pocket) Mode (`SELECT` or Power menu):** Turns off the screen while keeping music playback, Sleep Timer, and blind controls active (`×` Play/Pause, `←/→` or `L/R` skip tracks, `↑/↓` volume; `HOME` / `SELECT` / `△` wakes).
  - **Sleep Timer (`△` Power menu):** Cycle `15m`, `30m`, or `60m` with a top-left countdown badge that automatically pauses music and puts the PSP to sleep when finished.
  - **Standby Controls & Visuals:** Hold `←/→` to seek, `□` to toggle Shuffle, `↑/↓` for volume, `L/R` for brightness, full-screen dimmed album art backdrop, charging progress bar and top halo, auto-dim by 1 brightness step on entry, and auto-hiding bottom hints after 5s idle.

## Improvements

- **Scrollable Settings Sidebar:** Added smooth scrolling and inline active counts (`X / 4` tabs, `X / 3` media sections), and moved interface options (`All games`, `Hide duplicates`, `Game previews`, `Battery`, `Startup screen`) under `Customization`.
- **Standby Efficiency & Formatting:** Cached battery/clock polling in Standby and respected configured Date Format, 12h/24h time, DST offset, and Battery time-left display.
- **Dynamic Hints & Tab Visibility:** Footer button hints, L/R navigation, and game options automatically adapt to hidden tabs and custom button shortcuts.
- **Localization:** Added translations across all 10 supported languages for all new Customization, Shortcut, Auto Standby, and Sleep Timer strings.

## Fixes

- **Compact `VBOOT.PBP` Memory Footprint:** Lazily allocated Settings category/subpage buffers to keep the PRX `.bss` footprint smaller when running as ARK's Custom Launcher.
- **Standby Unlock with Control Center Off:** Fixed `HOME` unlocking Standby Screen even when Control Center is disabled in Settings.
- **Displayed Version Number:** Updated the version shown in `Settings → PSP5 REMAKE` and `About PSP` to `__VERSION__`.
