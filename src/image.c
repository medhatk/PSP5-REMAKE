/* psp5 – made by 08Weber */
#include <pspkernel.h>
#include <png.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>
#include <jpeglib.h>
#include <zlib.h>
#include <malloc.h>
#include <math.h>
#include <string.h>
#include <strings.h>
#include "image.h"

#define NTX_MAGIC 0x3158544E /* "NTX1" */
#define MAX_PNG_PIXELS (512 * 512)
#define MAX_COVER_PIXELS (1024 * 1024) /* omslag är ofta större än ikoner */
#define MAX_PROGRESSIVE_PIXELS (1600 * 1600) /* progressiv JPEG avkodas i sin helhet */
#define MAX_IMAGE_RAW_PIXELS (4000000ULL) /* 4 MP max källa för att skydda PSP-1000 minne */
#define MAX_IMAGE_DIM 4096 /* max bredd eller höjd */

typedef struct {
    u32 magic;
    u16 w, h;
    u16 psm, stride;
    u32 reserved;
} NtxHeader;

typedef struct {
    const u8 *data;
    u32 size, pos;
} PngMem;

static void png_read_mem(png_structp png, png_bytep dst, png_size_t len)
{
    PngMem *m = png_get_io_ptr(png);
    if (m->pos + len > m->size)
        png_error(png, "eof");
    memcpy(dst, m->data + m->pos, len);
    m->pos += len;
}

/* Stora PNG-bilder (t.ex. 1080p/4K-skärmdumpar eller bakgrundsbilder i filhanteraren, issue #14)
 * skalas ner rad för rad under avkodningen så att hela bilden inte behöver ligga i RAM. */
static int decode_png_scaled(const void *data, u32 size, Image *out, u32 max_pixels)
{
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!png)
        return 0;
    png_infop info = png_create_info_struct(png);
    if (!info) {
        png_destroy_read_struct(&png, NULL, NULL);
        return 0;
    }
    u8 *volatile row = NULL;
    out->px = NULL;
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_read_struct(&png, &info, NULL);
        free((void *)row);
        img_free(out);
        return 0;
    }
    PngMem mem = { data, size, 0 };
    png_set_read_fn(png, &mem, png_read_mem);
    png_read_info(png, info);
    u32 w = png_get_image_width(png, info), h = png_get_image_height(png, info);
    if (!w || !h || w > MAX_IMAGE_DIM || h > MAX_IMAGE_DIM || (u64)w * (u64)h > MAX_IMAGE_RAW_PIXELS ||
        png_get_interlace_type(png, info) != PNG_INTERLACE_NONE)
        longjmp(png_jmpbuf(png), 1);
    png_set_expand(png);
    png_set_strip_16(png);
    png_set_gray_to_rgb(png);
    png_set_add_alpha(png, 0xFF, PNG_FILLER_AFTER);
    png_read_update_info(png, info);

    int step = 1;
    while ((u64)(w / step) * (u64)(h / step) > max_pixels)
        step *= 2;
    int dw = w / step, dh = h / step;
    if (dw < 1 || dh < 1 || (u64)dw * (u64)dh > max_pixels)
        longjmp(png_jmpbuf(png), 1);
    out->w = dw;
    out->h = dh;
    out->px = malloc(dw * dh * 4);
    row = malloc(w * 4);
    if (!out->px || !row)
        longjmp(png_jmpbuf(png), 1);
    for (u32 y = 0; y < h; y++) {
        png_read_row(png, row, NULL);
        if (y % step == 0 && (int)(y / step) < dh) {
            u32 *dst = out->px + (y / step) * dw;
            const u32 *src = (const u32 *)row;
            for (int x = 0; x < dw; x++)
                dst[x] = src[x * step];
        }
    }
    png_destroy_read_struct(&png, &info, NULL);
    free((void *)row);
    return 1;
}

static int decode_png(const void *data, u32 size, Image *out, u32 max_pixels)
{
    png_image png;
    memset(&png, 0, sizeof(png));
    png.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_memory(&png, data, size))
        return 0;
    u32 pw = png.width, ph = png.height;
    if (!pw || !ph || pw > MAX_IMAGE_DIM || ph > MAX_IMAGE_DIM || (u64)pw * (u64)ph > MAX_IMAGE_RAW_PIXELS) {
        png_image_free(&png);
        return 0;
    }
    if ((u64)pw * (u64)ph > max_pixels) {
        png_image_free(&png);
        return decode_png_scaled(data, size, out, max_pixels);
    }
    png.format = PNG_FORMAT_RGBA; /* R,G,B,A i minnet = ABGR som u32 på little endian */
    out->w = png.width;
    out->h = png.height;
    out->px = malloc(png.width * png.height * 4);
    if (!out->px) {
        png_image_free(&png);
        return 0;
    }
    if (!png_image_finish_read(&png, NULL, out->px, 0, NULL)) {
        img_free(out);
        return 0;
    }
    return 1;
}

int img_decode_png(const void *data, u32 size, Image *out)
{
    return decode_png(data, size, out, MAX_PNG_PIXELS);
}

/* libjpeg avslutar programmet vid fel om man inte tar över felhanteringen */
typedef struct {
    struct jpeg_error_mgr pub;
    jmp_buf jump;
} JpegError;

static void jpeg_fail(j_common_ptr cinfo)
{
    longjmp(((JpegError *)cinfo->err)->jump, 1);
}

static void jpeg_quiet(j_common_ptr cinfo, int level) {}

static int decode_jpeg(const void *data, u32 size, Image *out, int min_side)
{
    struct jpeg_decompress_struct cinfo;
    JpegError err;
    u8 *volatile row = NULL; /* ändras efter setjmp – måste överleva longjmp */
    out->px = NULL;
    cinfo.err = jpeg_std_error(&err.pub);
    err.pub.error_exit = jpeg_fail;
    err.pub.emit_message = jpeg_quiet;
    if (setjmp(err.jump)) {
        jpeg_destroy_decompress(&cinfo);
        free((void *)row);
        img_free(out);
        return 0;
    }
    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, (const unsigned char *)data, size);
    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
        jpeg_destroy_decompress(&cinfo);
        return 0;
    }
    u32 jw = cinfo.image_width, jh = cinfo.image_height;
    if (!jw || !jh || jw > MAX_IMAGE_DIM || jh > MAX_IMAGE_DIM || (u64)jw * (u64)jh > MAX_IMAGE_RAW_PIXELS ||
        (cinfo.progressive_mode && (u64)jw * (u64)jh > MAX_PROGRESSIVE_PIXELS)) {
        jpeg_destroy_decompress(&cinfo);
        return 0;
    }
    /* skala ner redan i avkodaren (1/2, 1/4, 1/8) så länge bilden blir minst min_side */
    int side = cinfo.image_width < cinfo.image_height ? cinfo.image_width : cinfo.image_height;
    cinfo.scale_num = 1;
    cinfo.scale_denom = 1;
    while (cinfo.scale_denom < 8 && side / (int)(cinfo.scale_denom * 2) >= min_side)
        cinfo.scale_denom *= 2;
    cinfo.out_color_space = JCS_RGB;
    jpeg_start_decompress(&cinfo);
    int w = cinfo.output_width, h = cinfo.output_height;
    if (w <= 0 || h <= 0 || (u64)w * (u64)h > MAX_COVER_PIXELS || cinfo.output_components != 3)
        longjmp(err.jump, 1);
    out->w = w;
    out->h = h;
    out->px = malloc(w * h * 4);
    row = malloc(w * 3);
    if (!out->px || !row)
        longjmp(err.jump, 1);
    while (cinfo.output_scanline < cinfo.output_height) {
        int y = cinfo.output_scanline;
        JSAMPROW rows[1] = { row };
        jpeg_read_scanlines(&cinfo, rows, 1);
        for (int x = 0; x < w; x++)
            out->px[y * w + x] = RGBA(row[x * 3], row[x * 3 + 1], row[x * 3 + 2], 255);
    }
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    free((void *)row);
    return 1;
}

