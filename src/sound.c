/* psp5 – made by 08Weber */
/* UI sound mixer using embedded Deck-UI_Sound assets (44.1 kHz mono 4-bit IMA ADPCM).
 * Decoded on-the-fly in the mixer thread with zero heap allocations. */
#include <pspkernel.h>
#include <pspaudio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef PSP5_TEST
#include <math.h>
#endif
#include "sound.h"
#include "deck_sounds.h"

#define RATE   44100
#define BLOCK  512 /* stereo sample pairs per output block (~11.6 ms) */
#define VOICES 8

#define CUSTOM_MAX_FILE       (512u * 1024u)
#define CUSTOM_MAX_SEC        2u
#define CUSTOM_BOOT_MAX_FILE  (1024u * 1024u)
#define CUSTOM_BOOT_MAX_SEC   5u
#define CUSTOM_POOL_MAX_BYTES (512u * 1024u)
#define CUSTOM_MIN_RATE       8000u
#define CUSTOM_MAX_RATE       48000u
#define CUSTOM_TRUNC_FADE     220u /* ~5 ms linear fade-out on truncated files */

typedef struct {
    const unsigned char *data;
    int samples;
    int pos;
    int pred;
    int step_idx;
    int gain_q8;
    volatile int active;
} Voice;

typedef struct {
    unsigned char *data;
    int samples;
    unsigned short gain_q8;
    unsigned int bytes;
} CustomSound;

static const char *const s_sound_names[SND_COUNT] = {
    "move", "tile", "bumper", "swipe", "select", "back", "toggle", "toggle_off",
    "slider_up", "slider_dn", "open", "close", "side_in", "side_out",
    "detail_in", "detail_out", "type", "toast", "msg_toast", "volume",
    "music_act", "launch", "error", "boot", "charge"
};

static const char *const s_sound_descs[SND_COUNT] = {
    "List / menu navigation",
    "Horizontal card scroll",
    "Wrap / end-of-row bumper",
    "Tab transition",
    "Confirm / positive action",
    "Back / cancel",
    "Switch toggle on / mark",
    "Switch toggle off / unmark",
    "Slider / choice increment",
    "Slider / choice decrement",
    "Show modal / options menu",
    "Hide modal / close menu",
    "Open Control Center / Settings",
    "Close Control Center / Settings",
    "Enter Game Info / subpage",
    "Exit Game Info / subpage",
    "Search keyboard typing",
    "Toast / screenshot / saved",
    "Confirmation / notice toast",
    "Hardware volume bar change",
    "Music play / pause / skip",
    "Launch game / app",
    "Error / negative action",
    "Boot / wake startup sound (up to 1 MB, 5 s)",
    "Charger connected chime",
};

unsigned char g_sound_on = 1;
unsigned char g_sound_vol = 10; /* 0..10 = 0%..100% UI click volume */

/* Perceptual loudness curve (pow(i/10, 1.6) * PSP_AUDIO_VOLUME_MAX) */
static const int s_vol_table[11] = {
    0, 823, 2495, 4773, 7562, 10809, 14483, 18560, 23020, 27848, PSP_AUDIO_VOLUME_MAX
};

static Voice s_voices[VOICES];
static CustomSound s_custom[SND_COUNT];
static unsigned int s_custom_pool_bytes;
static u32 s_last_play[SND_COUNT];
static SceUID s_thread = -1;
static int s_channel = -1;
static volatile int s_quit;
static volatile int s_fade; /* >0: blocks remaining in fade-out */
static int s_skip_boot;
/* Double buffer: one plays via sceAudio while the next is mixed */
static short __attribute__((aligned(64))) s_out[2][BLOCK * 2];

static const signed char s_ima_index[16] = {
    -1, -1, -1, -1, 2, 4, 6, 8,
    -1, -1, -1, -1, 2, 4, 6, 8
};

static const short s_ima_step[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17,
    19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
    130, 143, 157, 173, 190, 209, 230, 253, 279, 307,
    337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
    2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
    5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

static inline int ima_decode_sample(Voice *vo, int pos)
{
    unsigned char b = vo->data[pos >> 1];
    int nibble = (pos & 1) ? (b >> 4) : (b & 0x0F);
    int step = s_ima_step[vo->step_idx];
    int diff = step >> 3;
    if (nibble & 4)
        diff += step;
    if (nibble & 2)
        diff += step >> 1;
    if (nibble & 1)
        diff += step >> 2;
    int pred = vo->pred + ((nibble & 8) ? -diff : diff);
    if (pred > 32767)
        pred = 32767;
    else if (pred < -32768)
        pred = -32768;
    int si = vo->step_idx + s_ima_index[nibble];
    if (si < 0)
        si = 0;
    else if (si > 88)
        si = 88;
    vo->pred = pred;
    vo->step_idx = si;
    return (pred * vo->gain_q8) >> 8;
}

static volatile u32 s_mix_epoch;

static int audio_thread(SceSize args, void *argp)
{
    int buf = 0, tail = 0;
    while (!s_quit) {
        int any = 0;
        for (int v = 0; v < VOICES; v++)
            any |= s_voices[v].active;
        if (any) {
            tail = 8; /* ~0.1 s of silence tail after the last voice finishes */
        } else if (tail > 0) {
            tail--;
        } else {
            s_fade = 0;
            __sync_synchronize();
            s_mix_epoch++;
            sceKernelDelayThread(4000);
            continue;
        }
        short *out = s_out[buf];
        buf ^= 1;
        for (int i = 0; i < BLOCK; i++) {
            int mix = 0;
            for (int v = 0; v < VOICES; v++) {
                Voice *vo = &s_voices[v];
                if (!vo->active)
                    continue;
                int pos = vo->pos;
                if (pos >= vo->samples) {
                    vo->active = 0;
                    continue;
                }
                mix += ima_decode_sample(vo, pos);
                vo->pos = pos + 1;
            }
            if (s_fade > 0)
                mix = mix * (s_fade * BLOCK - i) / (24 * BLOCK);
            if (mix > 32767)
                mix = 32767;
            if (mix < -32768)
                mix = -32768;
            out[i * 2] = out[i * 2 + 1] = (short)mix;
        }
        if (s_fade > 0 && --s_fade == 0) {
            for (int v = 0; v < VOICES; v++)
                s_voices[v].active = 0;
        }
        int vol = s_vol_table[g_sound_vol <= 10 ? g_sound_vol : 10];
        __sync_synchronize();
        s_mix_epoch++;
        sceAudioOutputPannedBlocking(s_channel, vol, vol, out);
    }
    return 0;
}

void sound_init(void)
{
    s_channel = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, BLOCK, PSP_AUDIO_FORMAT_STEREO);
    if (s_channel < 0)
        return;
    s_quit = 0;
    s_fade = 0;
    memset(s_voices, 0, sizeof(s_voices));
    memset(s_last_play, 0, sizeof(s_last_play));
    s_thread = sceKernelCreateThread("psp5_audio", audio_thread, 0x12, 0x4000, PSP_THREAD_ATTR_USER, NULL);
    if (s_thread >= 0 && sceKernelStartThread(s_thread, 0, NULL) < 0) {
        sceKernelDeleteThread(s_thread);
        s_thread = -1;
    }
    if (s_thread < 0) {
        for (int i = 0; i < 100 && sceAudioChRelease(s_channel) < 0; i++)
            sceKernelDelayThread(2000);
        s_channel = -1;
    }
}

