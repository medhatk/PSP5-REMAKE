# PSP5 REMAKE

**PSP5 REMAKE** is a PSP launcher fork by **medhatk**, based on [psp5 by 08Weber](https://github.com/08Weber/psp5).
It keeps the original project's PS5-inspired layout and adds a dedicated Apps tab, a Media hub, expanded system
settings, a file manager, a standby screen, and more. The launcher is designed for the PSP's 480×272 display.

Run it as homebrew or optionally configure it as ARK's custom launcher. PSP5 REMAKE supports **ARK-4 and ARK-5**;
see [INSTALL.md](INSTALL.md) for installation and hardware compatibility notes.

PSP5 REMAKE is an unofficial fan project. Its interface is original work and is not affiliated with Sony.

Support development: https://paypal.me/Medhtkaram

## Screenshots

These screenshots show the current UI in PPSSPP using generated sample games, apps, music, pictures, and saved data.
The Console Information screen uses simulated PSP details, and its MAC address is masked. Sample content is for
demonstration; compatibility and playback should still be checked on real PSP hardware.

| Games | Apps |
|---|---|
| <img src="docs/screenshots/games.png" width="480" alt="Games tab"> | <img src="docs/screenshots/apps.png" width="480" alt="Apps tab"> |

| Library | Media |
|---|---|
| <img src="docs/screenshots/library.png" width="480" alt="Game and app library"> | <img src="docs/screenshots/media.png" width="480" alt="Media hub"> |

| Music | Pictures |
|---|---|
| <img src="docs/screenshots/music.png" width="480" alt="Music album cover grid with Now playing card"> | <img src="docs/screenshots/pictures.png" width="480" alt="Picture browser and preview"> |

| Music Tracks | Music Folders |
|---|---|
| <img src="docs/screenshots/music-albums.png" width="480" alt="Music track list with mini cover thumbnails"> | <img src="docs/screenshots/music-folders.png" width="480" alt="Music folder cover grid"> |

| Settings |
|---|
| <img src="docs/screenshots/settings.png" width="480" alt="Settings screen"> |

| Control Center | Standby Screen |
|---|---|
| <img src="docs/screenshots/control-center.png" width="480" alt="Control Center sidebar with File manager selected"> | <img src="docs/screenshots/standby.png" width="480" alt="Standby Screen clock and battery"> |

| File Manager | Games Categories |
|---|---|
| <img src="docs/screenshots/file-manager.png" width="480" alt="File Manager at the Memory Stick root"> | <img src="docs/screenshots/categories.png" width="480" alt="Games tab filtered to the Racing category"> |

| Category Picker | Saved Data Manager |
|---|---|
| <img src="docs/screenshots/category-picker.png" width="480" alt="Games category picker"> | <img src="docs/screenshots/savedata.png" width="480" alt="Saved Data Manager with sample saves"> |

| Saved Data Details | Console Information |
|---|---|
| <img src="docs/screenshots/savedata-details.png" width="480" alt="Saved data details and protected status"> | <img src="docs/screenshots/console-information.png" width="480" alt="Console Information with MAC address masked"> |

## What it does

PSP5 REMAKE starts with a unified animated startup screen: a crisp white **PSP** wordmark over an animated cyan-to-cobalt
swirling dust wave and floating bokeh sparks on black – with a soft, airy sound underneath. Games and apps are scanned
silently in the background while the animation plays, so it transitions straight into the launcher with no separate
loading screen or black pause. It plays when the PSP starts and when it wakes up from sleep, but not when you come
back from a game. Any button skips it (once scanning completes), and you can turn it off in settings. Everything is
drawn and synthesized in code – no borrowed logos or sounds.

The top bar has four main tabs: **Games**, **Apps**, **Library**, and **Media**. **L** and **R** switch between
them. Music, Pictures, and Videos are cards inside the Media hub; the Now Playing pill, battery indicator, and
clock remain visible in the shared top bar.

**Games** shows your pinned games and the ones you played most recently in a row. The selected one is large with
a thin light frame around it, and its artwork fades in behind everything. A UMD in the drive shows up first, and it
appears or disappears as soon as you put a disc in or take it out. Press □ on a game to *Pin to front* so it always
stays in the row, and *Move* to put your pinned games in your own order. Want every game in the row?
Turn on *Settings → Customization → All games on Games screen* (then *Move* works on every game). Press □ on any game
to also view **Information** (file size, folder size calculated in background, DISC ID, version, and last played time)
or manage its **Saved Data**. The last tile opens the **Game Library**: everything you have – PSP games (ISO, CSO, ZSO and
DAX), PSN and PS1 titles and homebrew – in a grid that's easy to scan through. Press □ there to pin a game to the
Games row or to sort by name or by what you added most recently. Home-screen shortcuts for **△** (default: Search),
**START** (default: Quick Settings), and **SELECT** (default: Categories) can be remapped under *Settings → Customization → Button Shortcuts*.

**Apps** gives your homebrew applications and utilities their own dedicated tab alongside Games, keeping your game
lists clean while maintaining the same PS5 card layout, background artwork, and options.

**Media** acts as a unified media hub with three dedicated cards:

- **Music**, like the music player in the XMB: it opens directly on an **album/folder cover grid** for MP3, M4A, and
  M4B (AAC) files in `ms0:/MUSIC` (and `ef0:/MUSIC` on the PSP Go, including sub-folders), and keeps playing in the
  background while you browse your games. **SELECT** switches between **Albums** and **Folders** views, △ toggles the
  track list (with cover thumbnails per row), and pressing → past the grid focuses the **Now playing** card to
  play/pause, skip tracks, or hold ← / → to seek. Artwork is loaded from embedded tags or `cover.jpg` / `folder.jpg`
  in the album folder.
- **Pictures**: your JPEG, PNG, and BMP pictures in `PICTURE`, `PSP/PHOTO`, or `PSP/SCREENSHOT`, with instant card
  previews. Press ✕ to view a picture full screen (← → to flip
  through them, and ✕ again to set the picture as your wallpaper).
- **Videos**: a built-in hardware-accelerated **MP4 Video Player**. Standard MP4 files in `VIDEO`, `PSP/VIDEO`, or
  `MP_ROOT` are decoded on the PSP using H.264 (AVC) decoding via the Media Engine (ME) and AAC audio, with smooth
  RGB565 display output. It remembers where you left off and offers to resume playback, supports 10-second seeking
  with ← / →, and coordinates audio leases with background music.
  - *Compatibility & constraints:* The player supports standard MP4 container files encoded with H.264 video and AAC audio
    within PSP hardware limits (PSP-compatible resolutions such as 480×272). Standalone PMF video playback in the dedicated
    video player is not supported (PMF remains exclusively for game card animated icon previews, `ICON1.PMF`).
  - *UMD Video movies:* Movies in `ISO/VIDEO` and physical UMD Video discs are detected in the Video section. Selecting
    a UMD Video ISO prompts for confirmation, mounts the ISO through ARK, and smoothly redirects to the XMB where you
    start movie playback from the XMB Video column.

**Search** has an on-screen keyboard on the left and the matching games on the right. They update as you type.

Pressing ✕ starts the game the same way ARK's own menu does, so updates, patched ISOs and
PS1 games all work (you can toggle the pre-launch confirmation dialog or map START to launch in *Settings → Customization*). Before a game launches psp5 shuts itself down completely and frees all of its memory,
so the game gets the whole PSP.

**Settings** is laid out like the PS5's settings pages with a scrollable category sidebar. Alongside **PSP5 REMAKE** and **Theme**, a dedicated **Customization** category lets you show or hide top-bar tabs (**Apps**, **Library**, **Media**), toggle individual **Media Sections** (**Music**, **Pictures**, **Videos**), remap **Button Shortcuts** (`△`, `START`, `SELECT`), toggle **Launch Confirmation**, **Charging animation**, **In-Game HOME Menu**, and **Reduce Motion**, configure **Backdrop Effects** (*Waves*, *Watermark*, or *Off*), and adjust **UI Sound Volume** (`Off` to `100%`). From **System** you can adjust screen
brightness, sound volume, Cross/Circle confirm button assignment, USB mode, Date & Time display format, 12-hour/24-hour
clock selection, Daylight Saving offset, and a full System Information page with PSP model, nickname, ARK version, MAC address,
free RAM, and battery health/temperature/voltage; you can also change ARK's CFW options (CPU speed, extra memory, caches,
USB charging and so on), turn plugins on and off, set **Auto Standby**, restart, shut down, jump to the XMB or open ARK's recovery menu.

