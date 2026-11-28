# Project build environment

- This Windows checkout builds in the installed WSL distribution `Ubuntu-24.04`.
- The PSP SDK is already installed there. Do not search for or try to start a `pspdev` WSL distribution for normal builds.
- Build the default ARK-5 version with:

  ```powershell
  wsl -d Ubuntu-24.04 -- bash /mnt/d/psp5_enhance/tools/build.sh
  ```

- The ARK-5 package is written to `dist/PSP/GAME/PSP5/EBOOT.PBP`.
- Use `ark4` as the script argument only when an ARK-4 build is requested.
