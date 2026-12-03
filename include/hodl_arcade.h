/* license:BSD-3-Clause
 *
 * HODL Arcade emulator library: a small C interface around a cut-down MAME build.
 *
 * The library emulates one game at a time on its own thread. The game that loads it
 * reads the picture and sound and sends the controls. It contains no game files.
 *
 * Plain C types only, so a program built with Microsoft's compiler (Unreal Engine) can
 * use the DLL, which is built with GCC.
 *
 * Threads: call these functions from one host thread, except hodl_copy_frame,
 * hodl_read_audio and the input functions, which may be called from any thread.
 * Call hodl_stop() before unloading the DLL or ending the program.
 */
#ifndef HODL_ARCADE_H
#define HODL_ARCADE_H

#include <stddef.h>
#include <stdint.h>

#if defined(HODL_BUILD_DLL)
#define HODL_API __declspec(dllexport)
#else
#define HODL_API __declspec(dllimport)
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define HODL_API_VERSION 1
#define HODL_SAMPLE_RATE 48000 /* sound is 16-bit, stereo, interleaved */

typedef enum hodl_status {
    HODL_OK = 0,
    HODL_ERR_ARGUMENT = 1,      /* a missing or unusable argument */
    HODL_ERR_BUSY = 2,          /* a game is already running */
    HODL_ERR_UNKNOWN_GAME = 3,  /* not one of this library's games */
    HODL_ERR_MISSING_FILES = 4, /* the game's ROM files are not there */
    HODL_ERR_BAD_FILES = 5,     /* ROM files are there but are not the expected ones */
    HODL_ERR_FAILED = 6         /* see hodl_get_error */
} hodl_status;

typedef enum hodl_state {
    HODL_STOPPED = 0,
    HODL_STARTING = 1,
    HODL_RUNNING = 2,
    HODL_FAILED = 3 /* the game ended with an error; see hodl_get_error */
} hodl_state;

/* Controls, as bits for hodl_set_buttons. Which ones a game uses: hodl_get_control. */
#define HODL_UP      (1u << 0)
#define HODL_DOWN    (1u << 1)
#define HODL_LEFT    (1u << 2)
#define HODL_RIGHT   (1u << 3)
#define HODL_BUTTON1 (1u << 4)
#define HODL_BUTTON2 (1u << 5)
#define HODL_BUTTON3 (1u << 6)
#define HODL_BUTTON4 (1u << 7)
#define HODL_BUTTON5 (1u << 8)
#define HODL_BUTTON6 (1u << 9)
#define HODL_START1  (1u << 10)
#define HODL_START2  (1u << 11)
#define HODL_COIN1   (1u << 12)
#define HODL_COIN2   (1u << 13)

/* Flags for hodl_config. Both are for testing, not for the shipped game. */
#define HODL_UNTHROTTLED     (1u << 0) /* run as fast as possible */
#define HODL_SKIP_FILE_CHECK (1u << 1) /* start even if the ROM files do not match */

typedef struct hodl_config {
    uint32_t struct_size;  /* set to sizeof(hodl_config) */
    const char *game;      /* short name, e.g. "dkong" (UTF-8, like all strings here) */
    const char *rom_dir;   /* folder holding the ROM zip files (and optional samples/) */
    const char *save_dir;  /* folder for settings and high scores */
    uint32_t flags;
} hodl_config;

typedef struct hodl_game {
    const char *name;  /* short name to pass to the other functions */
    const char *title;
    const char *maker; /* as MAME lists it; says nothing about who holds the rights now */
    int year;
} hodl_game;

typedef struct hodl_control {
    int player;        /* 0 or 1 */
    uint32_t button;   /* one HODL_ bit, or 0 for a trackball axis */
    int trackball;     /* non-zero for a trackball axis */
    char label[48];    /* MAME's name for it, e.g. "Thrust" */
} hodl_control;

HODL_API uint32_t hodl_api_version(void);

/* The games built into this library. Show a game only if hodl_check_files says HODL_OK. */
HODL_API int hodl_game_count(void);
HODL_API hodl_status hodl_get_game(int index, hodl_game *out);
HODL_API hodl_status hodl_check_files(const char *game, const char *rom_dir);

/* Starts a game and returns at once; follow with hodl_get_state. */
HODL_API hodl_status hodl_start(const hodl_config *config);
HODL_API hodl_state hodl_get_state(void);
/* Ends the game and waits until it has gone. Safe to call when nothing runs. */
HODL_API void hodl_stop(void);
HODL_API void hodl_set_paused(int paused);

/* The whole state of one player's controls: bits that are set are held down. */
HODL_API void hodl_set_buttons(int player, uint32_t buttons);
/* Trackball movement since the last call, in screen pixels. Positive: right, down. */
HODL_API void hodl_move_trackball(int player, int dx, int dy);

/* The controls of the running game; the list is empty until the state is HODL_RUNNING. */
HODL_API int hodl_control_count(void);
HODL_API hodl_status hodl_get_control(int index, hodl_control *out);

/* Latest picture as 32-bit B,G,R,A rows, top first, already turned the right way up.
 * The pixels are the game's own and are not square: stretch the picture over a screen
 * shaped 4:3 when width > height, otherwise 3:4.
 * Returns the frame number (0: no picture yet). width and height are always set when
 * there is a picture; pixels are copied only if capacity (in bytes) is large enough. */
HODL_API uint64_t hodl_copy_frame(void *bgra, size_t capacity, int *width, int *height);

/* Takes up to max_frames stereo sample pairs; returns how many were written. */
HODL_API size_t hodl_read_audio(int16_t *samples, size_t max_frames);

/* Copies the text of the last problem; returns its length without the ending zero. */
HODL_API size_t hodl_get_error(char *text, size_t capacity);

#ifdef __cplusplus
}
#endif

#endif /* HODL_ARCADE_H */