static u16 le16(const u8 *p) { return p[0] | (p[1] << 8); }
static u32 le32(const u8 *p) { return p[0] | (p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }

/* BMP (24/32/16/8-bitars, t.ex. skärmdumpar från PSP-plugins). Skalas ner vid behov. */
static int decode_bmp(const void *data, u32 size, Image *out, u32 max_pixels)
{
    const u8 *b = data;
    if (size < 54 || b[0] != 'B' || b[1] != 'M')
        return 0;
    u32 off = le32(b + 10), dib = le32(b + 14);
    int w = (int)le32(b + 18), h_raw = (int)le32(b + 22);
    int top_down = h_raw < 0, h = top_down ? -h_raw : h_raw;
    u16 planes = le16(b + 26), bpp = le16(b + 28);
    u32 comp = le32(b + 30);
    if (dib < 40 || planes != 1 || w <= 0 || h <= 0 || w > MAX_IMAGE_DIM || h > MAX_IMAGE_DIM ||
        (u64)w * (u64)h > MAX_IMAGE_RAW_PIXELS || off >= size)
        return 0;
    if ((comp != 0 && comp != 3) || (bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32))
        return 0;
    u32 row_bytes = ((u32)w * bpp + 31) / 32 * 4;
    if (off + (u64)row_bytes * h > size)
        return 0;
    const u8 *pal = b + 14 + dib;
    u32 pal_end = 14 + dib + 256 * 4;
    if (bpp == 8 && pal_end > size)
        return 0;

    int step = 1;
    while ((u64)(w / step) * (u64)(h / step) > max_pixels)
        step *= 2;
    int dw = w / step, dh = h / step;
    if (dw < 1 || dh < 1 || (u64)dw * (u64)dh > max_pixels)
        return 0;
    out->w = dw;
    out->h = dh;
    out->px = malloc(dw * dh * 4);
    if (!out->px)
        return 0;

    int r565 = comp == 3 && size >= 66 && le32(b + 58) == 0x07E0;
    for (int dy = 0; dy < dh; dy++) {
        int sy = dy * step;
        int row_idx = top_down ? sy : (h - 1 - sy);
        const u8 *src = b + off + (u32)row_idx * row_bytes;
        u32 *dst = out->px + dy * dw;
        for (int dx = 0; dx < dw; dx++) {
            int sx = dx * step;
            u8 r = 0, g = 0, bl = 0;
            if (bpp == 24 || bpp == 32) {
                const u8 *p = src + sx * (bpp / 8);
                bl = p[0]; g = p[1]; r = p[2];
            } else if (bpp == 16) {
                u16 v = le16(src + sx * 2);
                if (r565) {
                    r = ((v >> 11) & 31) * 255 / 31;
                    g = ((v >> 5) & 63) * 255 / 63;
                    bl = (v & 31) * 255 / 31;
                } else {
                    r = ((v >> 10) & 31) * 255 / 31;
                    g = ((v >> 5) & 31) * 255 / 31;
                    bl = (v & 31) * 255 / 31;
                }
            } else if (bpp == 8) {
                const u8 *c = pal + src[sx] * 4;
                bl = c[0]; g = c[1]; r = c[2];
            }
            dst[dx] = RGBA(r, g, bl, 255);
        }
    }
    return 1;
}

int img_decode_cover(const void *data, u32 size, Image *out, int min_side)
{
    const u8 *b = data;
    if (size >= 8 && b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G')
        return decode_png(data, size, out, MAX_COVER_PIXELS);
    if (size >= 4 && b[0] == 0xFF && b[1] == 0xD8)
        return decode_jpeg(data, size, out, min_side);
    if (size >= 54 && b[0] == 'B' && b[1] == 'M')
        return decode_bmp(data, size, out, MAX_COVER_PIXELS);
    return 0;
}

int img_crop_square(Image *img)
{
    int side = img->w < img->h ? img->w : img->h;
    if (img->w == img->h)
        return 1;
    u32 *px = malloc(side * side * 4);
    if (!px)
        return 0;
    int x0 = (img->w - side) / 2, y0 = (img->h - side) / 2;
    for (int y = 0; y < side; y++)
        memcpy(px + y * side, img->px + (y + y0) * img->w + x0, side * 4);
    free(img->px);
    img->px = px;
    img->w = img->h = side;
    return 1;
}

void img_free(Image *img)
{
    free(img->px);
    img->px = NULL;
}

#define CH(c, s) (((c) >> (s)) & 0xFF)

int img_resize(const Image *src, int dw, int dh, Image *out)
{
    out->w = dw;
    out->h = dh;
    out->px = malloc(dw * dh * 4);
    if (!out->px)
        return 0;

    float sx = (float)src->w / dw, sy = (float)src->h / dh;
    for (int y = 0; y < dh; y++) {
        for (int x = 0; x < dw; x++) {
            u32 acc[4] = { 0 };
            u32 r;
            if (sx > 1.0f || sy > 1.0f) {
                /* förminskning: medelvärde av källrutan */
                int x0 = x * sx, x1 = (x + 1) * sx, y0 = y * sy, y1 = (y + 1) * sy;
                if (x1 <= x0) x1 = x0 + 1;
                if (y1 <= y0) y1 = y0 + 1;
                int n = 0;
                for (int yy = y0; yy < y1 && yy < src->h; yy++)
                    for (int xx = x0; xx < x1 && xx < src->w; xx++, n++) {
                        u32 c = src->px[yy * src->w + xx];
                        for (int k = 0; k < 4; k++)
                            acc[k] += CH(c, k * 8);
                    }
                if (!n) n = 1;
                r = 0;
                for (int k = 0; k < 4; k++)
                    r |= (acc[k] / n) << (k * 8);
            } else {
                /* förstoring: bilinjär */
                float fx = (x + 0.5f) * sx - 0.5f, fy = (y + 0.5f) * sy - 0.5f;
                if (fx < 0) fx = 0;
                if (fy < 0) fy = 0;
                int ix = fx, iy = fy;
                int ix1 = ix + 1 < src->w ? ix + 1 : ix, iy1 = iy + 1 < src->h ? iy + 1 : iy;
                float ax = fx - ix, ay = fy - iy;
                u32 c00 = src->px[iy * src->w + ix], c10 = src->px[iy * src->w + ix1];
                u32 c01 = src->px[iy1 * src->w + ix], c11 = src->px[iy1 * src->w + ix1];
                r = 0;
                for (int k = 0; k < 4; k++) {
                    float top = CH(c00, k * 8) * (1 - ax) + CH(c10, k * 8) * ax;
                    float bot = CH(c01, k * 8) * (1 - ax) + CH(c11, k * 8) * ax;
                    r |= ((u32)(top * (1 - ay) + bot * ay + 0.5f)) << (k * 8);
                }
            }
            out->px[y * dw + x] = r;
        }
    }
    return 1;
}

/* En boxoskärpa i en riktning (src sammanhängande, dst med steget `step`);
 * tre pass i varje led ≈ gaussisk oskärpa. */
static void box_pass(u32 *dst, const u32 *src, int len, int step, int radius)
{
    int win = radius * 2 + 1;
    u32 sum[4] = { 0 };
    for (int i = -radius; i <= radius; i++) {
        int j = i < 0 ? 0 : i >= len ? len - 1 : i;
        for (int k = 0; k < 4; k++)
            sum[k] += CH(src[j], k * 8);
    }
    for (int i = 0; i < len; i++) {
        u32 r = 0;
        for (int k = 0; k < 4; k++)
            r |= (sum[k] / win) << (k * 8);
        dst[i * step] = r;
        int out = i - radius < 0 ? 0 : i - radius;
        int in = i + radius + 1 >= len ? len - 1 : i + radius + 1;
        for (int k = 0; k < 4; k++)
            sum[k] += CH(src[in], k * 8) - CH(src[out], k * 8);
    }
}

void img_blur(Image *img, int radius)
{
    int n = img->w > img->h ? img->w : img->h;
    u32 *line = malloc(n * 4);
    if (!line || radius < 1) {
        free(line);
        return;
    }
    for (int pass = 0; pass < 3; pass++) {
        for (int y = 0; y < img->h; y++) {
            u32 *row = img->px + y * img->w;
            memcpy(line, row, img->w * 4);
            box_pass(row, line, img->w, 1, radius);
        }
        for (int x = 0; x < img->w; x++) {
            for (int y = 0; y < img->h; y++)
                line[y] = img->px[y * img->w + x];
            box_pass(img->px + x, line, img->h, img->w, radius);
        }
    }
    free(line);
}

void img_round_corners(Image *img, float radius)
{
    for (int y = 0; y < img->h; y++) {
        for (int x = 0; x < img->w; x++) {
            float cx = x + 0.5f < radius ? radius : x + 0.5f > img->w - radius ? img->w - radius : -1;
            float cy = y + 0.5f < radius ? radius : y + 0.5f > img->h - radius ? img->h - radius : -1;
            if (cx < 0 || cy < 0)
                continue;
            float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            float cover = radius - sqrtf(dx * dx + dy * dy) + 0.5f;
            if (cover >= 1.0f)
                continue;
            if (cover < 0)
                cover = 0;
            u32 *p = &img->px[y * img->w + x];
            *p = (*p & 0x00FFFFFF) | ((u32)(CH(*p, 24) * cover) << 24);
        }
    }
}

u32 img_average(const Image *img)
{
    u32 sum[3] = { 0 }, n = 0;
    for (int i = 0; i < img->w * img->h; i += 3, n++)
        for (int k = 0; k < 3; k++)
            sum[k] += CH(img->px[i], k * 8);
    if (!n)
        return RGBA(80, 80, 90, 255);
    return RGBA(sum[0] / n, sum[1] / n, sum[2] / n, 255);
}

Texture *img_to_texture(const Image *img, int psm)
{
    Texture *t = tex_create(img->w, img->h, psm);
    if (!t)
        return NULL;
    for (int y = 0; y <= img->h; y++) {
        const u32 *src = img->px + (y < img->h ? y : img->h - 1) * img->w; /* extraraden = sista raden */
        if (psm == GU_PSM_8888) {
            memcpy((u32 *)t->data + y * t->stride, src, img->w * 4);
        } else {
            u16 *dst = (u16 *)t->data + y * t->stride;
            for (int x = 0; x < img->w; x++) {
                u32 c = src[x];
                dst[x] = (CH(c, 0) >> 3) | ((CH(c, 8) >> 2) << 5) | ((CH(c, 16) >> 3) << 11);
            }
        }
    }
    tex_flush(t);
    return t;
}

Texture *ntx_load(const char *path)
{
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0)
        return NULL;
    NtxHeader h;
    Texture *t = NULL;
    if (sceIoRead(fd, &h, sizeof(h)) == sizeof(h) && h.magic == NTX_MAGIC &&
        (h.psm == GU_PSM_8888 || h.psm == GU_PSM_5650) && h.w && h.h && h.w <= 512 && h.h <= 512) {
        t = tex_create(h.w, h.h, h.psm);
        if (t && t->stride == h.stride) {
            int bpp = h.psm == GU_PSM_8888 ? 4 : 2;
            int bytes = t->stride * h.h * bpp;
            if (sceIoRead(fd, t->data, bytes) == bytes) {
                /* extraraden = kopia av sista raden */
                memcpy((u8 *)t->data + bytes, (u8 *)t->data + bytes - t->stride * bpp, t->stride * bpp);
                tex_flush(t);
            } else {
                tex_free(t);
                t = NULL;
            }
        } else {
            tex_free(t);
            t = NULL;
        }
    }
    sceIoClose(fd);
    return t;
}

int ntx_save(const char *path, const Texture *t)
{
    SceUID fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd < 0)
        return 0;
    NtxHeader h = { NTX_MAGIC, t->w, t->h, t->psm, t->stride, 0 };
    int bytes = t->stride * t->h * (t->psm == GU_PSM_8888 ? 4 : 2);
    int ok = sceIoWrite(fd, &h, sizeof(h)) == sizeof(h) && sceIoWrite(fd, t->data, bytes) == bytes;
    sceIoClose(fd);
    if (!ok)
        sceIoRemove(path);
    return ok;
}

typedef struct {
    SceUID fd;
    u8 buf[16384];
    u32 len;
} PngWrite;

static void png_write_cb(png_structp png, png_bytep data, png_size_t len)
{
    PngWrite *w = png_get_io_ptr(png);
    while (len > 0) {
        u32 room = sizeof(w->buf) - w->len;
        u32 chunk = len < room ? (u32)len : room;
        memcpy(w->buf + w->len, data, chunk);
        w->len += chunk;
        data += chunk;
        len -= chunk;
        if (w->len == sizeof(w->buf)) {
            if (sceIoWrite(w->fd, w->buf, w->len) != (int)w->len)
                png_error(png, "io");
            w->len = 0;
        }
    }
}

static void png_flush_cb(png_structp png) {}

int img_save_png(const char *path, const u32 *px, int w, int h, int stride)
{
    PngWrite *pw = malloc(sizeof(PngWrite));
    u8 *volatile row = malloc(w * 3);
    if (!pw || !row) {
        free(pw);
        free((void *)row);
        return 0;
    }
    pw->fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    pw->len = 0;
    if (pw->fd < 0) {
        free(pw);
        free((void *)row);
        return 0;
    }
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png ? png_create_info_struct(png) : NULL;
    if (!png || !info || setjmp(png_jmpbuf(png))) {
        if (png)
            png_destroy_write_struct(&png, info ? &info : NULL);
        sceIoClose(pw->fd);
        sceIoRemove(path);
        free(pw);
        free((void *)row);
        return 0;
    }
    png_set_write_fn(png, pw, png_write_cb, png_flush_cb);
    png_set_IHDR(png, info, w, h, 8, PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png, info);
    for (int y = 0; y < h; y++) {
        const u32 *src = px + y * stride;
        for (int x = 0; x < w; x++) {
            u32 c = src[x];
            row[x * 3] = c & 0xFF;
            row[x * 3 + 1] = (c >> 8) & 0xFF;
            row[x * 3 + 2] = (c >> 16) & 0xFF;
        }
        png_write_row(png, row);
    }
    png_write_end(png, NULL);
    if (pw->len > 0 && sceIoWrite(pw->fd, pw->buf, pw->len) != (int)pw->len)
        longjmp(png_jmpbuf(png), 1);
    png_destroy_write_struct(&png, &info);
    sceIoClose(pw->fd);
    free(pw);
    free((void *)row);
    return 1;
}


