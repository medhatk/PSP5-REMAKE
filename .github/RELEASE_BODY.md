## What's New in PSP5 REMAKE __VERSION__

### Fixes & Improvements
- **USB Mode `usbnet` Detection & Guidance (#12):** Resolved the remaining USB mode issue where starting USB mass storage fails while ARK's `usbnet` plugin (`usbnet.prx`) is active.
  - `sys_usb_start()` now checks `sys_usbnet_version()` before attempting to start USB mass storage (`sceUsbStart` / `sceUsbActivate`) and returns a dedicated status code (`SYS_USB_USBNET`) instead of failing silently on the USB screen.
  - When `usbnet` is detected, the USB mode screen displays a clear notice — *"USB mode needs usbnet off. Disable usbnet in ARK settings and try again."* (localized with English fallback) — rather than stalling on *"Waiting for USB cable"*.
  - Keeps the existing `usbnet` bus hand-back intact; because `usbnet.prx` does not expose a stop/release API to user-mode launchers (and USB storage already fails at `st=111` while `usbnet.prx` is loaded), disabling `usbnet` in ARK settings is required to use USB mass storage mode.

### Thank You
A huge thank you to **@Hammard13** for testing v1.1.4 on real PSP Go hardware, confirming that USB mass storage works with `usbnet` disabled, capturing both `usb.log` traces, and pinpointing the `usbnet` conflict in #12!