A few other things I cared about:

- **It's quick.** Only the tiles near your selection are loaded, in the background, and all artwork is cached
  as small ready-made textures, so after the first start it opens almost instantly.
- **It has sounds.** Soft ticks when you move around, a swipe between tabs and a little chord when a game
  starts. I synthesize them in code, so there are no audio files – you can listen to them in
  [`docs/sounds/`](docs/sounds), adjust their level under *Settings → Customization → UI Sound Volume*, or turn them off in settings.
- **It speaks your language.** psp5 follows the PSP's system language: English, German, French, Spanish,
  Italian, Dutch, Portuguese, Russian and Japanese. Swedish is there too – the PSP itself doesn't offer
  Swedish, so you pick it under *Settings → PSP5 REMAKE → Language*.
- **It has themes.** *Settings → Theme* has the colours of the PS5 console covers (Midnight Black, Cosmic Red,
  Nova Pink, Starlight Blue, Galactic Purple, Volcanic Red, Cobalt Blue, Sterling Silver and the Chroma
  colours), the **PlayStation 30th Anniversary** classic grey theme and **30th Anniversary Dark** theme (matte charcoal
  surfaces, turquoise LED accents, and dedicated backdrops), and – like the PS5's own *Appearance* setting – the look of the PS1,
  four-colour PlayStation button symbols, and – like the PS5's own *Appearance* setting – the look of the PS1,
  PS2, PS3 and PS4: the grey console with its button symbols, the dark towers and glowing orbs, the XMB wave and
  the blue PS4 waves.
  Highlight a theme to preview it and press ✕ to use it. You can also turn the game art in the background off,
  so the theme is always visible – or pick a **wallpaper** of your own: any JPEG, PNG, or BMP in `PICTURE` (the
  XMB's Photo folder) under *Settings → Theme → Wallpaper*.
- **It can preview games like the XMB.** Turn on *Settings → Customization → Game previews*, and when you rest on a
  game its short video (ICON1.PMF) plays inside the tile and its music (SND0.AT3) plays in the background –
  for games that have them. It's off by default.
- **It keeps the list tidy.** The same game twice (same game ID and title, for example as both ISO and CSO)
  shows up once; turn *Hide duplicates* off in *Settings → Customization* to see every copy. Square PSP minis icons
  are centred instead of stretched.
- **It shows the volume and charging feedback.** Press the volume buttons anywhere in psp5 and a PS5-style bar slides in at the top,
  with the level and a crossed-out speaker when the sound is off. While the PSP charges, the battery icon fills up
  in a loop next to a little lightning bolt, and plugging in a charger triggers a centered **charging halo animation**
  with a sweeping battery percentage ring, lightning bolt, and synthesized chime. If the screen is off (idle screen-off
  or Standby Pocket mode), connecting a charger briefly wakes the display to show the halo and turns it back off once
  finished; unplugging early fades it out smoothly, and debounce/cooldown guards prevent false triggers on sleep resume
  or loose DC jacks. It respects *Reduce Motion* and matte no-glow themes, and can be toggled under
  *Settings → Customization → Charging animation*. *Settings → Customization → Battery* can also show the percentage or
  the time left next to the top-bar battery icon.
- **It has an optional themed In-Game HOME Menu.** Turn on *Settings → Customization → In-Game HOME Menu* (off by
  default) to deploy the bundled lightweight kernel plugin (`PSP5/psp5_home.prx`) and automatically register it under
  ARK's `game` runlevel in `PLUGINS.TXT` (with zero `flash0` writes). Pressing **HOME** inside PSP games
  (UMD/ISO/CSO/ZSO/PSN) or homebrew cleanly freezes game threads, mutes hardware audio while paused to avoid DMA buzz,
  and displays a centered modal card styled after your active PSP5 theme (dark or light), language, confirm button
  assignment, clock format, and battery display mode. From the overlay you can **Resume Game** (confirm, back, or
  **HOME**), **Exit to PSP5** / **Quit Game**, or adjust live screen **Brightness** with ← / → while viewing the game's
  title, DISC ID, time, and battery level. The plugin automatically skips XMB/VSH, PS1/POPS, Recovery, CFW flashers,
  and PSP5 itself, and turning the toggle off cleanly disables its `PLUGINS.TXT` entry.
- **It has a file manager**, like ARK's own launcher: *Settings → Power and USB → File manager* (or from Control Center).
  Browse the Memory Stick (`ms0:`) and internal storage (`ef0:` on PSP Go), mark files with □, and copy, move, rename,
  delete or create new folders from the △ menu. JPEG, PNG, and BMP files can be previewed in the file manager
  and set as wallpaper. Smart conflict resolution lets you Replace, Merge (folders), Skip, or
  Auto-rename conflicting items, with an *Apply to all* option. Copying/moving shows progress and can be cancelled with ○,
  and deleting handles read-only files safely and always confirms first.
- **It has categories.** Put games in folders – `ISO/<folder>/` or `PSP/GAME/<folder>/<game>/` – and press
  SELECT to pick one (for example `ISO/Racing` or `PSP/GAME/GBA`). A `bg.png` in the folder is
  shown behind it in the picker. The active category shows up in the tab name ("Games · Racing"). All folders are
  recognized as categories, including single-game folders. Prefixes `g_` (games) and `s_` (apps) or `CAT_` (from
  plugins like Game Categories Lite) are supported and their prefix is cleaned up in display. Games and Library tabs
  maintain their category filters and selections independently. In a category the Games row shows all of its games;
  "All" counts every game, and SELECT again closes the picker.
- **It has a Control Center.** HOME opens a PS5-style panel with music playback, screenshot, sleep, **Standby Screen**,
  USB, the file manager, settings, the XMB, restart and power off. *Settings → Power and USB* can also trigger
  **Auto Standby** (1 / 3 / 5 min), turn the screen off, or put the PSP to sleep after inactivity (not while music is playing).
- **It has a Standby Screen.** Pick **Standby Screen** in the Control Center (or enable **Auto Standby**) for an always-on
  clock with date, charging progress halo, dimmed ambient album art backdrop, auto-dimmed brightness (restored on exit),
  and full media/hardware controls (✕ play/pause, ←/→ tap to skip or hold to seek, □ shuffle, ↑/↓ volume, L/R brightness).
  Press **SELECT** for **Pocket / Screen-Off mode** (turns off the display while keeping blind music, volume, and timer controls
  active), or press **△** for the Power menu (**Screen Off**, **Sleep**, **Shut down**, and **Sleep Timer** for 15 / 30 / 60 min).
  It respects your 12-hour/24-hour clock, Date Format, DST, and Battery settings, auto-hides bottom hints after 5s idle,
  and **HOME** always unlocks back to the menu.
- **It shows the game's logo** (PIC0) under the selected game, and the background art (PIC1) in full resolution.
- **It remembers where you were** – after a game, psp5 opens on the same tab, category and game.
- **It never touches flash0**, and you can always get back to the normal XMB.

## What PSP5 REMAKE adds

PSP5 REMAKE builds on 08Weber's psp5 project. Fork additions include the Apps tab, Media hub and MP4 player,
a dedicated Customization category (visible tabs and media sections, remappable button shortcuts, launch confirmation,
charging halo animation & chime, optional themed **In-Game HOME Menu** kernel plugin, backdrop effects, Reduce Motion,
and UI sound volume), expanded system settings, Control Center and Standby Screen enhancements (Auto Standby, Pocket
Screen-Off mode, and Sleep Timer), game Information and Saved Data management, single-game categories, and safer file
operations. It also adds PSP5 REMAKE startup branding, additional themes including the PlayStation 30th Anniversary
theme, and updated game card artwork and previews.

## Installing

Everything you need to get PSP5 REMAKE onto your PSP – as a normal app or as ARK's launcher – is in
**[INSTALL.md](INSTALL.md)**. Download it from the [Releases](https://github.com/medhatk/PSP5-REMAKE/releases) page.

## Controls

| Button | What it does |
|---|---|
| ← → or the analog stick | move between games (hold to go faster – holding stops at the end, a new press wraps around) |
| ↑ ↓ | move between rows in the Library |
| L / R | switch between Games, Apps, Library, and Media |
| □ | options: pin to front · move (pinned games) · in the Library also sort (name / recently added) · Information & Saved Data · shuffle in Music and Standby · delete a letter in Search |
| △ | Search by default (remappable to Settings or Off in *Customization → Button Shortcuts*) · toggle track list / cover grid in Music · Power menu in Standby |
| START | Quick Settings by default (remappable to Launch or Off in *Customization → Button Shortcuts*) |
| ✕ in Music | open album/folder or play/pause the selected track |
| ← → in Music | move across the cover grid (→ into Now playing) · in Now playing or track list: previous / next track · hold to seek |
| ✕ in Pictures | view the selected image; press again to set it as wallpaper |
| ← → in Videos | seek 10 seconds backward / forward during MP4 playback |
| ✕ | start the selected game / open media |
| any button | skip the startup screen |
| ○ | back |
| SELECT | categories by default (remappable to Music in *Customization → Button Shortcuts*) · switch Albums / Folders in Music · Screen-Off mode in Standby |
| HOME | Control Center: music, screenshot, sleep, Standby Screen, USB, files, settings, XMB, restart, power off · in-game: opens PSP5 In-Game HOME Menu when enabled in *Customization* |
| ♪ or L + R + START | take a screenshot (PNG in `PICTURE/PSP5`) |

If something ever goes wrong, hold **SELECT** while the PSP boots – ARK then skips its settings and you land
in the normal XMB. psp5 also looks after itself. If a start doesn't finish (the PSP froze or was switched off
while psp5 was starting), the next start is a *safe start* without the startup screen, music and UMD. If that
doesn't finish either, psp5 sends the PSP to the XMB.

If the HOME menu doesn't respond inside a game, see *Help!* in [INSTALL.md](INSTALL.md).
**L + R + START + ↓** always quits a game. That one is built into ARK.

## Covers

psp5 uses each game's own icon and background automatically. If you'd like your own covers, there's a small
tool for your computer that prepares them – see the covers section in [INSTALL.md](INSTALL.md).

## Status

PSP5 REMAKE has release builds for the **PSP-1000, PSP-2000, PSP-3000, E1000 Street and PSP Go** with **ARK-4 or
ARK-5**. See [INSTALL.md](INSTALL.md). Available settings depend on the PSP model and ARK version (for example,
PSP-1000 has no extra memory or USB charging, and ARK-4 exposes fewer CPU speed choices).

PSP Go builds are available, but PSP Go operation has not been verified on real hardware. Compatibility across
every PSP model, ARK version, and feature combination has not been tested. The PS Vita is not supported. Include
your exact PSP model and ARK version in compatibility reports.

## Feedback and issues

If you run into problems or want to share feedback for PSP5 REMAKE, visit the
[GitHub Issues](https://github.com/medhatk/PSP5-REMAKE/issues) page:

- **Report a bug:** Use the **Bug Report** template and include your PSP model, PSP5 REMAKE version, ARK/firmware environment, and steps to reproduce.
- **Request a feature:** Use the **Feature Request** template to describe the problem or use case, your proposed solution, and the expected benefit.
- **Submit compatibility feedback:** Use the **Compatibility Report** template to report how a plugin, homebrew app, or hardware/ARK setup works with PSP5 REMAKE.

Please do not upload copyrighted Sony system files, private keys, or personal data in issue reports.

## Building it yourself

PSP5 REMAKE is written in C and built with the [pspdev](https://github.com/pspdev/pspdev) toolchain plus
[psp-cfw-sdk](https://github.com/pspdev/psp-cfw-sdk), which provides ARK's headers and libraries. With pspdev
installed it's just:

```sh
make
```

On Windows I build it inside WSL – `tools/setup-wsl.sh` installs the toolchain and `tools/build.sh` builds
`dist/PSP/GAME/PSP5/EBOOT.PBP` (`tools/build.sh ark4` or `make ARK=4` builds the ARK-4 version; both also run
on the PSP Go).

## Thanks

- [psp5-authentic](https://github.com/xioonae/psp5-authentic) – reference and inspiration for several new features in PSP5 REMAKE.
- The [ARK-5](https://github.com/PSP-Arkfive) and [ARK-4](https://github.com/PSP-Archive/ARK-4) teams – PSP5 REMAKE
  starts games and stores settings the same way arkMenu does, and uses ARK's libraries through
  psp-cfw-sdk.
- [pspdev](https://github.com/pspdev) for the toolchain, PSPSDK and packages.
- intraFont, libpng, zlib, LZ4 and libcisoread.

## Support the project

PSP5 REMAKE is free and open source. If you find it useful and would like to support ongoing development,
you can contribute here: https://paypal.me/Medhtkaram

## License

GPL-3.0 – see [LICENSE](LICENSE).

PSP5 REMAKE is an unofficial fan project by medhatk, based on psp5 by 08Weber. It is not affiliated with or
endorsed by Sony Interactive Entertainment. "PSP", "PS5" and "PlayStation" are trademarks of Sony Interactive Entertainment Inc.