static u16 wav_le16(const u8 *p)
{
    return (u16)((u16)p[0] | ((u16)p[1] << 8));
}

static u32 wav_le32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static int wav_read_mono(const u8 *pcm, u32 idx, u16 channels, u16 bps)
{
    if (bps == 8) {
        if (channels == 1)
            return ((int)pcm[idx] - 128) << 8;
        return (((int)pcm[idx * 2u] - 128) + ((int)pcm[idx * 2u + 1u] - 128)) << 7;
    }
    if (channels == 1) {
        const u8 *p = pcm + idx * 2u;
        return (int)(short)wav_le16(p);
    }
    const u8 *p = pcm + idx * 4u;
    int l = (int)(short)wav_le16(p);
    int r = (int)(short)wav_le16(p + 2u);
    return (l + r) / 2;
}

static unsigned char ima_encode_nibble(int sample, int *pred_io, int *step_idx_io)
{
    int pred = *pred_io;
    int si = *step_idx_io;
    int step = s_ima_step[si];
    int diff = sample - pred;
    int nibble = 0;
    if (diff < 0) {
        nibble = 8;
        diff = -diff;
    }
    int delta = step >> 3;
    if (diff >= step) {
        nibble |= 4;
        diff -= step;
        delta += step;
    }
    if (diff >= (step >> 1)) {
        nibble |= 2;
        diff -= step >> 1;
        delta += step >> 1;
    }
    if (diff >= (step >> 2)) {
        nibble |= 1;
        delta += step >> 2;
    }
    pred += (nibble & 8) ? -delta : delta;
    if (pred > 32767)
        pred = 32767;
    else if (pred < -32768)
        pred = -32768;
    si += s_ima_index[nibble];
    if (si < 0)
        si = 0;
    else if (si > 88)
        si = 88;
    *pred_io = pred;
    *step_idx_io = si;
    return (unsigned char)nibble;
}

static void sound_free_custom(void)
{
    int stopped_any = 0;
    for (int i = 0; i < SND_COUNT; i++) {
        if (!s_custom[i].data)
            continue;
        for (int v = 0; v < VOICES; v++) {
            if (s_voices[v].active && s_voices[v].data == s_custom[i].data) {
                s_voices[v].active = 0;
                stopped_any = 1;
            }
        }
    }
    if (stopped_any && s_thread >= 0) {
        u32 ep = s_mix_epoch;
        __sync_synchronize();
        /* Wait until audio_thread completes at least one full pass after seeing active = 0. */
        for (int i = 0; i < 50 && s_mix_epoch == ep && !s_quit; i++)
            sceKernelDelayThread(2000);
    }
    for (int i = 0; i < SND_COUNT; i++) {
        free(s_custom[i].data);
        s_custom[i].data = NULL;
        s_custom[i].samples = 0;
        s_custom[i].gain_q8 = 0;
        s_custom[i].bytes = 0;
    }
    s_custom_pool_bytes = 0;
}

static void write_sounds_readme(const char *dir)
{
    char path[256];
    snprintf(path, sizeof(path), "%s/README.txt", dir);
    SceIoStat st;
    if (sceIoGetstat(path, &st) >= 0)
        return; /* never overwrite an existing README */
    SceUID fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd < 0)
        return;
    static const char header[] =
        "PSP5 REMAKE - Custom UI Sounds\n"
        "==============================\n"
        "\n"
        "Place uncompressed PCM .wav files in this folder using the exact names\n"
        "below to override individual UI sounds. Missing or invalid files fall\n"
        "back to the built-in sound.\n"
        "\n"
        "Supported format:\n"
        "- RIFF/WAVE uncompressed PCM (8-bit or 16-bit)\n"
        "- Mono or stereo (stereo is downmixed to mono)\n"
        "- 8000 to 48000 Hz (resampled to 44100 Hz on load)\n"
        "\n"
        "Limits:\n"
        "- Standard sounds: max 512 KB file size, max 2.0 seconds\n"
        "- boot.wav:        max 1 MB file size, max 5.0 seconds\n"
        "- Total pool:      max 512 KB combined (IMA ADPCM encoded in RAM)\n"
        "\n"
        "Files:\n";
    sceIoWrite(fd, header, sizeof(header) - 1);
    for (int i = 0; i < SND_COUNT; i++) {
        char line[128];
        char fname[24];
        snprintf(fname, sizeof(fname), "%s.wav", s_sound_names[i]);
        int n = snprintf(line, sizeof(line), "  %-16s - %s\n", fname, s_sound_descs[i]);
        if (n > 0)
            sceIoWrite(fd, line, (SceSize)n);
    }
    sceIoClose(fd);
}