/* ====================================================================== */
/* Streaming, memory-budgeted, multi-format scaled image viewer loader    */
/* ====================================================================== */

#define IMG_IO_BUF_BYTES 16384u
#define IMG_COVER_MAX_PIXELS (512ULL * 512ULL)

int img_is_supported_ext(const char *path)
{
    if (!path)
        return 0;
    const char *dot = strrchr(path, '.');
    if (!dot || dot == path)
        return 0;
    return !strcasecmp(dot, ".jpg") || !strcasecmp(dot, ".jpeg") ||
           !strcasecmp(dot, ".png") || !strcasecmp(dot, ".bmp") ||
           !strcasecmp(dot, ".gif") || !strcasecmp(dot, ".tif") ||
           !strcasecmp(dot, ".tiff");
}

static void info_fail(ImageLoadInfo *info, ImageStatus st, const char *fmt, ...)
{
    if (!info)
        return;
    info->status = st;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(info->reason, sizeof(info->reason), fmt, ap);
    va_end(ap);
}

static void fit_dims(int sw, int sh, int max_w, int max_h, int cover, int *ow, int *oh)
{
    if (max_w < 1) max_w = SCREEN_W;
    if (max_h < 1) max_h = SCREEN_H;
    if (!cover) {
        if (sw <= max_w && sh <= max_h) {
            *ow = sw;
            *oh = sh;
            return;
        }
        if ((u64)sw * (u64)max_h >= (u64)sh * (u64)max_w) {
            *ow = max_w;
            *oh = (int)(((u64)sh * (u64)max_w + (u64)sw / 2) / (u64)sw);
        } else {
            *oh = max_h;
            *ow = (int)(((u64)sw * (u64)max_h + (u64)sh / 2) / (u64)sh);
        }
    } else {
        if (sw <= max_w || sh <= max_h) {
            /* Source is smaller than cover box in at least one axis: never upscale. */
            if (sw <= max_w && sh <= max_h) {
                *ow = sw;
                *oh = sh;
            } else {
                fit_dims(sw, sh, max_w, max_h, 0, ow, oh);
            }
            return;
        }
        int tw, th;
        if ((u64)sw * (u64)max_h <= (u64)sh * (u64)max_w) {
            tw = max_w;
            th = (int)(((u64)sh * (u64)max_w + (u64)sw / 2) / (u64)sw);
        } else {
            th = max_h;
            tw = (int)(((u64)sw * (u64)max_h + (u64)sh / 2) / (u64)sh);
        }
        /* Clamp extreme panoramas so wallpaper cover stays well inside the memory budget. */
        if ((u64)tw * (u64)th > IMG_COVER_MAX_PIXELS || tw > sw || th > sh)
            fit_dims(sw, sh, max_w, max_h, 0, &tw, &th);
        *ow = tw;
        *oh = th;
    }
    if (*ow < 1) *ow = 1;
    if (*oh < 1) *oh = 1;
    if (*ow > sw) *ow = sw;
    if (*oh > sh) *oh = sh;
}

static u32 tex_est_bytes(int w, int h)
{
    u32 stride = (u32)((w + 7) & ~7);
    return stride * (u32)(h + 1) * 4u;
}

static int check_header_limits(int sw, int sh, ImageLoadInfo *info)
{
    info->src_w = sw;
    info->src_h = sh;
    if (sw <= 0 || sh <= 0) {
        info_fail(info, IMG_ERR_CORRUPT, "Invalid image dimensions");
        return 0;
    }
    if (sw > IMG_VIEW_MAX_DIM || sh > IMG_VIEW_MAX_DIM) {
        info_fail(info, IMG_ERR_TOO_LARGE_DIM, "Image too large (%dx%d, max %dpx)", sw, sh, IMG_VIEW_MAX_DIM);
        return 0;
    }
    if ((u64)sw * (u64)sh > IMG_VIEW_MAX_PIXELS) {
        info_fail(info, IMG_ERR_TOO_LARGE_DIM, "Image too large (%dx%d, max 100 MP)", sw, sh);
        return 0;
    }
    return 1;
}

static int check_mem_budget(u64 est_bytes, const char *label, ImageLoadInfo *info)
{
    info->est_bytes = est_bytes > 0xFFFFFFFFULL ? 0xFFFFFFFFu : (u32)est_bytes;
    if (est_bytes > (u64)IMG_VIEW_MEM_BUDGET) {
        double mb = (double)est_bytes / (1024.0 * 1024.0);
        info_fail(info, IMG_ERR_TOO_LARGE_MEM, "%s too large (%dx%d, needs %.1f MB)",
                  label, info->src_w, info->src_h, mb);
        return 0;
    }
    return 1;
}

/* Streaming row-by-row area/box downscaler (zero divisions in inner pixel loop). */
typedef struct {
    int src_w, src_h;
    int dst_w, dst_h;
    u32 *dst;
    u32 *acc; /* dst_w * 4 */
    u32 *cnt; /* dst_w */
    int cur_dy;
    int rows_in_bucket;
} RowScaler;

static int rs_init(RowScaler *rs, int sw, int sh, int dw, int dh, u32 *dst)
{
    memset(rs, 0, sizeof(*rs));
    rs->src_w = sw;
    rs->src_h = sh;
    rs->dst_w = dw;
    rs->dst_h = dh;
    rs->dst = dst;
    rs->cur_dy = -1;
    if (sw == dw && sh == dh)
        return 1;
    rs->acc = calloc((size_t)dw * 4u, sizeof(u32));
    rs->cnt = calloc((size_t)dw, sizeof(u32));
    if (!rs->acc || !rs->cnt) {
        free(rs->acc);
        free(rs->cnt);
        rs->acc = NULL;
        rs->cnt = NULL;
        return 0;
    }
    return 1;
}

static void rs_flush(RowScaler *rs)
{
    if (rs->cur_dy < 0 || rs->rows_in_bucket <= 0 || !rs->acc || !rs->cnt)
        return;
    u32 *out = rs->dst + (size_t)rs->cur_dy * (size_t)rs->dst_w;
    for (int dx = 0; dx < rs->dst_w; dx++) {
        u32 n = rs->cnt[dx];
        if (!n)
            continue;
        u32 *a = rs->acc + (size_t)dx * 4u;
        out[dx] = RGBA(a[0] / n, a[1] / n, a[2] / n, a[3] / n);
        a[0] = a[1] = a[2] = a[3] = 0;
        rs->cnt[dx] = 0;
    }
    rs->rows_in_bucket = 0;
}

static void rs_push(RowScaler *rs, const u32 *src_row, int sy)
{
    if (sy < 0 || sy >= rs->src_h)
        return;
    int dy = (int)(((u64)sy * (u64)rs->dst_h) / (u64)rs->src_h);
    if (dy >= rs->dst_h)
        dy = rs->dst_h - 1;
    if (rs->src_w == rs->dst_w && rs->src_h == rs->dst_h) {
        memcpy(rs->dst + (size_t)dy * (size_t)rs->dst_w, src_row, (size_t)rs->dst_w * 4u);
        return;
    }
    if (rs->cur_dy >= 0 && dy != rs->cur_dy)
        rs_flush(rs);
    rs->cur_dy = dy;
    /* For very large vertical downscales (>4x), averaging 2 source rows per output row
     * keeps sharp anti-aliased output while cutting CPU work dramatically on 333 MHz MIPS. */
    if (rs->rows_in_bucket >= 2 && rs->src_h > rs->dst_h * 4)
        return;
    int sw = rs->src_w, dw = rs->dst_w;
    int dx = 0, err = 0;
    u32 *acc = rs->acc;
    u32 *cnt = rs->cnt;
    for (int sx = 0; sx < sw; sx++) {
        u32 c = src_row[sx];
        u32 *a = acc + (size_t)dx * 4u;
        a[0] += c & 0xFFu;
        a[1] += (c >> 8) & 0xFFu;
        a[2] += (c >> 16) & 0xFFu;
        a[3] += (c >> 24) & 0xFFu;
        cnt[dx]++;
        err += dw;
        if (err >= sw) {
            err -= sw;
            if (dx + 1 < dw)
                dx++;
        }
    }
    rs->rows_in_bucket++;
}

/* Direct horizontal box-average into a single output row (for out-of-order interlaced GIFs). */
static void rs_push_direct(RowScaler *rs, const u32 *src_row, int sy)
{
    if (sy < 0 || sy >= rs->src_h)
        return;
    int dy = (int)(((u64)sy * (u64)rs->dst_h) / (u64)rs->src_h);
    if (dy >= rs->dst_h)
        dy = rs->dst_h - 1;
    if (rs->src_w == rs->dst_w) {
        memcpy(rs->dst + (size_t)dy * (size_t)rs->dst_w, src_row, (size_t)rs->dst_w * 4u);
        return;
    }
    rs->cur_dy = dy;
    rs->rows_in_bucket = 0;
    int sw = rs->src_w, dw = rs->dst_w;
    int dx = 0, err = 0;
    u32 *acc = rs->acc;
    u32 *cnt = rs->cnt;
    for (int sx = 0; sx < sw; sx++) {
        u32 c = src_row[sx];
        u32 *a = acc + (size_t)dx * 4u;
        a[0] += c & 0xFFu;
        a[1] += (c >> 8) & 0xFFu;
        a[2] += (c >> 16) & 0xFFu;
        a[3] += (c >> 24) & 0xFFu;
        cnt[dx]++;
        err += dw;
        if (err >= sw) {
            err -= sw;
            if (dx + 1 < dw)
                dx++;
        }
    }
    rs->rows_in_bucket = 1;
    rs_flush(rs);
}

static void rs_free(RowScaler *rs)
{
    free(rs->acc);
    free(rs->cnt);
    rs->acc = NULL;
    rs->cnt = NULL;
}

/* --- Streaming JPEG decoder (libjpeg-turbo scale_num / scale_denom) --- */

