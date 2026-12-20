/* psp5 – made by 08Weber */
#ifndef IMAGE_H
#define IMAGE_H

#include <psptypes.h>
#include "gfx.h"

/* RGBA8888-bild i vanligt minne (CPU-sidan, innan den blir textur). */
typedef struct {
    int w, h;
    u32 *px; /* ABGR, som GU */
} Image;

/* Fixed working-memory budget and hard safety ceilings for the image viewer.
 * 4 MB peak working RAM leaves generous headroom on PSP-1000 (17 MB heap). */
#define IMG_VIEW_MEM_BUDGET (4 * 1024 * 1024)
#define IMG_VIEW_MAX_DIM    16384
#define IMG_VIEW_MAX_PIXELS (100000000ULL) /* 100 MP decompression-bomb ceiling */

typedef enum {
    IMG_FMT_UNKNOWN = 0,
    IMG_FMT_JPEG,
    IMG_FMT_PNG,
    IMG_FMT_BMP,
    IMG_FMT_GIF,
    IMG_FMT_TIFF
} ImageFormat;

typedef enum {
    IMG_PATH_NONE = 0,
    IMG_PATH_FULL,
    IMG_PATH_SCALED
} ImageDecodePath;

typedef enum {
    IMG_OK = 0,
    IMG_ERR_IO,
    IMG_ERR_UNSUPPORTED,
    IMG_ERR_CORRUPT,
    IMG_ERR_TOO_LARGE_DIM,
    IMG_ERR_TOO_LARGE_MEM,
    IMG_ERR_OOM
} ImageStatus;

typedef struct {
    ImageStatus status;
    ImageFormat format;
    ImageDecodePath path;
    int src_w, src_h;   /* original dimensions from file header (0 if unreadable) */
    int dec_w, dec_h;   /* intermediate decoded dimensions */
    int out_w, out_h;   /* final output dimensions */
    u32 est_bytes;      /* pre-decode estimated working RAM */
    u32 peak_bytes;     /* peak working RAM used during decode + texture creation */
    char reason[128];   /* human-readable refusal/error message (includes dimensions) */
} ImageLoadInfo;

/* True for file extensions supported by img_load_file (JPG/JPEG/PNG/BMP/GIF/TIF/TIFF). */
int img_is_supported_ext(const char *path);
/* Streams an image file directly toward max_w x max_h without loading the whole file
 * into RAM. When cover != 0, targets covering max_w x max_h (for wallpaper cropping)
 * while staying within memory limits; otherwise fits inside max_w x max_h preserving
 * aspect ratio. Always populates *info (when non-NULL) with status, dimensions, and
 * human-readable reason on refusal. */
int img_load_file(const char *path, int max_w, int max_h, int cover, Image *out, ImageLoadInfo *info);
/* Convenience wrapper: loads with img_load_file (fit mode), creates a GU Texture in
 * `psm` (GU_PSM_8888 or GU_PSM_5650), and frees all temporary decode buffers. */
Texture *img_load_texture_file(const char *path, int max_w, int max_h, int psm, ImageLoadInfo *info);

int img_decode_png(const void *data, u32 size, Image *out);
/* Omslag (JPEG eller PNG, efter innehållet). JPEG skalas ner i avkodaren men blir minst
 * min_side på den kortaste sidan. */
int img_decode_cover(const void *data, u32 size, Image *out, int min_side);
/* Beskär till en kvadrat runt mitten. */
int img_crop_square(Image *img);
void img_free(Image *img);
/* Skalar till dw×dh (ytmedelvärde vid förminskning, bilinjärt vid förstoring). */
int img_resize(const Image *src, int dw, int dh, Image *out);
void img_blur(Image *img, int radius);
void img_round_corners(Image *img, float radius);
u32 img_average(const Image *img);

/* Skapar textur (8888 eller 5650) från bilden. */
Texture *img_to_texture(const Image *img, int psm);

/* NTX: psp5:s egna råa texturfiler – laddas utan avkodning.
 * Header (16 byte): "NTX1", u16 w, u16 h, u16 psm, u16 stride, u32 reserv.
 * Därefter stride*h pixlar (4 byte för 8888, 2 för 5650). */
Texture *ntx_load(const char *path);
int ntx_save(const char *path, const Texture *t);

/* Sparar en 8888-bildbuffert (t.ex. skärmens VRAM, med radsteget `stride`) som PNG. */
int img_save_png(const char *path, const u32 *px, int w, int h, int stride);

/* ====================================================================== */
/* Streaming per-frame animated GIF viewer (no pre-decoded frame cache)   */
/* ====================================================================== */

#define GIF_ANIM_MAX_W          480
#define GIF_ANIM_MAX_H          272
#define GIF_ANIM_MAX_FILE       (2u * 1024u * 1024u)
#define GIF_ANIM_MAX_MEM        (4u * 1024u * 1024u)
#define GIF_ANIM_MAX_FRAMES     600
#define GIF_ANIM_MIN_DELAY_MS   67u
#define GIF_ANIM_ZERO_DELAY_MS  100u

typedef struct GifPlayer GifPlayer;

/* Attempts to open an animated GIF (2+ frames) for streaming playback within caps
 * (<= 480x272, <= 2 MB file, <= 4 MB working RAM, <= 600 frames).
 * Decodes frame 0 synchronously so gif_player_texture() is immediately valid, then
 * decodes subsequent frames on a background worker thread into a double-buffered
 * texture without touching the Memory Stick again.
 * Returns NULL for non-GIFs, single-frame GIFs, corrupt files, or cap rejections.
 * On cap rejection, writes a short explanation into fallback_msg so callers can
 * fall back to static first-frame img_load_texture_file() and inform the user. */
GifPlayer *gif_player_open(const char *path, ImageLoadInfo *info,
                           char *fallback_msg, int fallback_msg_size);
/* Advances playback timing and swaps to the next decoded frame when due.
 * Call only while the viewer is visible; stops decoding while not called. */
void       gif_player_update(GifPlayer *p, float dt);
/* Returns the currently displayed GU_PSM_8888 Texture (owned by GifPlayer). */
Texture   *gif_player_texture(const GifPlayer *p);
/* Cancels any in-flight decode immediately, joins the worker, and frees all memory. */
void       gif_player_close(GifPlayer *p);

#ifdef PSP5_TEST
/* Diagnostic getters and self-test suite for animated GIF decoding and fallbacks. */
int gif_player_frame_index(const GifPlayer *p);
u32 gif_player_delay_ms(const GifPlayer *p);
int gif_player_finished(const GifPlayer *p);
int gif_player_has_prev_buf(const GifPlayer *p);
int gif_self_test(const char *work_dir);
#endif

#endif