static void load_custom_wav(const char *path, SoundId id)
{
    u32 max_file = (id == SND_BOOT) ? CUSTOM_BOOT_MAX_FILE : CUSTOM_MAX_FILE;
    u32 max_sec = (id == SND_BOOT) ? CUSTOM_BOOT_MAX_SEC : CUSTOM_MAX_SEC;
    u32 max_samples = max_sec * (u32)RATE;

    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0)
        return;
    int sz = sceIoLseek32(fd, 0, PSP_SEEK_END);
    if (sz < 44 || (u32)sz > max_file) {
        sceIoClose(fd);
        return;
    }
    if (sceIoLseek32(fd, 0, PSP_SEEK_SET) != 0) {
        sceIoClose(fd);
        return;
    }
    u32 file_size = (u32)sz;
    u8 *raw = malloc(file_size);
    if (!raw) {
        sceIoClose(fd);
        return;
    }
    int rd = sceIoRead(fd, raw, file_size);
    sceIoClose(fd);
    if (rd != sz) {
        free(raw);
        return;
    }

    if (memcmp(raw, "RIFF", 4) != 0 || memcmp(raw + 8, "WAVE", 4) != 0) {
        free(raw);
        return;
    }

    int has_fmt = 0, has_data = 0;
    u16 audio_fmt = 0, channels = 0, block_align = 0, bps = 0;
    u32 rate = 0, data_off = 0, data_declared = 0;
    u32 pos = 12;
    while (pos + 8u <= file_size) {
        const u8 *cid = raw + pos;
        u32 csize = wav_le32(raw + pos + 4u);
        u32 body = pos + 8u;
        if (!memcmp(cid, "fmt ", 4)) {
            if (csize < 16u || (u64)body + 16u > (u64)file_size) {
                free(raw);
                return;
            }
            audio_fmt = wav_le16(raw + body + 0u);
            channels = wav_le16(raw + body + 2u);
            rate = wav_le32(raw + body + 4u);
            block_align = wav_le16(raw + body + 12u);
            bps = wav_le16(raw + body + 14u);
            has_fmt = 1;
        } else if (!memcmp(cid, "data", 4)) {
            data_off = body;
            data_declared = csize;
            has_data = 1;
        }
        if (has_fmt && has_data)
            break;
        u64 next = (u64)body + (u64)csize + (u64)(csize & 1u);
        if (next > (u64)file_size)
            break;
        pos = (u32)next;
    }

    if (!has_fmt || !has_data || audio_fmt != 1u ||
        (channels != 1u && channels != 2u) || (bps != 8u && bps != 16u) ||
        rate < CUSTOM_MIN_RATE || rate > CUSTOM_MAX_RATE) {
        free(raw);
        return;
    }
    u32 frame_bytes = (u32)channels * (u32)(bps / 8u);
    if (block_align != frame_bytes || data_declared == 0u || data_off > file_size) {
        free(raw);
        return;
    }

    u32 avail = file_size - data_off;
    if (avail < frame_bytes) {
        free(raw);
        return;
    }
    int truncated = (avail < data_declared);
    u32 data_bytes = truncated ? avail : data_declared;
    u32 in_frames = data_bytes / frame_bytes;
    if (in_frames == 0u || (u64)in_frames > (u64)max_sec * (u64)rate) {
        free(raw);
        return;
    }

    u32 out_samples;
    if (rate == (u32)RATE) {
        out_samples = in_frames;
    } else {
        u64 scaled = ((u64)in_frames * (u64)RATE + (u64)rate / 2u) / (u64)rate;
        if (scaled == 0u || scaled > (u64)max_samples) {
            free(raw);
            return;
        }
        out_samples = (u32)scaled;
    }
    if (out_samples == 0u || out_samples > max_samples) {
        free(raw);
        return;
    }

    u32 adpcm_bytes = (out_samples + 1u) / 2u;
    if (s_custom_pool_bytes + adpcm_bytes > CUSTOM_POOL_MAX_BYTES) {
        free(raw);
        return;
    }

    unsigned char *adpcm = malloc(adpcm_bytes);
    if (!adpcm) {
        free(raw);
        return;
    }

    const u8 *pcm = raw + data_off;
    u32 fade_len = truncated ? (out_samples < CUSTOM_TRUNC_FADE ? out_samples : CUSTOM_TRUNC_FADE) : 0u;
    int pred = 0, step_idx = 0;
    for (u32 i = 0; i < out_samples; i += 2u) {
        unsigned char packed = 0;
        for (u32 k = 0; k < 2u; k++) {
            u32 idx = i + k;
            int sample;
            if (idx < out_samples) {
                if (rate == (u32)RATE) {
                    sample = wav_read_mono(pcm, idx, channels, bps);
                } else {
                    u64 num = (u64)idx * (u64)rate;
                    u32 i0 = (u32)(num / (u32)RATE);
                    u32 rem = (u32)(num % (u32)RATE);
                    if (i0 >= in_frames)
                        i0 = in_frames - 1u;
                    u32 i1 = (i0 + 1u < in_frames) ? (i0 + 1u) : i0;
                    int s0 = wav_read_mono(pcm, i0, channels, bps);
                    int s1 = wav_read_mono(pcm, i1, channels, bps);
                    sample = s0 + (int)(((s64)(s1 - s0) * (s64)rem) / (s64)RATE);
                }
                if (fade_len > 0u && idx >= out_samples - fade_len) {
                    u32 tail_rem = out_samples - 1u - idx;
                    sample = (int)(((s64)sample * (s64)tail_rem) / (s64)fade_len);
                }
            } else {
                sample = pred;
            }
            unsigned char nib = ima_encode_nibble(sample, &pred, &step_idx);
            packed |= (unsigned char)((nib & 0x0Fu) << (k * 4u));
        }
        adpcm[i >> 1] = packed;
    }

    free(raw);
    s_custom[id].data = adpcm;
    s_custom[id].samples = (int)out_samples;
    s_custom[id].gain_q8 = 256u;
    s_custom[id].bytes = adpcm_bytes;
    s_custom_pool_bytes += adpcm_bytes;
}

void sound_load_custom(const char *data_dir)
{
    sound_free_custom();
    if (!data_dir || !data_dir[0])
        return;
    char dir[200];
    snprintf(dir, sizeof(dir), "%s/sounds", data_dir);
    sceIoMkdir(dir, 0777);
    write_sounds_readme(dir);
    for (int i = 0; i < SND_COUNT; i++) {
        char path[256];
        snprintf(path, sizeof(path), "%s/%s.wav", dir, s_sound_names[i]);
        load_custom_wav(path, (SoundId)i);
    }
}