static int load_jpeg_file(FILE *fp, int max_w, int max_h, int cover, Image *out, ImageLoadInfo *info)
{
    struct jpeg_decompress_struct cinfo;
    JpegError err;
    u8 *volatile raw_row = NULL;
    u32 *volatile rgba_row = NULL;
    RowScaler rs;
    memset(&rs, 0, sizeof(rs));
    volatile int rs_up = 0;
    volatile int created = 0;
    out->px = NULL;

    cinfo.err = jpeg_std_error(&err.pub);
    err.pub.error_exit = jpeg_fail;
    err.pub.emit_message = jpeg_quiet;
    if (setjmp(err.jump)) {
        if (created)
            jpeg_destroy_decompress(&cinfo);
        if (rs_up)
            rs_free(&rs);
        free((void *)raw_row);
        free((void *)rgba_row);
        img_free(out);
        if (info->status == IMG_OK)
            info_fail(info, IMG_ERR_CORRUPT, info->src_w > 0 ? "Corrupt JPEG (%dx%d)" : "Corrupt JPEG",
                      info->src_w, info->src_h);
        return 0;
    }

    jpeg_create_decompress(&cinfo);
    created = 1;
    jpeg_stdio_src(&cinfo, fp);
    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
        info_fail(info, IMG_ERR_CORRUPT, "Invalid JPEG header");
        longjmp(err.jump, 1);
    }

    int sw = (int)cinfo.image_width, sh = (int)cinfo.image_height;
    if (!check_header_limits(sw, sh, info)) {
        jpeg_destroy_decompress(&cinfo);
        return 0;
    }

    int ow = 0, oh = 0;
    fit_dims(sw, sh, max_w, max_h, cover, &ow, &oh);
    info->out_w = ow;
    info->out_h = oh;

    /* Choose smallest libjpeg IDCT scale fraction (1/8..8/8) that still covers ow x oh. */
    unsigned int best_num = 8;
    if (sw > ow || sh > oh) {
        for (unsigned int num = 1; num <= 8; num++) {
            cinfo.scale_num = num;
            cinfo.scale_denom = 8;
            jpeg_calc_output_dimensions(&cinfo);
            if ((int)cinfo.output_width >= ow && (int)cinfo.output_height >= oh) {
                best_num = num;
                break;
            }
        }
    }
    cinfo.scale_num = best_num;
    cinfo.scale_denom = 8;
    if (cinfo.jpeg_color_space == JCS_CMYK || cinfo.jpeg_color_space == JCS_YCCK)
        cinfo.out_color_space = JCS_CMYK;
    else
        cinfo.out_color_space = JCS_RGB;
    cinfo.dct_method = JDCT_IFAST;
    jpeg_calc_output_dimensions(&cinfo);

    int dw = (int)cinfo.output_width, dh = (int)cinfo.output_height;
    if (dw <= 0 || dh <= 0) {
        info_fail(info, IMG_ERR_CORRUPT, "Invalid JPEG dimensions (%dx%d)", sw, sh);
        longjmp(err.jump, 1);
    }
    if (ow > dw) ow = dw;
    if (oh > dh) oh = dh;
    info->dec_w = dw;
    info->dec_h = dh;
    info->out_w = ow;
    info->out_h = oh;
    info->path = (dw < sw || dh < sh || ow < sw || oh < sh) ? IMG_PATH_SCALED : IMG_PATH_FULL;

    /* Estimate libjpeg + streaming working RAM before allocating anything. */
    u64 lib_bytes = 64u * 1024u + (u64)dw * 16u * 4u + (u64)sw * 16u * 3u;
    if (cinfo.progressive_mode) {
        /* Progressive JPEG must buffer all DCT coefficient arrays in RAM. */
        int mh = cinfo.max_h_samp_factor > 0 ? cinfo.max_h_samp_factor : 1;
        int mv = cinfo.max_v_samp_factor > 0 ? cinfo.max_v_samp_factor : 1;
        u64 mcu_w = ((u64)sw + (u64)mh * 8u - 1u) / ((u64)mh * 8u);
        u64 mcu_h = ((u64)sh + (u64)mv * 8u - 1u) / ((u64)mv * 8u);
        u64 dct_bytes = 0;
        for (int ci = 0; ci < cinfo.num_components; ci++) {
            u64 bw = mcu_w * (u64)(cinfo.comp_info[ci].h_samp_factor > 0 ? cinfo.comp_info[ci].h_samp_factor : 1);
            u64 bh = mcu_h * (u64)(cinfo.comp_info[ci].v_samp_factor > 0 ? cinfo.comp_info[ci].v_samp_factor : 1);
            dct_bytes += bw * bh * 64u * sizeof(JCOEF);
        }
        lib_bytes += dct_bytes;
    }
    u64 row_bytes = (u64)dw * 4u + (u64)dw * 4u;
    u64 scaler_bytes = (dw == ow && dh == oh) ? 0u : (u64)ow * 20u;
    u64 out_bytes = (u64)ow * (u64)oh * 4u;
    u64 est_bytes = IMG_IO_BUF_BYTES + lib_bytes + row_bytes + scaler_bytes + out_bytes + tex_est_bytes(ow, oh);
    if (!check_mem_budget(est_bytes, cinfo.progressive_mode ? "Progressive JPEG" : "JPEG", info)) {
        jpeg_destroy_decompress(&cinfo);
        return 0;
    }

    jpeg_start_decompress(&cinfo);
    int comps = cinfo.output_components;
    if ((comps != 3 && comps != 4) || (int)cinfo.output_width != dw || (int)cinfo.output_height != dh) {
        info_fail(info, IMG_ERR_UNSUPPORTED, "Unsupported JPEG color format (%dx%d)", sw, sh);
        longjmp(err.jump, 1);
    }

    out->w = ow;
    out->h = oh;
    out->px = malloc((size_t)ow * (size_t)oh * 4u);
    raw_row = malloc((size_t)dw * (size_t)comps);
    rgba_row = malloc((size_t)dw * 4u);
    if (!out->px || !raw_row || !rgba_row || !rs_init(&rs, dw, dh, ow, oh, out->px)) {
        info_fail(info, IMG_ERR_OOM, "Out of memory decoding JPEG (%dx%d)", sw, sh);
        longjmp(err.jump, 1);
    }
    rs_up = 1;

    while (cinfo.output_scanline < cinfo.output_height) {
        int y = (int)cinfo.output_scanline;
        JSAMPROW rows[1] = { (u8 *)raw_row };
        jpeg_read_scanlines(&cinfo, rows, 1);
        const u8 *src = (const u8 *)raw_row;
        u32 *dst = (u32 *)rgba_row;
        if (comps == 3) {
            for (int x = 0; x < dw; x++)
                dst[x] = RGBA(src[x * 3], src[x * 3 + 1], src[x * 3 + 2], 255);
        } else {
            /* Adobe-style inverted CMYK/YCCK -> RGB */
            for (int x = 0; x < dw; x++) {
                u32 c = src[x * 4], m = src[x * 4 + 1], yk = src[x * 4 + 2], k = src[x * 4 + 3];
                dst[x] = RGBA((c * k + 127u) / 255u, (m * k + 127u) / 255u, (yk * k + 127u) / 255u, 255);
            }
        }
        rs_push(&rs, dst, y);
    }
    rs_flush(&rs);
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    rs_free(&rs);
    free((void *)raw_row);
    free((void *)rgba_row);

    info->peak_bytes = (u32)(IMG_IO_BUF_BYTES + lib_bytes + (u64)dw * (u64)comps + (u64)dw * 4u + scaler_bytes + out_bytes);
    info->status = IMG_OK;
    return 1;
}

/* --- Streaming PNG decoder (libpng row-by-row with Adam7 budget check) --- */

static int load_png_file(FILE *fp, int max_w, int max_h, int cover, Image *out, ImageLoadInfo *info)
{
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!png) {
        info_fail(info, IMG_ERR_OOM, "Out of memory initializing PNG decoder");
        return 0;
    }
    png_infop pinfo = png_create_info_struct(png);
    if (!pinfo) {
        png_destroy_read_struct(&png, NULL, NULL);
        info_fail(info, IMG_ERR_OOM, "Out of memory initializing PNG info");
        return 0;
    }

    u8 *volatile row = NULL;
    u32 *volatile full_buf = NULL;
    png_bytep *volatile row_ptrs = NULL;
    RowScaler rs;
    memset(&rs, 0, sizeof(rs));
    volatile int rs_up = 0;
    out->px = NULL;

    if (setjmp(png_jmpbuf(png))) {
        png_destroy_read_struct(&png, &pinfo, NULL);
        if (rs_up)
            rs_free(&rs);
        free((void *)row);
        free((void *)full_buf);
        free((void *)row_ptrs);
        img_free(out);
        if (info->status == IMG_OK)
            info_fail(info, IMG_ERR_CORRUPT, info->src_w > 0 ? "Corrupt PNG (%dx%d)" : "Corrupt PNG",
                      info->src_w, info->src_h);
        return 0;
    }

    png_init_io(png, fp);
    png_read_info(png, pinfo);

    int sw = (int)png_get_image_width(png, pinfo);
    int sh = (int)png_get_image_height(png, pinfo);
    if (!check_header_limits(sw, sh, info)) {
        png_destroy_read_struct(&png, &pinfo, NULL);
        return 0;
    }

    int interlace = png_get_interlace_type(png, pinfo);
    int ow = 0, oh = 0;
    fit_dims(sw, sh, max_w, max_h, cover, &ow, &oh);
    info->out_w = ow;
    info->out_h = oh;
    info->dec_w = (interlace != PNG_INTERLACE_NONE) ? sw : ow;
    info->dec_h = (interlace != PNG_INTERLACE_NONE) ? sh : oh;
    info->path = (ow < sw || oh < sh) ? IMG_PATH_SCALED : IMG_PATH_FULL;

    u64 scaler_bytes = (sw == ow && sh == oh) ? 0u : (u64)ow * 20u;
    u64 out_bytes = (u64)ow * (u64)oh * 4u;
    u64 work_bytes;
    if (interlace != PNG_INTERLACE_NONE) {
        work_bytes = 64u * 1024u + (u64)sw * (u64)sh * 4u + (u64)sh * sizeof(png_bytep);
    } else {
        work_bytes = 64u * 1024u + (u64)sw * 4u * 3u;
    }
    u64 est_bytes = IMG_IO_BUF_BYTES + work_bytes + scaler_bytes + out_bytes + tex_est_bytes(ow, oh);
    if (!check_mem_budget(est_bytes, interlace != PNG_INTERLACE_NONE ? "Interlaced PNG" : "PNG", info)) {
        png_destroy_read_struct(&png, &pinfo, NULL);
        return 0;
    }

    png_set_expand(png);
    png_set_strip_16(png);
    png_set_gray_to_rgb(png);
    png_set_add_alpha(png, 0xFF, PNG_FILLER_AFTER);
    if (interlace != PNG_INTERLACE_NONE)
        png_set_interlace_handling(png);
    png_read_update_info(png, pinfo);

    out->w = ow;
    out->h = oh;
    out->px = malloc((size_t)ow * (size_t)oh * 4u);
    if (!out->px || !rs_init(&rs, sw, sh, ow, oh, out->px)) {
        info_fail(info, IMG_ERR_OOM, "Out of memory decoding PNG (%dx%d)", sw, sh);
        longjmp(png_jmpbuf(png), 1);
    }
    rs_up = 1;

    if (interlace != PNG_INTERLACE_NONE) {
        full_buf = malloc((size_t)sw * (size_t)sh * 4u);
        row_ptrs = malloc((size_t)sh * sizeof(png_bytep));
        if (!full_buf || !row_ptrs) {
            info_fail(info, IMG_ERR_OOM, "Out of memory decoding interlaced PNG (%dx%d)", sw, sh);
            longjmp(png_jmpbuf(png), 1);
        }
        for (int y = 0; y < sh; y++)
            row_ptrs[y] = (png_bytep)((u32 *)full_buf + (size_t)y * (size_t)sw);
        png_read_image(png, (png_bytepp)row_ptrs);
        for (int y = 0; y < sh; y++)
            rs_push(&rs, (const u32 *)full_buf + (size_t)y * (size_t)sw, y);
        rs_flush(&rs);
    } else {
        row = malloc((size_t)sw * 4u);
        if (!row) {
            info_fail(info, IMG_ERR_OOM, "Out of memory decoding PNG row (%dx%d)", sw, sh);
            longjmp(png_jmpbuf(png), 1);
        }
        for (int y = 0; y < sh; y++) {
            png_read_row(png, (png_bytep)row, NULL);
            rs_push(&rs, (const u32 *)row, y);
        }
        rs_flush(&rs);
    }

    png_destroy_read_struct(&png, &pinfo, NULL);
    rs_free(&rs);
    free((void *)row);
    free((void *)full_buf);
    free((void *)row_ptrs);

    info->peak_bytes = (u32)(IMG_IO_BUF_BYTES + work_bytes + scaler_bytes + out_bytes);
    info->status = IMG_OK;
    return 1;
}

