## What's New in PSP5 REMAKE __VERSION__

### New Features
- **Live Volume Control in In-Game HOME Menu (`psp5_home.prx`, #11):** Added a live hardware master **Volume** slider (`0/30` – `30/30`, or localized **Muted**) alongside **Brightness** inside the themed In-Game HOME overlay (`home.cfg` v4).
  - Adjust volume live with **← / →** while the overlay is open, with automatic sync to the PSP's physical volume keys.
  - Preserves hardware audio mute while user threads are paused so there is no DMA audio buzz, and cleanly restores your exact mute state when resuming or quitting the game.
- **Delete Games Directly from the Launcher (#13):** Added a **Delete** option in the **Square** options menu for ISO/CSO/ZSO/DAX games stored under `ms0:/ISO/` or `ef0:/ISO/`.
  - Strictly scoped to `ENTRY_ISO` game images (hidden for UMD discs, homebrew, and PS1/PSN entries; `PSP/GAME` and `SAVEDATA` are untouched).
  - Displays a confirmation dialog showing the game title, exact filename, storage device (`ms0:` or `ef0:`), and real file size (via `sceIoGetstat`), with **Cancel** focused by default.
  - Snapshots the target entry before confirmation, pauses UMD refresh and auto-standby while open, stops game previews and background asset loading before deleting (including read-only attribute retry), compacts the list immediately without a full rescan, invalidates the list cache, and shows localized success/failure toasts.
- **Browse Pictures by Folder (#13):** Redesigned the **Pictures** section to open on a folder card grid showing each folder's name, true image count, and an `ms0:` / `ef0:` storage badge whenever folders share the same name across internal storage and Memory Stick.
  - **Navigation:** Press **Cross** (respecting your confirm-button setting) to open a folder, **Circle** to step back one level (*Fullscreen → Folder Images → Folder Cards → Media*), and **L / R** to step between images inside the open folder without switching top-level tabs (**L / R** still switches top-level tabs on the folder cards screen).
  - **Memory-safe background scanning:** All folder enumeration runs on the `psp5_media` background thread without opening or `stat()`ing individual images, enforcing a 500-path global cap while still counting every image across all folders. Partially loaded folders display `"X of Y"` and folders beyond the cap display a localized *"Images not loaded"* notice instead of disappearing or appearing empty.

### Fixes & Improvements
- **PSP Go USB Mode Fix (#12):** Improved PSP Go USB handling and dynamic USB PID selection (`0x2d2` for PSP-2000/3000/Go/Street, `0x1c8` for PSP-1000), skipped `usbstorboot.prx` and the nonexistent `USBStorEFlash_Driver` on PSP Go, added USB-charging release prior to activating USB data on PSP Go's shared port, and added retry handling when the host connection stalls.
- **Documentation:** Rewrote `README.md` with badges, screenshots, and clearer install/build instructions, and removed the outdated Swedish README.

### Thank You
A huge thank you to the community members who requested these features, tested on real hardware, and reported bugs:
- **@Wheels56** — for requesting live volume control in the In-Game HOME Menu (#11).
- **@Hammard13** — for requesting game deletion and folder-based picture browsing (#13), reporting the PSP Go USB mode issue (#12), and verifying PSP Go custom launcher compatibility (#10).
