<div align="center">

# PSP5 REMAKE

> **Note:** PSP5 REMAKE is a fork of [psp5](https://github.com/08Weber/psp5) by **08Weber**, who built the original launcher. This fork develops and improves on his work and takes the necessary fixes and improvements from upstream as they land. All credit for the original project goes to him. Both projects are licensed under GPL-3.0.

**A modern game launcher for the PSP, built for ARK-4 and ARK-5.**

**English** · [العربية](README.ar.md)

<p align="center">
  <a href="https://github.com/medhatk/PSP5-REMAKE/releases/latest"><img alt="Release" src="https://img.shields.io/github/v/release/medhatk/PSP5-REMAKE?style=for-the-badge&label=Release&color=7F52FF"></a>
  <a href="https://github.com/medhatk/PSP5-REMAKE/releases"><img alt="Downloads" src="https://img.shields.io/github/downloads/medhatk/PSP5-REMAKE/total?style=for-the-badge&label=Downloads&color=2ea44f"></a>
  <a href="LICENSE"><img alt="License" src="https://img.shields.io/github/license/medhatk/PSP5-REMAKE?style=for-the-badge&label=License&color=blue"></a>
  <a href="INSTALL.md"><img alt="Platform" src="https://img.shields.io/badge/Platform-PSP--1000%20%7C%202000%20%7C%203000%20%7C%20Go-003791?style=for-the-badge"></a>
  <a href="Makefile"><img alt="Language" src="https://img.shields.io/badge/C-pspdev%20%2B%20psp--cfw--sdk-A8B9CC?style=for-the-badge&logo=c&logoColor=white"></a>
  <a href="https://github.com/medhatk/PSP5-REMAKE/stargazers"><img alt="Stars" src="https://img.shields.io/github/stars/medhatk/PSP5-REMAKE?style=for-the-badge&label=Stars&color=yellow"></a>
</p>

[Download](https://github.com/medhatk/PSP5-REMAKE/releases/latest) · [Install guide](INSTALL.md) · [Build from source](#build-from-source) · [Issues](https://github.com/medhatk/PSP5-REMAKE/issues) · [License](#license)

</div>

---

**PSP5 REMAKE** is a homebrew game launcher for the Sony PSP, written in C and built on the ARK-4 and ARK-5 custom firmware. It is a fork of [psp5 by 08Weber](https://github.com/08Weber/psp5) and keeps that project's PS5-inspired layout, then adds an Apps tab, a Media hub with a hardware-decoded MP4 player, a file manager, categories, a standby screen, an in-game HOME menu and a much deeper settings section.

It is designed for the PSP's 480x272 screen and runs on the PSP-1000, PSP-2000, PSP-3000, E1000 Street and PSP Go. You can run it as a normal homebrew app, or set it as ARK's Custom Launcher so the console boots straight into it. Installation is in [INSTALL.md](INSTALL.md).

PSP5 REMAKE is an unofficial fan project. The interface is original work and is not affiliated with Sony.

---

## Screenshots

<p align="center">
  <img src="docs/screenshots/games.png" width="49%" alt="Games">
  <img src="docs/screenshots/apps.png" width="49%" alt="Apps">
</p>
<p align="center">
  <img src="docs/screenshots/library.png" width="49%" alt="Library">
  <img src="docs/screenshots/media.png" width="49%" alt="Media">
</p>
<p align="center">
  <img src="docs/screenshots/music.png" width="49%" alt="Music">
  <img src="docs/screenshots/settings.png" width="49%" alt="Settings">
</p>
<p align="center">
  <img src="docs/screenshots/control-center.png" width="49%" alt="Control Center">
  <img src="docs/screenshots/standby.png" width="49%" alt="Standby Screen">
</p>

> These screenshots were captured in PPSSPP with generated sample games, apps, music and pictures. The Console Information screen uses simulated details and its MAC address is masked. Compatibility and playback should still be checked on real hardware.

---

## Features

- **Startup screen:** A white **PSP** wordmark over an animated cyan-to-cobalt dust wave with floating bokeh sparks on black, plus a soft synthesized sound. Games and apps are scanned in the background while it plays, so it goes straight into the launcher with no separate loading screen. It plays on boot and when the console wakes from sleep, not when you come back from a game. Any button skips it once scanning finishes, and it can be turned off in settings.
- **Four tabs:** **Games**, **Apps**, **Library** and **Media**, switched with **L** and **R**. The Now Playing pill, battery indicator and clock stay visible in the shared top bar.
- **Games:** Pinned and recently played games in one row, with the selected title shown large inside a thin light frame and its artwork fading in behind everything. A UMD in the drive appears first and updates as soon as you insert or remove a disc. Press Square to pin a game to the front or to Move your pinned games into your own order, or turn on *Settings → Customization → All games on Games screen* to see every game in the row. Press Square on any game for its Information (file size, folder size, DISC ID, version and last played time), to manage its Saved Data, or to Delete an ISO/CSO/ZSO/DAX game file with a confirmation prompt.
- **Library:** Everything you own in one grid: PSP games (ISO, CSO, ZSO and DAX), PSN and PS1 titles and homebrew. Press Square to pin a game to the Games row, or sort by name or by what you added most recently.
- **Apps:** Homebrew applications and utilities get their own tab, with the same card layout, background artwork and options as Games, so your game list stays clean.
- **Media hub:** Three cards for Music, Pictures and Videos.
  - **Music:** Opens on an album and folder cover grid for MP3, M4A and M4B (AAC) files in `ms0:/MUSIC`, and `ef0:/MUSIC` on the PSP Go, including sub-folders. It keeps playing in the background while you browse your games. SELECT switches between Albums and Folders, Triangle toggles the track list with cover thumbnails, and Right past the grid focuses the Now Playing card to play, pause, skip or hold to seek. Artwork comes from embedded tags or `cover.jpg` / `folder.jpg`.
  - **Pictures:** Browse JPEG, PNG, BMP, TIFF and GIF images (including animated GIF playback) from `PICTURE`, `PSP/PHOTO` or `PSP/SCREENSHOT` grouped by folder cards with image counts and `ms0:`/`ef0:` storage tags. Cross opens a folder or views an image full screen, Left/Right and L/R step through images inside that folder, Circle goes back one level, and Cross in full screen sets the picture as your wallpaper.
  - **Videos:** A hardware-accelerated MP4 player. Standard MP4 files in `VIDEO`, `PSP/VIDEO` or `MP_ROOT` are decoded on the PSP with H.264 (AVC) through the Media Engine and AAC audio, with RGB565 output. It remembers where you stopped and offers to resume, and Left and Right seek by 10 seconds. UMD Video ISOs in `ISO/VIDEO` and physical UMD Video discs are detected, and selecting one asks for confirmation before mounting the ISO through ARK and handing you over to the XMB to start the movie.
- **Search:** An on-screen keyboard on the left and matching games on the right, updating as you type.
- **Game launching:** Cross starts a game the same way ARK's own menu does, so updates, patched ISOs and PS1 titles all work. PSP5 REMAKE shuts itself down completely before a game starts, so the game gets the whole console.
- **Settings:** Laid out like the PS5 settings pages with a scrollable sidebar. A **Customization** category shows or hides top-bar tabs and media sections, remaps the Triangle, START and SELECT shortcuts, and toggles Launch Confirmation, the charging animation, the in-game HOME menu, Reduce Motion, backdrop effects (Waves, Watermark or Off), UI sound volume and **Custom UI Sounds** (override built-in UI sound effects with `.wav` files in `PSP5/sounds/`). **System** covers brightness, volume, the Cross/Circle confirm assignment, language, date and time format, 12/24-hour clock, the Daylight Saving offset, a full Console Information page (model, nickname, ARK version, MAC address, free RAM, battery health, temperature and voltage), ARK's own CFW options and plugin toggles. **Power and USB** handles USB mode, file manager, Auto Standby, PSP Go **Standby on slider close**, screen off, auto sleep, restart, shutdown, exit to XMB and the recovery menu.
- **Themes:** *Settings → Theme* has the PS5 console cover colours (Midnight Black, Cosmic Red, Nova Pink, Starlight Blue, Galactic Purple, Volcanic Red, Cobalt Blue, Sterling Silver and the Chroma colours), the PlayStation 30th Anniversary classic grey theme and the 30th Anniversary Dark theme, and the look of the PS1, PS2, PS3 and PS4. Highlight a theme to preview it and press Cross to apply. You can also turn the background game art off so the theme stays visible, or set a wallpaper from any JPEG, PNG or BMP in `PICTURE`.
- **Languages:** PSP5 REMAKE follows the console's system language: English, German, French, Spanish, Italian, Dutch, Portuguese, Russian and Japanese. Swedish is included as well and can be picked under *Settings → System → Language*, since the PSP itself does not offer it.
- **Control Center:** HOME opens a PS5-style panel with music playback, screenshot, sleep, the Standby Screen, USB, the file manager, settings, the XMB, restart and power off. *Settings → Power and USB* can also trigger Auto Standby after 1, 3 or 5 minutes, enter Standby when closing the PSP Go display slider (*Standby on slider close*), turn the screen off, or put the console to sleep after inactivity.
- **Standby Screen:** An always-on clock with the date, a charging progress halo, dimmed album art in the background, auto-dimmed brightness that is restored on exit, and full media controls. SELECT switches to Pocket mode, which turns the display off while keeping music, volume and timer controls active, and Triangle opens a power menu with Screen Off, Sleep, Shut down and a 15, 30 or 60 minute sleep timer.
- **File manager:** Browse `ms0:` and `ef0:`, mark files with Square, and copy, move, rename, delete or create folders from the Triangle menu. JPEG, PNG and BMP files can be previewed and set as wallpaper. Conflicts can be resolved with Replace, Merge, Skip or Auto-rename, with an Apply to all option. Transfers show progress and can be cancelled, and deletes confirm first.
- **Categories:** Put games in folders under `ISO/` or `PSP/GAME/` and press SELECT to pick one, for example `ISO/Racing` or `PSP/GAME/GBA`. A `bg.png` in the folder is shown behind it in the picker, the active category appears in the tab name, and the `g_`, `s_` and `CAT_` prefixes used by category plugins are supported and cleaned up in the display.
- **In-game HOME menu:** An optional kernel plugin (`PSP5/psp5_home.prx`) that registers itself under ARK's `game` runlevel in `PLUGINS.TXT`, with no `flash0` writes. Pressing HOME inside a PSP game or homebrew freezes the game threads, mutes hardware audio and shows a card styled after your active theme, with Resume Game, Exit to PSP5, Quit Game, live brightness control and live master volume control.
- **Game previews:** Turn on *Settings → Customization → Game previews* and a game's `ICON1.PMF` video plays inside its tile while `SND0.AT3` plays in the background, for games that ship them. Off by default.
- **Volume and charging feedback:** Pressing the volume buttons slides in a PS5-style bar at the top, and plugging in a charger shows a centered halo animation with a sweeping battery ring, a lightning bolt and a synthesized chime. Both respect Reduce Motion and can be toggled in settings.
- **It stays quick:** Only the tiles near your selection are loaded, in the background, and all artwork is cached as ready-made textures, so after the first start it opens almost instantly.
- **It stays safe:** PSP5 REMAKE never writes to `flash0`, and holding SELECT while the console boots always lands you back in the normal XMB. If a start does not finish, the next start is a safe start without the startup screen, music and UMD, and if that fails too it sends the console to the XMB.

---

## Download & Install

You need a PSP with **ARK-4 or ARK-5** and a USB cable. Not sure which ARK you have? Press **SELECT** in the XMB and read the ARK menu: it shows *ARK 4.x* or *ARK 5.x*.

| Your PSP | Download this file from [Releases](https://github.com/medhatk/PSP5-REMAKE/releases/latest) |
| :--- | :--- |
| PSP-1000, 2000, 3000 or E1000 Street with **ARK-5** | `psp5-remake-vX.Y.Z-ARK5.zip` |
| PSP-1000, 2000, 3000 or E1000 Street with **ARK-4** | `psp5-remake-vX.Y.Z-ARK4.zip` |
| **PSP Go** with **ARK-5** | `psp5-remake-vX.Y.Z-PSPGo-ARK5.zip` |
| **PSP Go** with **ARK-4** | `psp5-remake-vX.Y.Z-PSPGo-ARK4.zip` |

Unzip the file, then:

1. On the PSP, open *Settings → USB Connection* and plug in the cable. The console appears as a drive on your computer.
2. Copy the **`PSP` folder** from the zip onto that drive and agree to merge folders.
3. Eject the drive, unplug the cable, and start **PSP5 REMAKE** from *Game → Memory Stick → PSP5 REMAKE*, or *Game → System Storage → PSP5 REMAKE* on a PSP Go.

The first start takes a moment while it finds your games. After that it opens fast.

**Optional: replace ARK's Custom Launcher.** Copy `VBOOT.PBP` from the zip's `ARK_LAUNCHER` folder into `PSP/SAVEDATA/ARK_01234/`, renaming the `VBOOT.PBP` already there to `VBOOT_ARKMENU.PBP` first so ARK's own menu stays as a backup. Then open Settings, go to *System* and turn on *Boot into PSP5 REMAKE*, and restart. To get back to the XMB later, open Settings → *Power and USB* → *Exit to XMB*.

**Where your games go:**

| What | Folder |
| :--- | :--- |
| PSP games (`.iso`, `.cso`, `.zso`, `.dax`) | `ISO` |
| Homebrew, PSN and PS1 games | `PSP/GAME` |
| Music (`.mp3`, `.m4a`, `.m4b`) | `MUSIC`, sub-folders are fine |
| MP4 videos | `VIDEO`, `PSP/VIDEO` or `MP_ROOT` |
| Pictures (`.jpg`, `.jpeg`, `.png`, `.bmp`, `.gif`, `.tif`, `.tiff`) | `PICTURE`, `PSP/PHOTO` or `PSP/SCREENSHOT` |
| UMD Video movies (`.iso`) | `ISO/VIDEO` |

On a PSP Go, PSP5 REMAKE looks in both the internal storage and a Memory Stick Micro. Full details, updating, covers and troubleshooting are in [INSTALL.md](INSTALL.md).

---

## Controls

| Button | Action |
| :--- | :--- |
| Left / Right, analog stick | Move between games. Hold to move faster. |
| Up / Down | Move between rows in the Library |
| L / R | Switch between Games, Apps, Library and Media |
| Cross | Start the selected game or open the selected media |
| Circle | Back |
| Square | Options: pin, move, sort, Information, Saved Data, Delete (ISO/CSO/ZSO/DAX), shuffle in Music, delete a letter in Search |
| Triangle | Search by default (remappable), track list in Music, power menu in Standby |
| START | Quick Settings by default (remappable) |
| SELECT | Categories by default (remappable), Albums and Folders in Music, Pocket mode in Standby |
| HOME | Control Center, or the in-game HOME menu when enabled |
| Note button, or L + R + START | Screenshot, saved as PNG in `PICTURE/PSP5` |

If something goes wrong, hold **SELECT** while the console boots to land in the normal XMB. **L + R + START + Down** always quits a running game; that one is built into ARK.

---

## Build from Source

PSP5 REMAKE is written in C and built with the [pspdev](https://github.com/pspdev/pspdev) toolchain plus [psp-cfw-sdk](https://github.com/pspdev/psp-cfw-sdk), which provides ARK's headers and libraries.

```sh
make
```

That produces the ARK-5 build. For the ARK-4 build:

```sh
make ARK=4
```

On Windows the project is built inside WSL: `tools/setup-wsl.sh` installs the toolchain and `tools/build.sh` builds `dist/PSP/GAME/PSP5/EBOOT.PBP`. `tools/build.sh ark4` does the same for ARK-4, and both builds also run on the PSP Go. A GitHub Actions workflow (`.github/workflows/build.yml`) builds the project on every push.

---

## Tech Stack

| Layer | Technology |
| :--- | :--- |
| **Language** | C, built as a PRX for firmware 6.60 |
| **Toolchain** | [pspdev](https://github.com/pspdev/pspdev) and [psp-cfw-sdk](https://github.com/pspdev/psp-cfw-sdk) |
| **Platform** | ARK-4 and ARK-5, through `psp-cfw-sdk` and ARK's own configuration files |
| **Graphics** | PSP GU through `libgu`, with generated textures and vector-drawn UI |
| **Audio** | `pspmp3`, `pspaudiocodec`, `pspatrac3`, built-in UI sounds with custom `.wav` overrides in `PSP5/sounds/` |
| **Video** | H.264 decoding through the Media Engine, AAC audio, MP4 container parsing |
| **Libraries** | intraFont, libpng, libjpeg, libcisoread, LZ4, zlib |
| **Output** | `EBOOT.PBP` with icon and background art from `res/` |

---

## Compatibility

- **Models:** PSP-1000, PSP-2000, PSP-3000, E1000 Street and PSP Go, with ARK-4 or ARK-5.
- **PSP Go:** Builds are available, but operation has not been verified on real PSP Go hardware.
- **PS Vita:** Not supported.
- Available settings depend on the model and the ARK version. For example, the PSP-1000 has no extra memory or USB charging, and ARK-4 exposes fewer CPU speed choices.
- Compatibility across every model, ARK version and feature combination has not been tested. Include your exact PSP model and ARK version in compatibility reports.

---

## Credits

- [psp5 by 08Weber](https://github.com/08Weber/psp5): the project PSP5 REMAKE is forked from.
- [psp5-authentic](https://github.com/xioonae/psp5-authentic): reference and inspiration for several features.
- The [ARK-5](https://github.com/PSP-Arkfive) and [ARK-4](https://github.com/PSP-Archive/ARK-4) teams: games are started and settings stored the same way arkMenu does it, and ARK's libraries are used through psp-cfw-sdk.
- [pspdev](https://github.com/pspdev) for the toolchain, PSPSDK and packages.
- intraFont, libpng, zlib, LZ4 and libcisoread.

---

## License

Released under the **GNU General Public License v3.0**. See [`LICENSE`](LICENSE).

PSP5 REMAKE is an unofficial fan project by [medhatk](https://github.com/medhatk), based on psp5 by 08Weber. It is not affiliated with or endorsed by Sony Interactive Entertainment. "PSP", "PS5" and "PlayStation" are trademarks of Sony Interactive Entertainment Inc.

---

## Links & Contact

<p align="center">
  <a href="https://github.com/medhatk"><img alt="GitHub" src="https://img.shields.io/badge/GitHub-medhatk-181717?style=for-the-badge&logo=github&logoColor=white"></a>
  <a href="https://www.linkedin.com/in/medhat-karam"><img alt="LinkedIn" src="https://img.shields.io/badge/LinkedIn-Medhat%20Karam-0A66C2?style=for-the-badge&logo=linkedin&logoColor=white"></a>
  <a href="https://www.instagram.com/medhatkaram7.7/"><img alt="Instagram" src="https://img.shields.io/badge/Instagram-medhatkaram7.7-E4405F?style=for-the-badge&logo=instagram&logoColor=white"></a>
  <a href="https://www.facebook.com/medhat.karam.549/"><img alt="Facebook" src="https://img.shields.io/badge/Facebook-Medhat%20Karam-1877F2?style=for-the-badge&logo=facebook&logoColor=white"></a>
  <a href="https://portfolio-medhat-karam-qdsm.vercel.app"><img alt="Portfolio" src="https://img.shields.io/badge/Portfolio-Medhat%20Karam-000000?style=for-the-badge&logo=vercel&logoColor=white"></a>
  <a href="mailto:medhatkaram76@outlook.com"><img alt="Email" src="https://img.shields.io/badge/Email-medhatkaram76%40outlook.com-0078D4?style=for-the-badge&logo=microsoftoutlook&logoColor=white"></a>
</p>

## Support the Project

<p align="center">
  <a href="https://paypal.me/Medhtkaram"><img alt="Donate with PayPal" src="https://img.shields.io/badge/Donate-PayPal-00457C?style=for-the-badge&logo=paypal&logoColor=white"></a>
</p>

PSP5 REMAKE is free and open source. If you find it useful and want to support ongoing development, any donation makes a difference.