/* --- Streaming BMP decoder (1/4/8/16/24/32-bit, RGB/Bitfields/RLE8) --- */

static u8 bmp_extract_mask(u32 val, u32 mask)
{
    if (!mask)
        return 0;
    int shift = 0;
    while (((mask >> shift) & 1u) == 0 && shift < 32)
        shift++;
    u32 m = mask >> shift;
    if (!m)
        return 0;
    u32 v = (val & mask) >> shift;
    return (u8)((v * 255u + m / 2u) / m);
}

static void bmp_unpack_row(const u8 *src, u32 *dst, int w, int bpp, const u32 *pal,
                           int has_masks, u32 rmask, u32 gmask, u32 bmask)
{
    if (bpp == 24) {
        for (int x = 0; x < w; x++) {
            const u8 *p = src + (size_t)x * 3u;
            dst[x] = RGBA(p[2], p[1], p[0], 255);
        }
    } else if (bpp == 32) {
        for (int x = 0; x < w; x++) {
            if (has_masks) {
                u32 v = le32(src + (size_t)x * 4u);
                dst[x] = RGBA(bmp_extract_mask(v, rmask), bmp_extract_mask(v, gmask),
                              bmp_extract_mask(v, bmask), 255);
            } else {
                const u8 *p = src + (size_t)x * 4u;
                dst[x] = RGBA(p[2], p[1], p[0], 255);
            }
        }
    } else if (bpp == 16) {
        for (int x = 0; x < w; x++) {
            u32 v = le16(src + (size_t)x * 2u);
            if (has_masks) {
                dst[x] = RGBA(bmp_extract_mask(v, rmask), bmp_extract_mask(v, gmask),
                              bmp_extract_mask(v, bmask), 255);
            } else {
                u8 r = (u8)(((v >> 10) & 31u) * 255u / 31u);
                u8 g = (u8)(((v >> 5) & 31u) * 255u / 31u);
                u8 b = (u8)((v & 31u) * 255u / 31u);
                dst[x] = RGBA(r, g, b, 255);
            }
        }
    } else if (bpp == 8) {
        for (int x = 0; x < w; x++)
            dst[x] = pal[src[x]];
    } else if (bpp == 4) {
        for (int x = 0; x < w; x++) {
            u8 idx = (x & 1) ? (src[x >> 1] & 0x0Fu) : ((src[x >> 1] >> 4) & 0x0Fu);
            dst[x] = pal[idx];
        }
    } else if (bpp == 1) {
        for (int x = 0; x < w; x++) {
            u8 idx = (src[x >> 3] >> (7 - (x & 7))) & 1u;
            dst[x] = pal[idx];
        }
    }
}

static int load_bmp_file(FILE *fp, int max_w, int max_h, int cover, Image *out, ImageLoadInfo *info)
{
    u8 hdr[54];
    if (fread(hdr, 1, sizeof(hdr), fp) != sizeof(hdr) || hdr[0] != 'B' || hdr[1] != 'M') {
        info_fail(info, IMG_ERR_CORRUPT, "Invalid BMP header");
        return 0;
    }
    u32 off = le32(hdr + 10);
    u32 dib = le32(hdr + 14);
    int sw = (int)le32(hdr + 18);
    int h_raw = (int)le32(hdr + 22);
    int top_down = h_raw < 0;
    int sh = (h_raw == -2147483647 - 1) ? 0 : (top_down ? -h_raw : h_raw);
    u16 planes = le16(hdr + 26);
    u16 bpp = le16(hdr + 28);
    u32 comp = le32(hdr + 30);
    u32 clr_used = le32(hdr + 46);

    if (!check_header_limits(sw, sh, info))
        return 0;
    if (dib < 40 || planes != 1 ||
        (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32) ||
        (comp != 0 && comp != 1 && comp != 3)) {
        info_fail(info, IMG_ERR_UNSUPPORTED, "Unsupported BMP format (%dx%d, %u-bit)", sw, sh, (unsigned)bpp);
        return 0;
    }
    if (comp == 1 && bpp != 8) {
        info_fail(info, IMG_ERR_UNSUPPORTED, "Unsupported RLE BMP (%dx%d, %u-bit)", sw, sh, (unsigned)bpp);
        return 0;
    }

    int has_masks = 0;
    u32 rmask = 0, gmask = 0, bmask = 0;
    if (comp == 3 && (bpp == 16 || bpp == 32)) {
        u8 mbuf[12];
        if (fseek(fp, 54, SEEK_SET) != 0 || fread(mbuf, 1, 12, fp) != 12) {
            info_fail(info, IMG_ERR_CORRUPT, "Truncated BMP masks (%dx%d)", sw, sh);
            return 0;
        }
        rmask = le32(mbuf);
        gmask = le32(mbuf + 4);
        bmask = le32(mbuf + 8);
        has_masks = 1;
    }

    u32 pal[256];
    memset(pal, 0, sizeof(pal));
    if (bpp <= 8) {
        u32 ncolors = clr_used > 0 ? clr_used : (1u << bpp);
        if (ncolors > 256)
            ncolors = 256;
        if (fseek(fp, (long)(14u + dib), SEEK_SET) != 0) {
            info_fail(info, IMG_ERR_CORRUPT, "Corrupt BMP palette (%dx%d)", sw, sh);
            return 0;
        }
        for (u32 i = 0; i < ncolors; i++) {
            u8 c[4];
            if (fread(c, 1, 4, fp) != 4) {
                info_fail(info, IMG_ERR_CORRUPT, "Truncated BMP palette (%dx%d)", sw, sh);
                return 0;
            }
            pal[i] = RGBA(c[2], c[1], c[0], 255);
        }
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
        info_fail(info, IMG_ERR_IO, "Cannot determine BMP file size");
        return 0;
    }
    long fsize_l = ftell(fp);
    if (fsize_l <= 0 || (u64)off >= (u64)fsize_l) {
        info_fail(info, IMG_ERR_CORRUPT, "Truncated BMP file (%dx%d)", sw, sh);
        return 0;
    }
    u64 file_size = (u64)fsize_l;
    u64 row_bytes = (((u64)sw * (u64)bpp + 31u) / 32u) * 4u;
    if (comp != 1 && (u64)off + row_bytes * (u64)sh > file_size) {
        info_fail(info, IMG_ERR_CORRUPT, "Truncated BMP pixel data (%dx%d)", sw, sh);
        return 0;
    }

    int ow = 0, oh = 0;
    fit_dims(sw, sh, max_w, max_h, cover, &ow, &oh);
    info->dec_w = ow;
    info->dec_h = oh;
    info->out_w = ow;
    info->out_h = oh;
    info->path = (ow < sw || oh < sh) ? IMG_PATH_SCALED : IMG_PATH_FULL;

    u64 scaler_bytes = (sw == ow && sh == oh) ? 0u : (u64)ow * 20u;
    u64 out_bytes = (u64)ow * (u64)oh * 4u;
    u64 work_bytes = (comp == 1 ? (u64)sw : row_bytes) + (u64)sw * 4u;
    u64 est_bytes = IMG_IO_BUF_BYTES + work_bytes + scaler_bytes + out_bytes + tex_est_bytes(ow, oh);
    if (!check_mem_budget(est_bytes, "BMP", info))
        return 0;

    out->w = ow;
    out->h = oh;
    out->px = calloc((size_t)ow * (size_t)oh, 4u);
    u8 *raw_row = malloc(comp == 1 ? (size_t)sw : (size_t)row_bytes);
    u32 *rgba_row = malloc((size_t)sw * 4u);
    RowScaler rs;
    int rs_ok = out->px && raw_row && rgba_row && rs_init(&rs, sw, sh, ow, oh, out->px);
    if (!rs_ok) {
        free(raw_row);
        free(rgba_row);
        img_free(out);
        info_fail(info, IMG_ERR_OOM, "Out of memory decoding BMP (%dx%d)", sw, sh);
        return 0;
    }

    int ok = 1;
    if (comp == 1) {
        /* BI_RLE8 streaming row decode */
        if (fseek(fp, (long)off, SEEK_SET) != 0) {
            ok = 0;
        } else {
            int x = 0, y = 0;
            memset(raw_row, 0, (size_t)sw);
            while (y < sh) {
                int c0 = fgetc(fp), c1 = fgetc(fp);
                if (c0 == EOF || c1 == EOF)
                    break;
                if (c0 > 0) {
                    for (int k = 0; k < c0 && x < sw; k++)
                        raw_row[x++] = (u8)c1;
                } else if (c1 == 0) { /* EOL */
                    int sy = top_down ? y : (sh - 1 - y);
                    bmp_unpack_row(raw_row, rgba_row, sw, 8, pal, 0, 0, 0, 0);
                    rs_push(&rs, rgba_row, sy);
                    x = 0;
                    y++;
                    memset(raw_row, 0, (size_t)sw);
                } else if (c1 == 1) { /* EOB */
                    if (x > 0) {
                        int sy = top_down ? y : (sh - 1 - y);
                        bmp_unpack_row(raw_row, rgba_row, sw, 8, pal, 0, 0, 0, 0);
                        rs_push(&rs, rgba_row, sy);
                    }
                    break;
                } else if (c1 == 2) { /* delta */
                    int dx = fgetc(fp), dy = fgetc(fp);
                    if (dx == EOF || dy == EOF)
                        break;
                    if (dy > 0) {
                        int sy = top_down ? y : (sh - 1 - y);
                        bmp_unpack_row(raw_row, rgba_row, sw, 8, pal, 0, 0, 0, 0);
                        rs_push(&rs, rgba_row, sy);
                        y += dy;
                        memset(raw_row, 0, (size_t)sw);
                    }
                    x += dx;
                    if (x > sw) x = sw;
                } else { /* absolute mode: c1 literal bytes, padded to 2-byte boundary */
                    for (int k = 0; k < c1; k++) {
                        int v = fgetc(fp);
                        if (v == EOF) { ok = 0; break; }
                        if (x < sw) raw_row[x++] = (u8)v;
                    }
                    if (!ok) break;
                    if (c1 & 1) (void)fgetc(fp);
                }
            }
            rs_flush(&rs);
        }
    } else if (sh > oh * 4 && row_bytes * (u64)sh > 8u * 1024u * 1024u) {
        /* Huge uncompressed BMP (>8 MB, e.g. 6000x4000 72 MB): seek to 2 sample rows per
         * output row so Memory Stick I/O finishes in ~1 s instead of reading 72 MB. */
        for (int dy = 0; dy < oh && ok; dy++) {
            int sy_list[2];
            sy_list[0] = (int)(((u64)dy * (u64)sh) / (u64)oh);
            sy_list[1] = (int)((((u64)dy * 2u + 1u) * (u64)sh) / ((u64)oh * 2u));
            int n_samp = sy_list[1] != sy_list[0] && sy_list[1] < sh ? 2 : 1;
            for (int k = 0; k < n_samp; k++) {
                int sy = sy_list[k];
                int frow = top_down ? sy : (sh - 1 - sy);
                u64 pos = (u64)off + (u64)frow * row_bytes;
                if (fseek(fp, (long)pos, SEEK_SET) != 0 || fread(raw_row, 1, (size_t)row_bytes, fp) != (size_t)row_bytes) {
                    ok = 0;
                    break;
                }
                bmp_unpack_row(raw_row, rgba_row, sw, bpp, pal, has_masks, rmask, gmask, bmask);
                rs_push(&rs, rgba_row, sy);
            }
        }
        rs_flush(&rs);
    } else {
        /* Sequential forward read (zero backward seeks even for bottom-up BMPs). */
        if (fseek(fp, (long)off, SEEK_SET) != 0) {
            ok = 0;
        } else {
            for (int frow = 0; frow < sh; frow++) {
                if (fread(raw_row, 1, (size_t)row_bytes, fp) != (size_t)row_bytes) {
                    ok = 0;
                    break;
                }
                int sy = top_down ? frow : (sh - 1 - frow);
                bmp_unpack_row(raw_row, rgba_row, sw, bpp, pal, has_masks, rmask, gmask, bmask);
                rs_push(&rs, rgba_row, sy);
            }
            rs_flush(&rs);
        }
    }

    rs_free(&rs);
    free(raw_row);
    free(rgba_row);
    if (!ok) {
        img_free(out);
        info_fail(info, IMG_ERR_CORRUPT, "Corrupt BMP data (%dx%d)", sw, sh);
        return 0;
    }
    info->peak_bytes = (u32)(IMG_IO_BUF_BYTES + work_bytes + scaler_bytes + out_bytes);
    info->status = IMG_OK;
    return 1;
}

