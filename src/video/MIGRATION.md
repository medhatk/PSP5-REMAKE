# Video engine integration notes

The engine's picture descriptor is `VideoFrame` in `video.h`. It owns the
video-only `opaque` and `vram` flags and is deliberately separate from the
shared `Texture` in `../gfx.h`. `videoplay.c` is integrated into the main
build and renders `VideoFrame` pictures directly via `gfx_video_frame()`.

`logs_init()` is initialized during application startup (`src/main.c`) and
torn down via `logs_term()` before USB mode, File Manager, or game launch,
so the process-wide writer thread and prior-run crash recovery are managed
outside `video_open()`.

The project and imported engine carry GPL-3.0 notices/licenses. Keep the
upstream copyright and license notices with imported files and include the
GPL-3.0 license and corresponding source when distributing the combined work.