const char *sound_name(SoundId id)
{
    if (id < 0 || id >= SND_COUNT)
        return "";
    return s_sound_names[id];
}

int sound_is_custom(SoundId id)
{
    if (id < 0 || id >= SND_COUNT)
        return 0;
    return s_custom[id].data != NULL;
}

int sound_custom_count(void)
{
    int n = 0;
    for (int i = 0; i < SND_COUNT; i++)
        if (s_custom[i].data)
            n++;
    return n;
}

void sound_term(void)
{
    if (s_thread >= 0) {
        s_quit = 1;
        sceKernelWaitThreadEnd(s_thread, NULL);
        sceKernelDeleteThread(s_thread);
        s_thread = -1;
    }
    if (s_channel >= 0) {
        for (int i = 0; i < 100 && sceAudioChRelease(s_channel) < 0; i++)
            sceKernelDelayThread(2000);
        s_channel = -1;
    }
    sound_free_custom();
}

static u32 cooldown_us(SoundId id)
{
    switch (id) {
    case SND_CHARGE:
        return 500000u;
    case SND_VOLUME:
        return 90000u;
    case SND_MOVE:
    case SND_TILE:
    case SND_TYPE:
    case SND_SLIDER_UP:
    case SND_SLIDER_DN:
        return 25000u;
    default:
        return 0u;
    }
}

void sound_play(SoundId id)
{
    if (!g_sound_on || !g_sound_vol || s_thread < 0 || id < 0 || id >= SND_COUNT)
        return;
    if (id == SND_BOOT && s_skip_boot)
        return;
    const unsigned char *data;
    int samples;
    int gain_q8;
    if (s_custom[id].data) {
        data = s_custom[id].data;
        samples = s_custom[id].samples;
        gain_q8 = s_custom[id].gain_q8;
    } else {
        const DeckSoundMeta *m = &s_deck_meta[id];
        if (!m->samples)
            return;
        data = s_deck_blob + m->offset;
        samples = m->samples;
        gain_q8 = m->gain_q8;
    }

    u32 cd = cooldown_us(id);
    if (cd > 0) {
        u32 now = sceKernelGetSystemTimeLow();
        if (s_last_play[id] != 0 && (u32)(now - s_last_play[id]) < cd)
            return;
        s_last_play[id] = now ? now : 1;
    }

    Voice *pick = NULL;
    /* Reuse same-sound voice on rapid navigation so ticks stay crisp */
    for (int v = 0; v < VOICES && !pick; v++)
        if (s_voices[v].active && s_voices[v].data == data)
            pick = &s_voices[v];
    for (int v = 0; v < VOICES && !pick; v++)
        if (!s_voices[v].active)
            pick = &s_voices[v];
    if (!pick) {
        /* Steal the voice closest to completion */
        int best_rem = 0x7fffffff;
        for (int v = 0; v < VOICES; v++) {
            int rem = s_voices[v].samples - s_voices[v].pos;
            if (rem < best_rem) {
                best_rem = rem;
                pick = &s_voices[v];
            }
        }
    }
    if (!pick)
        pick = &s_voices[0];

    /* Clear active first with compiler barrier so audio_thread never observes partial voice state */
    pick->active = 0;
    __asm__ volatile("" ::: "memory");
    pick->data = data;
    pick->samples = samples;
    pick->pos = 0;
    pick->pred = 0;
    pick->step_idx = 0;
    pick->gain_q8 = gain_q8;
    __asm__ volatile("" ::: "memory");
    pick->active = 1;
}

int sound_ready(void)
{
    return 1;
}

void sound_prepare_boot(void)
{
}

void sound_skip_boot(void)
{
    s_skip_boot = 1;
}

void sound_fade_out(void)
{
    s_fade = 24; /* ~0.3 s */
}

void sound_release(SoundId id)
{
    (void)id;
}

void sound_wait(int timeout_ms)
{
    for (int t = 0; t < timeout_ms && s_thread >= 0; t += 10) {
        int any = 0;
        for (int v = 0; v < VOICES; v++)
            any |= s_voices[v].active;
        if (!any)
            return;
        sceKernelDelayThread(10000);
    }
}

#ifdef PSP5_TEST
void sound_dump(const char *dir)
{
    sceIoMkdir(dir, 0777);
    for (int i = 0; i < SND_COUNT; i++) {
        char path[280];
        const unsigned char *data;
        int samples;
        int gain_q8;
        if (s_custom[i].data) {
            data = s_custom[i].data;
            samples = s_custom[i].samples;
            gain_q8 = s_custom[i].gain_q8;
        } else {
            const DeckSoundMeta *m = &s_deck_meta[i];
            if (!m->samples)
                continue;
            data = s_deck_blob + m->offset;
            samples = m->samples;
            gain_q8 = m->gain_q8;
        }
        short *pcm = malloc((size_t)samples * sizeof(short));
        if (!pcm)
            continue;
        Voice vo = { data, samples, 0, 0, 0, gain_q8, 1 };
        for (int s = 0; s < samples; s++)
            pcm[s] = (short)ima_decode_sample(&vo, s);
        snprintf(path, sizeof(path), "%s/%s.wav", dir, s_sound_names[i]);
        SceUID fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
        if (fd >= 0) {
            int bytes = samples * 2;
            unsigned hdr[11] = { 0x46464952, 36 + bytes, 0x45564157, 0x20746D66, 16, 0x00010001, RATE, RATE * 2,
                                 0x00100002, 0x61746164, bytes };
            sceIoWrite(fd, hdr, sizeof(hdr));
            sceIoWrite(fd, pcm, bytes);
            sceIoClose(fd);
        }
        free(pcm);
    }
}

static void put_le16(u8 *p, u16 v)
{
    p[0] = (u8)(v & 0xFFu);
    p[1] = (u8)((v >> 8) & 0xFFu);
}