/* --- Self-contained streaming GIF87a / GIF89a first-frame decoder --- */

typedef struct {
    FILE *fp;
    u8 blk[256];
    int blk_len, blk_pos;
    int done;
    u32 bits;
    int nbits;
} GifBits;

static int gif_next_code(GifBits *gb, int code_size)
{
    while (gb->nbits < code_size) {
        if (gb->blk_pos >= gb->blk_len) {
            if (gb->done)
                return -1;
            int n = fgetc(gb->fp);
            if (n == EOF || n <= 0) {
                gb->done = 1;
                return -1;
            }
            if ((int)fread(gb->blk, 1, (size_t)n, gb->fp) != n) {
                gb->done = 1;
                return -1;
            }
            gb->blk_len = n;
            gb->blk_pos = 0;
        }
        gb->bits |= (u32)gb->blk[gb->blk_pos++] << gb->nbits;
        gb->nbits += 8;
    }
    int code = (int)(gb->bits & ((1u << code_size) - 1u));
    gb->bits >>= code_size;
    gb->nbits -= code_size;
    return code;
}

static int gif_skip_subblocks(FILE *fp)
{
    for (;;) {
        int n = fgetc(fp);
        if (n == EOF)
            return 0;
        if (n == 0)
            return 1;
        if (fseek(fp, n, SEEK_CUR) != 0)
            return 0;
    }
}

static int load_gif_file(FILE *fp, int max_w, int max_h, int cover, Image *out, ImageLoadInfo *info)
{
    u8 hdr[13];
    if (fread(hdr, 1, 13, fp) != 13 ||
        (memcmp(hdr, "GIF87a", 6) != 0 && memcmp(hdr, "GIF89a", 6) != 0)) {
        info_fail(info, IMG_ERR_CORRUPT, "Invalid GIF header");
        return 0;
    }
    int sw = (int)le16(hdr + 6);
    int sh = (int)le16(hdr + 8);
    u8 gflags = hdr[10];
    u8 bg_idx = hdr[11];

    if (!check_header_limits(sw, sh, info))
        return 0;

    u32 gct[256];
    for (int i = 0; i < 256; i++)
        gct[i] = RGBA(0, 0, 0, 255);
    int has_gct = (gflags & 0x80) != 0;
    if (has_gct) {
        int n = 1 << ((gflags & 7) + 1);
        u8 rgb[768];
        if ((int)fread(rgb, 1, (size_t)n * 3u, fp) != n * 3) {
            info_fail(info, IMG_ERR_CORRUPT, "Truncated GIF color table (%dx%d)", sw, sh);
            return 0;
        }
        for (int i = 0; i < n; i++)
            gct[i] = RGBA(rgb[i * 3], rgb[i * 3 + 1], rgb[i * 3 + 2], 255);
    }

    /* Scan extension blocks until the first Image Descriptor (0x2C). */
    int has_trans = 0, trans_idx = -1;
    int found_img = 0;
    u8 idesc[9];
    while (!found_img) {
        int b = fgetc(fp);
        if (b == EOF || b == 0x3B)
            break;
        if (b == 0x21) {
            int label = fgetc(fp);
            if (label == EOF)
                break;
            if (label == 0xF9) {
                u8 gce[6];
                int len = fgetc(fp);
                if (len == 4 && fread(gce, 1, 4, fp) == 4) {
                    has_trans = (gce[0] & 1) != 0;
                    trans_idx = gce[3];
                    (void)gif_skip_subblocks(fp);
                } else if (len > 0) {
                    if (fseek(fp, len, SEEK_CUR) != 0 || !gif_skip_subblocks(fp))
                        break;
                }
            } else {
                if (!gif_skip_subblocks(fp))
                    break;
            }
        } else if (b == 0x2C) {
            if (fread(idesc, 1, 9, fp) == 9)
                found_img = 1;
            break;
        }
    }
    if (!found_img) {
        info_fail(info, IMG_ERR_CORRUPT, "No image frame in GIF (%dx%d)", sw, sh);
        return 0;
    }

    int ix = (int)le16(idesc), iy = (int)le16(idesc + 2);
    int iw = (int)le16(idesc + 4), ih = (int)le16(idesc + 6);
    u8 iflags = idesc[8];
    int interlaced = (iflags & 0x40) != 0;
    if (iw <= 0 || ih <= 0 || ix + iw > sw || iy + ih > sh) {
        /* Clamp malformed sub-rect safely to canvas */
        if (iw <= 0 || ih <= 0) {
            info_fail(info, IMG_ERR_CORRUPT, "Invalid GIF frame bounds (%dx%d)", sw, sh);
            return 0;
        }
    }

    u32 lct[256];
    const u32 *pal = gct;
    if (iflags & 0x80) {
        int n = 1 << ((iflags & 7) + 1);
        u8 rgb[768];
        if ((int)fread(rgb, 1, (size_t)n * 3u, fp) != n * 3) {
            info_fail(info, IMG_ERR_CORRUPT, "Truncated GIF local palette (%dx%d)", sw, sh);
            return 0;
        }
        for (int i = 0; i < 256; i++)
            lct[i] = RGBA(0, 0, 0, 255);
        for (int i = 0; i < n; i++)
            lct[i] = RGBA(rgb[i * 3], rgb[i * 3 + 1], rgb[i * 3 + 2], 255);
        pal = lct;
    }

    int min_cs = fgetc(fp);
    if (min_cs == EOF || min_cs < 2 || min_cs > 8) {
        info_fail(info, IMG_ERR_CORRUPT, "Invalid GIF LZW code size (%dx%d)", sw, sh);
        return 0;
    }

    int ow = 0, oh = 0;
    fit_dims(sw, sh, max_w, max_h, cover, &ow, &oh);
    info->dec_w = ow;
    info->dec_h = oh;
    info->out_w = ow;
    info->out_h = oh;
    info->path = (ow < sw || oh < sh) ? IMG_PATH_SCALED : IMG_PATH_FULL;

    u64 lzw_bytes = 4096u * (sizeof(u16) + 2u); /* 16 KB */
    u64 row_bytes = (u64)sw * 4u;
    u64 scaler_bytes = (sw == ow && sh == oh) ? 0u : (u64)ow * 20u;
    u64 out_bytes = (u64)ow * (u64)oh * 4u;
    u64 est_bytes = IMG_IO_BUF_BYTES + lzw_bytes + row_bytes + scaler_bytes + out_bytes + tex_est_bytes(ow, oh);
    if (!check_mem_budget(est_bytes, "GIF", info))
        return 0;

    out->w = ow;
    out->h = oh;
    out->px = malloc((size_t)ow * (size_t)oh * 4u);
    u16 *prefix = malloc(4096u * sizeof(u16));
    u8 *suffix = malloc(4096u);
    u8 *stack = malloc(4096u);
    u32 *row = malloc((size_t)sw * 4u);
    RowScaler rs;
    int rs_ok = out->px && prefix && suffix && stack && row && rs_init(&rs, sw, sh, ow, oh, out->px);
    if (!rs_ok) {
        free(prefix);
        free(suffix);
        free(stack);
        free(row);
        img_free(out);
        info_fail(info, IMG_ERR_OOM, "Out of memory decoding GIF (%dx%d)", sw, sh);
        return 0;
    }

    u32 bg_col = (has_gct && (!has_trans || bg_idx != trans_idx)) ? gct[bg_idx] : RGBA(16, 17, 22, 255);
    for (int i = 0; i < ow * oh; i++)
        out->px[i] = bg_col;
    for (int x = 0; x < sw; x++)
        row[x] = bg_col;

    /* Push leading background rows above iy when non-interlaced. */
    if (!interlaced) {
        for (int sy = 0; sy < iy && sy < sh; sy++)
            rs_push(&rs, row, sy);
    }

    int clear_code = 1 << min_cs;
    int eoi_code = clear_code + 1;
    int next_code = eoi_code + 1;
    int code_size = min_cs + 1;
    int prev_code = -1;
    u8 first_char = 0;

    static const int il_start[4] = { 0, 4, 2, 1 };
    static const int il_step[4]  = { 8, 8, 4, 2 };
    int pass = 0, ry = 0, rx = 0;
    int total_rows_emitted = 0;
    GifBits gb;
    memset(&gb, 0, sizeof(gb));
    gb.fp = fp;

    for (;;) {
        int code = gif_next_code(&gb, code_size);
        if (code < 0 || code == eoi_code)
            break;
        if (code == clear_code) {
            code_size = min_cs + 1;
            next_code = eoi_code + 1;
            prev_code = -1;
            continue;
        }
        int cur = code;
        int sp = 0;
        if (cur >= next_code) {
            if (cur != next_code || prev_code < 0)
                break;
            stack[sp++] = first_char;
            cur = prev_code;
        }
        while (cur >= clear_code) {
            if (cur >= 4096 || sp >= 4095) {
                sp = -1;
                break;
            }
            stack[sp++] = suffix[cur];
            cur = prefix[cur];
        }
        if (sp < 0 || cur >= clear_code)
            break;
        first_char = (u8)cur;
        stack[sp++] = first_char;

        if (prev_code >= 0 && next_code < 4096) {
            prefix[next_code] = (u16)prev_code;
            suffix[next_code] = first_char;
            next_code++;
            if (next_code >= (1 << code_size) && code_size < 12)
                code_size++;
        }
        prev_code = code;

        while (sp > 0 && ry < ih) {
            u8 idx = stack[--sp];
            int cx = ix + rx;
            if (cx >= 0 && cx < sw) {
                if (!(has_trans && (int)idx == trans_idx))
                    row[cx] = pal[idx];
                else
                    row[cx] = bg_col;
            }
            if (++rx >= iw) {
                int sy = iy + ry;
                if (sy >= 0 && sy < sh) {
                    if (interlaced)
                        rs_push_direct(&rs, row, sy);
                    else
                        rs_push(&rs, row, sy);
                    total_rows_emitted++;
                }
                for (int x = 0; x < sw; x++)
                    row[x] = bg_col;
                rx = 0;
                if (interlaced) {
                    ry += il_step[pass];
                    while (ry >= ih && pass < 3) {
                        pass++;
                        ry = il_start[pass];
                    }
                } else {
                    ry++;
                }
            }
        }
        if (ry >= ih && (!interlaced || pass >= 3))
            break;
    }

    if (!interlaced) {
        for (int sy = iy + ry; sy < sh; sy++)
            rs_push(&rs, row, sy);
        rs_flush(&rs);
    }

    rs_free(&rs);
    free(prefix);
    free(suffix);
    free(stack);
    free(row);

    if (total_rows_emitted == 0) {
        img_free(out);
        info_fail(info, IMG_ERR_CORRUPT, "Corrupt GIF LZW stream (%dx%d)", sw, sh);
        return 0;
    }

    info->peak_bytes = (u32)(IMG_IO_BUF_BYTES + lzw_bytes + row_bytes + scaler_bytes + out_bytes);
    info->status = IMG_OK;
    return 1;
}

