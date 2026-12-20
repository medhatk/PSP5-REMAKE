/* psp5 – made by 08Weber */
#ifndef SOUND_H
#define SOUND_H

/* UI sound effects – Deck-UI_Sound pack (4-bit IMA ADPCM, decoded on-the-fly with zero heap). */
typedef enum {
    SND_MOVE,       /* list / menu navigation */
    SND_TILE,       /* horizontal card scroll */
    SND_BUMPER,     /* wrap / end-of-row bumper */
    SND_SWIPE,      /* tab transition */
    SND_SELECT,     /* confirm / positive */
    SND_BACK,       /* back / cancel */
    SND_TOGGLE,     /* switch toggle on / mark */
    SND_TOGGLE_OFF, /* switch toggle off / unmark */
    SND_SLIDER_UP,  /* slider / choice increment */
    SND_SLIDER_DN,  /* slider / choice decrement */
    SND_OPEN,       /* show modal / options menu */
    SND_CLOSE,      /* hide modal / close menu */
    SND_SIDE_IN,    /* open Control Center / Settings */
    SND_SIDE_OUT,   /* close Control Center / Settings */
    SND_DETAIL_IN,  /* enter Game Info / subpage */
    SND_DETAIL_OUT, /* exit Game Info / subpage */
    SND_TYPE,       /* search keyboard typing */
    SND_TOAST,      /* toast / screenshot / saved */
    SND_MSG_TOAST,  /* confirmation / notice toast */
    SND_VOLUME,     /* hardware volume bar change */
    SND_MUSIC_ACT,  /* music play/pause/skip action */
    SND_LAUNCH,     /* launch game / app */
    SND_ERROR,      /* error / negative */
    SND_BOOT,       /* boot / wake startup sound */
    SND_CHARGE,     /* charger connected chime */
    SND_COUNT
} SoundId;

/* Starts the audio mixer thread and reserves a hardware audio channel. */
void sound_init(void);
/* Loads optional custom WAV overrides from <data_dir>/sounds/ and creates README.txt once. */
void sound_load_custom(const char *data_dir);
/* Stops the mixer thread, releases the audio channel, and frees custom sound buffers. */
void sound_term(void);
void sound_play(SoundId id);
/* Canonical base filename (without .wav) for each UI sound id. */
const char *sound_name(SoundId id);
/* Returns 1 if id is currently overridden by a custom WAV, 0 if built-in. */
int sound_is_custom(SoundId id);
/* Number of sound slots currently overridden by custom WAVs. */
int sound_custom_count(void);
/* Waits (up to timeout_ms) until no sounds are playing. */
void sound_wait(int timeout_ms);
/* Returns 1 when sound playback is ready. */
int sound_ready(void);
/* Kept for API compatibility (boot sound is stored in rodata with zero heap). */
void sound_prepare_boot(void);
/* Skips boot sound preparation (safe start without boot screen). */
void sound_skip_boot(void);
/* Kept for API compatibility (zero heap to release). */
void sound_release(SoundId id);
/* Quickly fades out all active voices (e.g. when skipping the boot screen). */
void sound_fade_out(void);

/* On/off and volume (0..10 = 0%..100%), saved in ms0:/PSP5/psp5.cfg (see config.c) */
extern unsigned char g_sound_on;
extern unsigned char g_sound_vol;

#ifdef PSP5_TEST
/* Test build: dump active decoded sounds as WAV files for inspection */
void sound_dump(const char *dir);
/* Test build: exercise custom WAV loading, caps, fallback, README preservation, and sound_dump() */
int sound_self_test(const char *work_dir);
#endif

#endif