static void put_le32(u8 *p, u32 v)
{
    p[0] = (u8)(v & 0xFFu);
    p[1] = (u8)((v >> 8) & 0xFFu);
    p[2] = (u8)((v >> 16) & 0xFFu);
    p[3] = (u8)((v >> 24) & 0xFFu);
}

static int test_write_file(const char *path, const void *data, u32 len)
{
    SceUID fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd < 0)
        return 0;
    int wr = sceIoWrite(fd, data, len);
    sceIoClose(fd);
    return wr == (int)len;
}

static u8 *test_read_file(const char *path, u32 *out_len)
{
    *out_len = 0;
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0)
        return NULL;
    int sz = sceIoLseek32(fd, 0, PSP_SEEK_END);
    if (sz < 0 || sceIoLseek32(fd, 0, PSP_SEEK_SET) != 0) {
        sceIoClose(fd);
        return NULL;
    }
    u8 *buf = malloc((size_t)sz + 1u);
    if (!buf) {
        sceIoClose(fd);
        return NULL;
    }
    int rd = sz > 0 ? sceIoRead(fd, buf, (u32)sz) : 0;
    sceIoClose(fd);
    if (rd != sz) {
        free(buf);
        return NULL;
    }
    buf[sz] = 0;
    *out_len = (u32)sz;
    return buf;
}

static int test_files_equal(const char *a, const char *b)
{
    u32 la = 0, lb = 0;
    u8 *ba = test_read_file(a, &la);
    u8 *bb = test_read_file(b, &lb);
    int eq = ba && bb && la == lb && la > 44u && memcmp(ba, bb, la) == 0;
    free(ba);
    free(bb);
    return eq;
}

static int test_write_wav(const char *path, u16 fmt_tag, u16 channels, u32 rate, u16 bps,
                          const u8 *pcm, u32 pcm_bytes, u32 declared_data_bytes, int extra_chunks)
{
    u32 junk_body = extra_chunks ? 13u : 0u; /* odd length to verify RIFF word-alignment */
    u32 junk_total = extra_chunks ? (8u + junk_body + 1u) : 0u;
    u32 list_body = extra_chunks ? 20u : 0u;
    u32 list_total = extra_chunks ? (8u + list_body) : 0u;
    u32 fact_total = extra_chunks ? 12u : 0u;
    u32 total = 12u + junk_total + list_total + 24u + fact_total + 8u + pcm_bytes;
    u8 *buf = calloc(1, total);
    if (!buf)
        return 0;
    u32 pos = 0;
    memcpy(buf + pos, "RIFF", 4);
    put_le32(buf + pos + 4u, total - 8u);
    memcpy(buf + pos + 8u, "WAVE", 4);
    pos = 12u;
    if (extra_chunks) {
        memcpy(buf + pos, "JUNK", 4);
        put_le32(buf + pos + 4u, junk_body);
        memset(buf + pos + 8u, 0x5A, junk_body);
        pos += junk_total;
        memcpy(buf + pos, "LIST", 4);
        put_le32(buf + pos + 4u, list_body);
        memcpy(buf + pos + 8u, "INFO", 4);
        pos += list_total;
    }
    u16 align = (u16)(channels * (bps / 8u));
    memcpy(buf + pos, "fmt ", 4);
    put_le32(buf + pos + 4u, 16u);
    put_le16(buf + pos + 8u, fmt_tag);
    put_le16(buf + pos + 10u, channels);
    put_le32(buf + pos + 12u, rate);
    put_le32(buf + pos + 16u, rate * (u32)align);
    put_le16(buf + pos + 20u, align);
    put_le16(buf + pos + 22u, bps);
    pos += 24u;
    if (extra_chunks) {
        memcpy(buf + pos, "fact", 4);
        put_le32(buf + pos + 4u, 4u);
        put_le32(buf + pos + 8u, pcm_bytes / (align ? align : 1u));
        pos += fact_total;
    }
    memcpy(buf + pos, "data", 4);
    put_le32(buf + pos + 4u, declared_data_bytes);
    if (pcm_bytes > 0u)
        memcpy(buf + pos + 8u, pcm, pcm_bytes);
    int ok = test_write_file(path, buf, total);
    free(buf);
    return ok;
}

typedef struct {
    int ok;
    int samples;
    int peak;
    int mid_avg;
    int tail_peak;
    float est_hz;
} DumpStats;

static DumpStats test_inspect_dump(const char *path)
{
    DumpStats st;
    memset(&st, 0, sizeof(st));
    u32 len = 0;
    u8 *buf = test_read_file(path, &len);
    if (!buf || len < 46u || memcmp(buf, "RIFF", 4) != 0 || memcmp(buf + 8, "WAVE", 4) != 0) {
        free(buf);
        return st;
    }
    u32 dbytes = wav_le32(buf + 40u);
    if (44u + dbytes > len || (dbytes & 1u)) {
        free(buf);
        return st;
    }
    int n = (int)(dbytes / 2u);
    int peak = 0, tail_peak = 0, zc = 0;
    s64 mid_sum = 0;
    int mid_cnt = 0;
    int prev = 0;
    for (int i = 0; i < n; i++) {
        int s = (int)(short)wav_le16(buf + 44u + (u32)i * 2u);
        int a = s < 0 ? -s : s;
        if (a > peak)
            peak = a;
        if (i >= n - 8 && a > tail_peak)
            tail_peak = a;
        if (i >= n / 4 && i < n / 2) {
            mid_sum += s;
            mid_cnt++;
        }
        if (i > 0 && ((prev < 0 && s >= 0) || (prev >= 0 && s < 0)))
            zc++;
        prev = s;
    }
    free(buf);
    st.ok = 1;
    st.samples = n;
    st.peak = peak;
    st.mid_avg = mid_cnt > 0 ? (int)(mid_sum / mid_cnt) : 0;
    st.tail_peak = tail_peak;
    st.est_hz = n > 0 ? ((float)zc * 0.5f * (float)RATE / (float)n) : 0.0f;
    return st;
}

static void test_make_sine_pcm16(u8 *dst, u32 frames, u32 rate, float freq, int amp_l, int amp_r, int stereo)
{
    const float twopi = 6.2831853f;
    for (u32 i = 0; i < frames; i++) {
        float s = sinf(twopi * freq * (float)i / (float)rate);
        short l = (short)(s * (float)amp_l);
        if (!stereo) {
            put_le16(dst + i * 2u, (u16)l);
        } else {
            short r = (short)(s * (float)amp_r);
            put_le16(dst + i * 4u, (u16)l);
            put_le16(dst + i * 4u + 2u, (u16)r);
        }
    }
}