/* --- Self-contained streaming Baseline TIFF decoder (None / PackBits / Deflate) --- */

static u16 tiff_u16(const u8 *p, int be) { return be ? (u16)((p[0] << 8) | p[1]) : le16(p); }
static u32 tiff_u32(const u8 *p, int be)
{
    return be ? (((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3]) : le32(p);
}

static u32 tiff_scalar(const u8 *ent, int be)
{
    u16 type = tiff_u16(ent + 2, be);
    if (type == 3) /* SHORT */
        return tiff_u16(ent + 8, be);
    if (type == 4) /* LONG */
        return tiff_u32(ent + 8, be);
    if (type == 1) /* BYTE */
        return ent[8];
    return 0;
}

static u32 *tiff_read_u32_array(FILE *fp, const u8 *ent, int be, u32 *out_count)
{
    u16 type = tiff_u16(ent + 2, be);
    u32 count = tiff_u32(ent + 4, be);
    u32 esz = (type == 3) ? 2u : (type == 4) ? 4u : 0u;
    if (!esz || count == 0 || count > 65536u)
        return NULL;
    u32 *arr = malloc((size_t)count * sizeof(u32));
    if (!arr)
        return NULL;
    if (count * esz <= 4u) {
        for (u32 i = 0; i < count; i++)
            arr[i] = (type == 3) ? tiff_u16(ent + 8 + i * 2u, be) : tiff_u32(ent + 8 + i * 4u, be);
        *out_count = count;
        return arr;
    }
    u32 off = tiff_u32(ent + 8, be);
    long saved = ftell(fp);
    if (fseek(fp, (long)off, SEEK_SET) != 0) {
        free(arr);
        return NULL;
    }
    u8 buf[4];
    int ok = 1;
    for (u32 i = 0; i < count; i++) {
        if (fread(buf, 1, esz, fp) != esz) {
            ok = 0;
            break;
        }
        arr[i] = (type == 3) ? tiff_u16(buf, be) : tiff_u32(buf, be);
    }
    (void)fseek(fp, saved, SEEK_SET);
    if (!ok) {
        free(arr);
        return NULL;
    }
    *out_count = count;
    return arr;
}

static void tiff_unpredict_row(u8 *row, int w, int spp, int bps, int be)
{
    if (bps == 8) {
        int n = w * spp;
        for (int i = spp; i < n; i++)
            row[i] = (u8)(row[i] + row[i - spp]);
    } else if (bps == 16) {
        int n = w * spp;
        for (int i = spp; i < n; i++) {
            u16 a = tiff_u16(row + (size_t)(i - spp) * 2u, be);
            u16 b = tiff_u16(row + (size_t)i * 2u, be);
            u16 s = (u16)(a + b);
            if (be) {
                row[(size_t)i * 2u] = (u8)(s >> 8);
                row[(size_t)i * 2u + 1u] = (u8)(s & 0xFFu);
            } else {
                row[(size_t)i * 2u] = (u8)(s & 0xFFu);
                row[(size_t)i * 2u + 1u] = (u8)(s >> 8);
            }
        }
    }
}

static void tiff_unpack_row(const u8 *src, u32 *dst, int w, int spp, int bps,
                            int photo, int be, const u32 *pal)
{
    int step = (bps == 16) ? 2 : 1;
    int hi_off = (bps == 16 && !be) ? 1 : 0; /* high byte of 16-bit sample */
    if (photo == 2 && spp >= 3) { /* RGB / RGBA */
        for (int x = 0; x < w; x++) {
            const u8 *p = src + (size_t)x * (size_t)spp * (size_t)step;
            u8 r = p[0 * step + hi_off];
            u8 g = p[1 * step + hi_off];
            u8 b = p[2 * step + hi_off];
            u8 a = (spp >= 4) ? p[3 * step + hi_off] : 255;
            dst[x] = RGBA(r, g, b, a);
        }
    } else if (photo == 3 && pal) { /* Palette */
        for (int x = 0; x < w; x++) {
            u8 idx = src[(size_t)x * (size_t)spp * (size_t)step + hi_off];
            dst[x] = pal[idx];
        }
    } else { /* Grayscale (0 = WhiteIsZero, 1 = BlackIsZero) */
        for (int x = 0; x < w; x++) {
            const u8 *p = src + (size_t)x * (size_t)spp * (size_t)step;
            u8 g = p[hi_off];
            if (photo == 0)
                g = (u8)(255 - g);
            u8 a = (spp >= 2) ? p[1 * step + hi_off] : 255;
            dst[x] = RGBA(g, g, g, a);
        }
    }
}

static int tiff_packbits_row(FILE *fp, u32 *rem, u8 *dst, size_t row_bytes)
{
    size_t pos = 0;
    while (pos < row_bytes && *rem > 0) {
        int b = fgetc(fp);
        if (b == EOF)
            return 0;
        (*rem)--;
        signed char n = (signed char)b;
        if (n >= 0) {
            size_t cnt = (size_t)n + 1u;
            if (cnt > *rem)
                return 0;
            size_t take = (pos + cnt <= row_bytes) ? cnt : (row_bytes - pos);
            if (take > 0 && fread(dst + pos, 1, take, fp) != take)
                return 0;
            if (cnt > take && fseek(fp, (long)(cnt - take), SEEK_CUR) != 0)
                return 0;
            *rem -= (u32)cnt;
            pos += take;
        } else if (n != -128) {
            size_t cnt = (size_t)(1 - (int)n);
            if (*rem == 0)
                return 0;
            int v = fgetc(fp);
            if (v == EOF)
                return 0;
            (*rem)--;
            size_t take = (pos + cnt <= row_bytes) ? cnt : (row_bytes - pos);
            memset(dst + pos, v, take);
            pos += take;
        }
    }
    return pos == row_bytes;
}

static int load_tiff_file(FILE *fp, int max_w, int max_h, int cover, Image *out, ImageLoadInfo *info)
{
    u8 hdr[8];
    if (fread(hdr, 1, 8, fp) != 8) {
        info_fail(info, IMG_ERR_CORRUPT, "Invalid TIFF header");
        return 0;
    }
    int be = 0;
    if (hdr[0] == 'I' && hdr[1] == 'I')
        be = 0;
    else if (hdr[0] == 'M' && hdr[1] == 'M')
        be = 1;
    else {
        info_fail(info, IMG_ERR_CORRUPT, "Invalid TIFF signature");
        return 0;
    }
    if (tiff_u16(hdr + 2, be) != 42u) {
        info_fail(info, IMG_ERR_UNSUPPORTED, "Unsupported TIFF variant");
        return 0;
    }
    u32 ifd_off = tiff_u32(hdr + 4, be);
    if (fseek(fp, (long)ifd_off, SEEK_SET) != 0) {
        info_fail(info, IMG_ERR_CORRUPT, "Corrupt TIFF IFD offset");
        return 0;
    }
    u8 cnt_buf[2];
    if (fread(cnt_buf, 1, 2, fp) != 2) {
        info_fail(info, IMG_ERR_CORRUPT, "Truncated TIFF IFD");
        return 0;
    }
    u32 n_entries = tiff_u16(cnt_buf, be);
    if (n_entries == 0 || n_entries > 512u) {
        info_fail(info, IMG_ERR_CORRUPT, "Invalid TIFF IFD entry count");
        return 0;
    }

    int sw = 0, sh = 0, bps = 8, comp = 1, photo = 2, spp = 1, planar = 1, pred = 1;
    int tiled = 0;
    u32 rows_per_strip = 0;
    u32 *strip_offs = NULL, *strip_cnts = NULL;
    u32 n_offs = 0, n_cnts = 0;
    u32 pal[256];
    int has_pal = 0;
    memset(pal, 0, sizeof(pal));

    for (u32 i = 0; i < n_entries; i++) {
        u8 ent[12];
        if (fread(ent, 1, 12, fp) != 12)
            break;
        u16 tag = tiff_u16(ent, be);
        if (tag == 256) sw = (int)tiff_scalar(ent, be);
        else if (tag == 257) sh = (int)tiff_scalar(ent, be);
        else if (tag == 258) {
            u32 bc = 0;
            u32 *ba = tiff_read_u32_array(fp, ent, be, &bc);
            if (ba) { bps = (int)ba[0]; free(ba); }
        }
        else if (tag == 259) comp = (int)tiff_scalar(ent, be);
        else if (tag == 262) photo = (int)tiff_scalar(ent, be);
        else if (tag == 273) { free(strip_offs); strip_offs = tiff_read_u32_array(fp, ent, be, &n_offs); }
        else if (tag == 277) spp = (int)tiff_scalar(ent, be);
        else if (tag == 278) rows_per_strip = tiff_scalar(ent, be);
        else if (tag == 279) { free(strip_cnts); strip_cnts = tiff_read_u32_array(fp, ent, be, &n_cnts); }
        else if (tag == 284) planar = (int)tiff_scalar(ent, be);
        else if (tag == 317) pred = (int)tiff_scalar(ent, be);
        else if (tag == 322 || tag == 324) tiled = 1;
        else if (tag == 320) {
            u32 cc = 0;
            u32 *cm = tiff_read_u32_array(fp, ent, be, &cc);
            if (cm && cc >= 768u) {
                for (int k = 0; k < 256; k++)
                    pal[k] = RGBA((u8)(cm[k] >> 8), (u8)(cm[256 + k] >> 8), (u8)(cm[512 + k] >> 8), 255);
                has_pal = 1;
            }
            free(cm);
        }
    }

    if (!check_header_limits(sw, sh, info)) {
        free(strip_offs);
        free(strip_cnts);
        return 0;
    }
    if (tiled || planar != 1 || (bps != 8 && bps != 16) || (spp < 1 || spp > 4) ||
        (photo != 0 && photo != 1 && photo != 2 && photo != 3) ||
        (photo == 3 && !has_pal) ||
        (comp != 1 && comp != 8 && comp != 32946 && comp != 32773) ||
        !strip_offs || !strip_cnts || n_offs == 0 || n_offs != n_cnts) {
        free(strip_offs);
        free(strip_cnts);
        info_fail(info, IMG_ERR_UNSUPPORTED, "Unsupported TIFF format (%dx%d, comp=%d)", sw, sh, comp);
        return 0;
    }
    if (rows_per_strip == 0 || rows_per_strip > (u32)sh)
        rows_per_strip = (u32)sh;

    int ow = 0, oh = 0;
    fit_dims(sw, sh, max_w, max_h, cover, &ow, &oh);
    info->dec_w = ow;
    info->dec_h = oh;
    info->out_w = ow;
    info->out_h = oh;
    info->path = (ow < sw || oh < sh) ? IMG_PATH_SCALED : IMG_PATH_FULL;

    u64 row_bytes = (u64)sw * (u64)spp * (u64)(bps / 8);
    u64 strip_tbl = (u64)n_offs * 8u;
    u64 z_bytes = (comp == 8 || comp == 32946) ? (64u * 1024u + 16384u) : 0u;
    u64 scaler_bytes = (sw == ow && sh == oh) ? 0u : (u64)ow * 20u;
    u64 out_bytes = (u64)ow * (u64)oh * 4u;
    u64 work_bytes = strip_tbl + z_bytes + row_bytes + (u64)sw * 4u;
    u64 est_bytes = IMG_IO_BUF_BYTES + work_bytes + scaler_bytes + out_bytes + tex_est_bytes(ow, oh);
    if (!check_mem_budget(est_bytes, "TIFF", info)) {
        free(strip_offs);
        free(strip_cnts);
        return 0;
    }

    out->w = ow;
    out->h = oh;
    out->px = malloc((size_t)ow * (size_t)oh * 4u);
    u8 *raw_row = malloc((size_t)row_bytes);
    u32 *rgba_row = malloc((size_t)sw * 4u);
    u8 *zbuf = (comp == 8 || comp == 32946) ? malloc(16384u) : NULL;
    RowScaler rs;
    int rs_ok = out->px && raw_row && rgba_row && ((comp != 8 && comp != 32946) || zbuf) &&
                rs_init(&rs, sw, sh, ow, oh, out->px);
    if (!rs_ok) {
        free(strip_offs);
        free(strip_cnts);
        free(raw_row);
        free(rgba_row);
        free(zbuf);
        img_free(out);
        info_fail(info, IMG_ERR_OOM, "Out of memory decoding TIFF (%dx%d)", sw, sh);
        return 0;
    }

    int ok = 1;
    int sy = 0;
    for (u32 s = 0; s < n_offs && sy < sh && ok; s++) {
        int strip_rows = (int)rows_per_strip;
        if (sy + strip_rows > sh)
            strip_rows = sh - sy;
        if (fseek(fp, (long)strip_offs[s], SEEK_SET) != 0) {
            ok = 0;
            break;
        }
        if (comp == 1) {
            for (int r = 0; r < strip_rows; r++, sy++) {
                if (fread(raw_row, 1, (size_t)row_bytes, fp) != (size_t)row_bytes) {
                    ok = 0;
                    break;
                }
                if (pred == 2)
                    tiff_unpredict_row(raw_row, sw, spp, bps, be);
                tiff_unpack_row(raw_row, rgba_row, sw, spp, bps, photo, be, has_pal ? pal : NULL);
                rs_push(&rs, rgba_row, sy);
            }
        } else if (comp == 32773) {
            u32 rem = strip_cnts[s];
            for (int r = 0; r < strip_rows; r++, sy++) {
                if (!tiff_packbits_row(fp, &rem, raw_row, (size_t)row_bytes)) {
                    ok = 0;
                    break;
                }
                if (pred == 2)
                    tiff_unpredict_row(raw_row, sw, spp, bps, be);
                tiff_unpack_row(raw_row, rgba_row, sw, spp, bps, photo, be, has_pal ? pal : NULL);
                rs_push(&rs, rgba_row, sy);
            }
        } else {
            z_stream zs;
            memset(&zs, 0, sizeof(zs));
            if (inflateInit(&zs) != Z_OK) {
                ok = 0;
                break;
            }
            u32 rem = strip_cnts[s];
            for (int r = 0; r < strip_rows && ok; r++, sy++) {
                zs.next_out = raw_row;
                zs.avail_out = (uInt)row_bytes;
                while (zs.avail_out > 0) {
                    if (zs.avail_in == 0) {
                        if (rem == 0) {
                            ok = 0;
                            break;
                        }
                        u32 chunk = rem < 16384u ? rem : 16384u;
                        if (fread(zbuf, 1, chunk, fp) != chunk) {
                            ok = 0;
                            break;
                        }
                        rem -= chunk;
                        zs.next_in = zbuf;
                        zs.avail_in = chunk;
                    }
                    int zr = inflate(&zs, Z_NO_FLUSH);
                    if (zr == Z_STREAM_END) {
                        if (zs.avail_out > 0)
                            ok = 0;
                        break;
                    }
                    if (zr != Z_OK) {
                        ok = 0;
                        break;
                    }
                }
                if (!ok)
                    break;
                if (pred == 2)
                    tiff_unpredict_row(raw_row, sw, spp, bps, be);
                tiff_unpack_row(raw_row, rgba_row, sw, spp, bps, photo, be, has_pal ? pal : NULL);
                rs_push(&rs, rgba_row, sy);
            }
            inflateEnd(&zs);
        }
    }
    rs_flush(&rs);

    rs_free(&rs);
    free(strip_offs);
    free(strip_cnts);
    free(raw_row);
    free(rgba_row);
    free(zbuf);

    if (!ok) {
        img_free(out);
        info_fail(info, IMG_ERR_CORRUPT, "Corrupt TIFF data (%dx%d)", sw, sh);
        return 0;
    }
    info->peak_bytes = (u32)(IMG_IO_BUF_BYTES + work_bytes + scaler_bytes + out_bytes);
    info->status = IMG_OK;
    return 1;
}

static ImageFormat probe_magic(const u8 *m, size_t n)
{
    if (n >= 2 && m[0] == 0xFF && m[1] == 0xD8)
        return IMG_FMT_JPEG;
    if (n >= 8 && m[0] == 0x89 && m[1] == 'P' && m[2] == 'N' && m[3] == 'G' &&
        m[4] == 0x0D && m[5] == 0x0A && m[6] == 0x1A && m[7] == 0x0A)
        return IMG_FMT_PNG;
    if (n >= 2 && m[0] == 'B' && m[1] == 'M')
        return IMG_FMT_BMP;
    if (n >= 6 && (!memcmp(m, "GIF87a", 6) || !memcmp(m, "GIF89a", 6)))
        return IMG_FMT_GIF;
    if (n >= 4 && ((m[0] == 'I' && m[1] == 'I' && m[2] == 42 && m[3] == 0) ||
                   (m[0] == 'M' && m[1] == 'M' && m[2] == 0 && m[3] == 42)))
        return IMG_FMT_TIFF;
    return IMG_FMT_UNKNOWN;
}

int img_load_file(const char *path, int max_w, int max_h, int cover, Image *out, ImageLoadInfo *info)
{
    ImageLoadInfo local;
    if (!info)
        info = &local;
    memset(info, 0, sizeof(*info));
    if (out) {
        out->w = out->h = 0;
        out->px = NULL;
    }
    if (!path || !path[0] || !out) {
        info_fail(info, IMG_ERR_IO, "Invalid image path");
        return 0;
    }

    FILE *fp = fopen(path, "rb");
    if (!fp) {
        info_fail(info, IMG_ERR_IO, "Could not open image file");
        return 0;
    }
    char *io_buf = malloc(IMG_IO_BUF_BYTES);
    if (io_buf)
        setvbuf(fp, io_buf, _IOFBF, IMG_IO_BUF_BYTES);

    u8 magic[16];
    size_t got = fread(magic, 1, sizeof(magic), fp);
    rewind(fp);
    info->format = probe_magic(magic, got);

    int ok = 0;
    switch (info->format) {
    case IMG_FMT_JPEG: ok = load_jpeg_file(fp, max_w, max_h, cover, out, info); break;
    case IMG_FMT_PNG:  ok = load_png_file(fp, max_w, max_h, cover, out, info); break;
    case IMG_FMT_BMP:  ok = load_bmp_file(fp, max_w, max_h, cover, out, info); break;
    case IMG_FMT_GIF:  ok = load_gif_file(fp, max_w, max_h, cover, out, info); break;
    case IMG_FMT_TIFF: ok = load_tiff_file(fp, max_w, max_h, cover, out, info); break;
    default:
        info_fail(info, IMG_ERR_UNSUPPORTED, "Unsupported image format");
        break;
    }

    fclose(fp); /* must close before freeing setvbuf buffer */
    free(io_buf);
    if (!ok)
        img_free(out);
    return ok;
}

Texture *img_load_texture_file(const char *path, int max_w, int max_h, int psm, ImageLoadInfo *info)
{
    ImageLoadInfo local;
    if (!info)
        info = &local;
    Image img;
    if (!img_load_file(path, max_w, max_h, 0, &img, info))
        return NULL;
    Texture *t = img_to_texture(&img, psm);
    u32 tex_bytes = t ? (u32)t->stride * (u32)(t->h + 1) * (psm == GU_PSM_8888 ? 4u : 2u) : 0u;
    img_free(&img);
    if (!t) {
        info_fail(info, IMG_ERR_OOM, "Out of memory creating texture (%dx%d)", info->src_w, info->src_h);
        return NULL;
    }
    info->peak_bytes += tex_bytes;
    return t;
}