static void test_make_sine_pcm8(u8 *dst, u32 frames, u32 rate, float freq, int amp)
{
    const float twopi = 6.2831853f;
    for (u32 i = 0; i < frames; i++) {
        int v = 128 + (int)(sinf(twopi * freq * (float)i / (float)rate) * (float)amp);
        if (v < 0) v = 0;
        if (v > 255) v = 255;
        dst[i] = (u8)v;
    }
}

int sound_self_test(const char *work_dir)
{
    if (!work_dir || !work_dir[0])
        return -1;
    char dir_base[220], dir_snd[240], dir_dump_bi[240], dir_dump_c1[240];
    char dir_pool[220], dir_pool_snd[240], dir_dump_pool[240], path[280], path2[280];
    char report[4096];
    int rlen = 0, fails = 0, passed = 0;

    #define CHECK(name, cond) do { \
        int _ok = (cond) ? 1 : 0; \
        if (_ok) passed++; else fails++; \
        if (rlen < (int)sizeof(report) - 96) \
            rlen += snprintf(report + rlen, sizeof(report) - (size_t)rlen, "%s %s\n", _ok ? "PASS" : "FAIL", (name)); \
    } while (0)

    sceIoMkdir(work_dir, 0777);
    snprintf(dir_base, sizeof(dir_base), "%s/case1", work_dir);
    snprintf(dir_snd, sizeof(dir_snd), "%s/sounds", dir_base);
    snprintf(dir_dump_bi, sizeof(dir_dump_bi), "%s/dump_builtin", work_dir);
    snprintf(dir_dump_c1, sizeof(dir_dump_c1), "%s/dump_case1", work_dir);
    snprintf(dir_pool, sizeof(dir_pool), "%s/pool", work_dir);
    snprintf(dir_pool_snd, sizeof(dir_pool_snd), "%s/sounds", dir_pool);
    snprintf(dir_dump_pool, sizeof(dir_dump_pool), "%s/dump_pool", work_dir);

    /* 0. Dump pure built-in baseline */
    sound_free_custom();
    sound_dump(dir_dump_bi);

    /* 1. Prepare Case 1 fixtures */
    sceIoMkdir(dir_base, 0777);
    sceIoMkdir(dir_snd, 0777);
    snprintf(path, sizeof(path), "%s/README.txt", dir_snd);
    sceIoRemove(path);
    for (int i = 0; i < SND_COUNT; i++) {
        snprintf(path, sizeof(path), "%s/%s.wav", dir_snd, s_sound_names[i]);
        sceIoRemove(path);
    }

    /* 1a. move.wav: 16-bit mono 44.1 kHz, 1000 Hz sine, 0.25 s */
    {
        u32 n = 11025u;
        u8 *pcm = malloc(n * 2u);
        if (pcm) {
            test_make_sine_pcm16(pcm, n, 44100u, 1000.0f, 16000, 0, 0);
            snprintf(path, sizeof(path), "%s/move.wav", dir_snd);
            test_write_wav(path, 1u, 1u, 44100u, 16u, pcm, n * 2u, n * 2u, 0);
            free(pcm);
        }
    }
    /* 1b. tile.wav: 8-bit unsigned mono 22.05 kHz, 500 Hz sine, 0.20 s */
    {
        u32 n = 4410u;
        u8 *pcm = malloc(n);
        if (pcm) {
            test_make_sine_pcm8(pcm, n, 22050u, 500.0f, 64);
            snprintf(path, sizeof(path), "%s/tile.wav", dir_snd);
            test_write_wav(path, 1u, 1u, 22050u, 8u, pcm, n, n, 0);
            free(pcm);
        }
    }
    /* 1c. select.wav: 16-bit stereo 44.1 kHz, L=0, R=800 Hz @ 16000 -> downmix peak ~8000 */
    {
        u32 n = 8820u;
        u8 *pcm = malloc(n * 4u);
        if (pcm) {
            test_make_sine_pcm16(pcm, n, 44100u, 800.0f, 0, 16000, 1);
            snprintf(path, sizeof(path), "%s/select.wav", dir_snd);
            test_write_wav(path, 1u, 2u, 44100u, 16u, pcm, n * 4u, n * 4u, 0);
            free(pcm);
        }
    }
    /* 1d. swipe.wav: 16-bit stereo 44.1 kHz, L=+16000, R=-16000 -> downmix cancels to ~0 */
    {
        u32 n = 4410u;
        u8 *pcm = malloc(n * 4u);
        if (pcm) {
            test_make_sine_pcm16(pcm, n, 44100u, 600.0f, 16000, -16000, 1);
            snprintf(path, sizeof(path), "%s/swipe.wav", dir_snd);
            test_write_wav(path, 1u, 2u, 44100u, 16u, pcm, n * 4u, n * 4u, 0);
            free(pcm);
        }
    }
    /* 1e. bumper.wav: 16-bit mono 48 kHz, 1000 Hz sine, 0.50 s (24000 -> 22050 samples) */
    {
        u32 n = 24000u;
        u8 *pcm = malloc(n * 2u);
        if (pcm) {
            test_make_sine_pcm16(pcm, n, 48000u, 1000.0f, 16000, 0, 0);
            snprintf(path, sizeof(path), "%s/bumper.wav", dir_snd);
            test_write_wav(path, 1u, 1u, 48000u, 16u, pcm, n * 2u, n * 2u, 0);
            free(pcm);
        }
    }
    /* 1f. toggle.wav: 16-bit mono 44.1 kHz with odd JUNK + LIST + fact chunks */
    {
        u32 n = 6615u;
        u8 *pcm = malloc(n * 2u);
        if (pcm) {
            test_make_sine_pcm16(pcm, n, 44100u, 1200.0f, 16000, 0, 0);
            snprintf(path, sizeof(path), "%s/toggle.wav", dir_snd);
            test_write_wav(path, 1u, 1u, 44100u, 16u, pcm, n * 2u, n * 2u, 1);
            free(pcm);
        }
    }
    /* 1g. toggle_off.wav: truncated 16-bit mono DC +16000 (declares 44100 B, only 22050 B present) */
    {
        u32 n = 11025u;
        u8 *pcm = malloc(n * 2u);
        if (pcm) {
            for (u32 i = 0; i < n; i++)
                put_le16(pcm + i * 2u, (u16)16000);
            snprintf(path, sizeof(path), "%s/toggle_off.wav", dir_snd);
            test_write_wav(path, 1u, 1u, 44100u, 16u, pcm, n * 2u, n * 4u, 0);
            free(pcm);
        }
    }
    /* 1h. boot.wav: 3.0 s @ 22.05 kHz 16-bit mono (132300 B, > 2 s std cap, <= 5 s / 1 MB boot cap) */
    {
        u32 n = 66150u;
        u8 *pcm = malloc(n * 2u);
        if (pcm) {
            test_make_sine_pcm16(pcm, n, 22050u, 440.0f, 12000, 0, 0);
            snprintf(path, sizeof(path), "%s/boot.wav", dir_snd);
            test_write_wav(path, 1u, 1u, 22050u, 16u, pcm, n * 2u, n * 2u, 0);
            free(pcm);
        }
    }
    /* 1i. Rejections: corrupt, non-PCM, bad rate, over-duration, over-filesize */
    {
        static const char garbage[64] = "NOT A VALID RIFF/WAVE FILE - MUST FALL BACK TO BUILT-IN SOUND!!";
        snprintf(path, sizeof(path), "%s/back.wav", dir_snd);
        test_write_file(path, garbage, sizeof(garbage));

        u8 tiny[200];
        memset(tiny, 0, sizeof(tiny));
        snprintf(path, sizeof(path), "%s/error.wav", dir_snd);
        test_write_wav(path, 3u, 1u, 44100u, 16u, tiny, sizeof(tiny), sizeof(tiny), 0); /* IEEE float */

        snprintf(path, sizeof(path), "%s/toast.wav", dir_snd);
        test_write_wav(path, 1u, 1u, 96000u, 16u, tiny, sizeof(tiny), sizeof(tiny), 0); /* 96 kHz > 48 kHz */

        /* 2.1 s @ 8000 Hz 8-bit mono = 16800 B (< 512 KB, > 2.0 s) */
        u32 over_dur = 16800u;
        u8 *od = malloc(over_dur);
        if (od) {
            memset(od, 128, over_dur);
            snprintf(path, sizeof(path), "%s/open.wav", dir_snd);
            test_write_wav(path, 1u, 1u, 8000u, 8u, od, over_dur, over_dur, 0);
            free(od);
        }
        /* > 512 KB file size (512 KB + 100 B) */
        u32 over_sz = CUSTOM_MAX_FILE + 100u;
        u8 *os = calloc(1, over_sz);
        if (os) {
            snprintf(path, sizeof(path), "%s/close.wav", dir_snd);
            test_write_file(path, os, over_sz);
            free(os);
        }
    }

    /* Load Case 1 & dump active decoded WAVs */
    sound_load_custom(dir_base);
    sound_dump(dir_dump_c1);

    /* Verify README.txt created with all 25 names, then never overwritten after user edit */
    {
        snprintf(path, sizeof(path), "%s/README.txt", dir_snd);
        u32 rsz = 0;
        u8 *rbuf = test_read_file(path, &rsz);
        int all_names = rbuf != NULL && rsz > 200u;
        for (int i = 0; all_names && i < SND_COUNT; i++) {
            char needle[24];
            snprintf(needle, sizeof(needle), "%s.wav", s_sound_names[i]);
            if (!strstr((const char *)rbuf, needle))
                all_names = 0;
        }
        free(rbuf);
        CHECK("readme_created_with_25_names", all_names);

        static const char edited[] = "USER EDITED README DO NOT OVERWRITE\n";
        test_write_file(path, edited, sizeof(edited) - 1u);
        sound_load_custom(dir_base);
        u32 rsz2 = 0;
        u8 *rbuf2 = test_read_file(path, &rsz2);
        CHECK("readme_not_overwritten", rbuf2 && rsz2 == sizeof(edited) - 1u && memcmp(rbuf2, edited, rsz2) == 0);
        free(rbuf2);
    }

    /* Inspect Case 1 load flags & sound_dump() decoded outputs */
    CHECK("custom_count_case1", sound_custom_count() == 8);
    CHECK("wav_16bit_mono_loaded", sound_is_custom(SND_MOVE));
    {
        snprintf(path, sizeof(path), "%s/move.wav", dir_dump_c1);
        DumpStats d = test_inspect_dump(path);
        CHECK("wav_16bit_mono_dump", d.ok && d.samples == 11025 && d.peak >= 13000 && d.peak <= 19000 && d.est_hz >= 950.0f && d.est_hz <= 1050.0f);
    }
    CHECK("wav_8bit_22k_loaded", sound_is_custom(SND_TILE));
    {
        snprintf(path, sizeof(path), "%s/tile.wav", dir_dump_c1);
        DumpStats d = test_inspect_dump(path);
        CHECK("wav_8bit_22k_dump", d.ok && d.samples == 8820 && d.peak >= 11000 && d.peak <= 19000 && d.est_hz >= 460.0f && d.est_hz <= 540.0f);
    }
    CHECK("stereo_downmix_half_loaded", sound_is_custom(SND_SELECT));
    {
        snprintf(path, sizeof(path), "%s/select.wav", dir_dump_c1);
        DumpStats d = test_inspect_dump(path);
        CHECK("stereo_downmix_half_dump", d.ok && d.samples == 8820 && d.peak >= 6500 && d.peak <= 9500 && d.est_hz >= 760.0f && d.est_hz <= 840.0f);
    }
    CHECK("stereo_downmix_cancel_loaded", sound_is_custom(SND_SWIPE));
    {
        snprintf(path, sizeof(path), "%s/swipe.wav", dir_dump_c1);
        DumpStats d = test_inspect_dump(path);
        CHECK("stereo_downmix_cancel_dump", d.ok && d.samples == 4410 && d.peak < 64);
    }
    CHECK("resample_48k_loaded", sound_is_custom(SND_BUMPER));
    {
        snprintf(path, sizeof(path), "%s/bumper.wav", dir_dump_c1);
        DumpStats d = test_inspect_dump(path);
        CHECK("resample_48k_dump", d.ok && d.samples == 22050 && d.peak >= 13000 && d.peak <= 19000 && d.est_hz >= 960.0f && d.est_hz <= 1040.0f);
    }
    CHECK("skip_junk_list_fact_loaded", sound_is_custom(SND_TOGGLE));
    {
        snprintf(path, sizeof(path), "%s/toggle.wav", dir_dump_c1);
        DumpStats d = test_inspect_dump(path);
        CHECK("skip_junk_list_fact_dump", d.ok && d.samples == 6615 && d.peak >= 13000 && d.est_hz >= 1150.0f && d.est_hz <= 1250.0f);
    }
    CHECK("truncated_fade_loaded", sound_is_custom(SND_TOGGLE_OFF));
    {
        snprintf(path, sizeof(path), "%s/toggle_off.wav", dir_dump_c1);
        DumpStats d = test_inspect_dump(path);
        CHECK("truncated_fade_dump", d.ok && d.samples == 11025 && d.mid_avg > 14000 && d.tail_peak < 1000);
    }
    CHECK("boot_3s_accepted", sound_is_custom(SND_BOOT));
    {
        snprintf(path, sizeof(path), "%s/boot.wav", dir_dump_c1);
        DumpStats d = test_inspect_dump(path);
        CHECK("boot_3s_dump", d.ok && d.samples == 132300 && d.peak >= 9000);
    }

    /* Verify rejections and exact built-in fallback via sound_dump() */
    CHECK("reject_corrupt_back", !sound_is_custom(SND_BACK));
    CHECK("reject_float_error", !sound_is_custom(SND_ERROR));
    CHECK("reject_rate96k_toast", !sound_is_custom(SND_TOAST));
    CHECK("reject_over_dur_open", !sound_is_custom(SND_OPEN));
    CHECK("reject_over_size_close", !sound_is_custom(SND_CLOSE));
    CHECK("missing_charge_builtin", !sound_is_custom(SND_CHARGE));
    {
        static const SoundId fb_ids[6] = { SND_BACK, SND_ERROR, SND_TOAST, SND_OPEN, SND_CLOSE, SND_CHARGE };
        int fb_ok = 1;
        for (int k = 0; k < 6; k++) {
            snprintf(path, sizeof(path), "%s/%s.wav", dir_dump_bi, s_sound_names[fb_ids[k]]);
            snprintf(path2, sizeof(path2), "%s/%s.wav", dir_dump_c1, s_sound_names[fb_ids[k]]);
            if (!test_files_equal(path, path2))
                fb_ok = 0;
        }
        CHECK("fallback_dumps_match_builtin", fb_ok);
    }

    /* 2. Pool cap (512 KB total ADPCM) + boot > 5 s rejection */
    sceIoMkdir(dir_pool, 0777);
    sceIoMkdir(dir_pool_snd, 0777);
    for (int i = 0; i < SND_COUNT; i++) {
        snprintf(path, sizeof(path), "%s/%s.wav", dir_pool_snd, s_sound_names[i]);
        sceIoRemove(path);
    }
    {
        /* 2.0 s @ 8000 Hz 8-bit mono = 16000 B -> 88200 samples -> 44100 B ADPCM per slot.
         * 11 * 44100 = 485100 <= 524288; 12 * 44100 = 529200 > 524288. */
        u32 n2s = 16000u;
        u8 *pcm = malloc(n2s);
        if (pcm) {
            test_make_sine_pcm8(pcm, n2s, 8000u, 300.0f, 60);
            for (int i = 0; i < 13; i++) {
                snprintf(path, sizeof(path), "%s/%s.wav", dir_pool_snd, s_sound_names[i]);
                test_write_wav(path, 1u, 1u, 8000u, 8u, pcm, n2s, n2s, 0);
            }
            free(pcm);
        }
        /* boot.wav: 5.1 s @ 8000 Hz 8-bit mono = 40800 B (< 1 MB, > 5.0 s -> rejected) */
        u32 n51s = 40800u;
        u8 *bp = malloc(n51s);
        if (bp) {
            memset(bp, 128, n51s);
            snprintf(path, sizeof(path), "%s/boot.wav", dir_pool_snd);
            test_write_wav(path, 1u, 1u, 8000u, 8u, bp, n51s, n51s, 0);
            free(bp);
        }
    }
    sound_load_custom(dir_pool);
    sound_dump(dir_dump_pool);

    CHECK("pool_cap_11_loaded", sound_custom_count() == 11);
    CHECK("pool_cap_bytes_le_512k", s_custom_pool_bytes == 11u * 44100u && s_custom_pool_bytes <= CUSTOM_POOL_MAX_BYTES);
    CHECK("pool_cap_slot10_loaded", sound_is_custom((SoundId)10));
    CHECK("pool_cap_slot11_rejected", !sound_is_custom((SoundId)11));
    CHECK("pool_cap_slot12_rejected", !sound_is_custom((SoundId)12));
    CHECK("boot_5_1s_rejected", !sound_is_custom(SND_BOOT));
    {
        snprintf(path, sizeof(path), "%s/%s.wav", dir_dump_bi, s_sound_names[11]);
        snprintf(path2, sizeof(path2), "%s/%s.wav", dir_dump_pool, s_sound_names[11]);
        CHECK("pool_cap_overflow_dump_builtin", test_files_equal(path, path2));
    }

    /* 3. Clean teardown leaves zero custom state */
    sound_free_custom();
    CHECK("free_custom_resets_pool", sound_custom_count() == 0 && s_custom_pool_bytes == 0u);

    rlen += snprintf(report + rlen, sizeof(report) - (size_t)rlen,
                     "SUMMARY: %d passed, %d failed\n", passed, fails);
    snprintf(path, sizeof(path), "%s/results.txt", work_dir);
    test_write_file(path, report, (u32)rlen);
    #undef CHECK
    return fails;
}
#endif
