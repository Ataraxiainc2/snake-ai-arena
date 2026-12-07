// The slot between ISSAGAMDROID, the console of EmuGaMind's own games, and the game module a ROM carries
// (`game.so`, exporting `gamdroid_game`). Only C calls and plain structures cross it: the console and the game each
// carry their own C++ runtime. A game draws its own frames, makes its own sound, reads the pads and writes its own
// save states; the console gives it its folders, downloads, the phone's heat, battery and voice, the player's AI
// model, and passes its frames, its sound, its states and the pads between it and EmuGaMind's player.
// The same file is copied into every game's source; GAMDROID_ABI changes when anything here changes.
#ifndef GAMDROID_H
#define GAMDROID_H

#include <stddef.h>
#include <stdint.h>

#define GAMDROID_ABI 4
#define GAMDROID_PADS 4
#define GAMDROID_SAMPLE_RATE 44100  // the sound's samples a second, both channels

// The pad's buttons as bits of gd_input::buttons, named as on an Xbox pad (A at the bottom, B on the right).
enum : uint32_t {
    GD_UP = 1u << 0,
    GD_DOWN = 1u << 1,
    GD_LEFT = 1u << 2,
    GD_RIGHT = 1u << 3,
    GD_A = 1u << 4,
    GD_B = 1u << 5,
    GD_X = 1u << 6,
    GD_Y = 1u << 7,
    GD_LB = 1u << 8,
    GD_RB = 1u << 9,
    GD_LT = 1u << 10,
    GD_RT = 1u << 11,
    GD_START = 1u << 12,
    GD_VIEW = 1u << 13,
    GD_L3 = 1u << 14,
    GD_R3 = 1u << 15,
};

extern "C" {

// What the players hold this frame.
struct gd_input {
    uint32_t buttons[GAMDROID_PADS];  // GD_* bits held, pad by pad (pad 0 is the first player's)
    int16_t stick_x[GAMDROID_PADS];   // left stick, -32767 (left) to 32767 (right)
    int16_t stick_y[GAMDROID_PADS];   // left stick, -32767 (up) to 32767 (down)
    int32_t touch;                    // 1 while a finger is on the screen
    int32_t touch_x, touch_y;         // where, in the frame's pixels
};

// What the console offers the game. Every function may be called from any thread.
struct gd_host {
    uint32_t abi;           // GAMDROID_ABI
    const char* rom_dir;    // the ROM's files, unpacked and read-only (native libraries load from here)
    const char* save_dir;   // the game's own saves: kept with the player's saves and carried to their Drive
    const char* cache_dir;  // what the game downloads and can download again
    const char* lang;       // the app's language: "es", "en" or "pt"
    int cpu_cores;          // cores the phone has online
    void (*log)(const char* text);
    // A short line EmuGaMind's player shows over the game for `frames` frames.
    void (*notice)(const char* text, unsigned frames);
    // Starts downloading `url` (https://, file:// or an absolute path) into the file `path`, in the background.
    // Returns a ticket above 0, or 0 when it cannot start.
    int (*fetch)(const char* url, const char* path);
    // 0 while the download runs, 1 when the whole file is in place, -1 when it failed (nothing is left at `path`).
    // The ticket is forgotten once it answered 1 or -1.
    int (*fetch_status)(int ticket);
    // The phone's thermal status, Android's levels: 0 none, 1 light, 2 moderate, 3 severe, 4 critical,
    // 5 emergency, 6 shutdown; -1 unknown.
    int (*thermal_status)(void);
    // How close the phone will be to throttling in `seconds`: 0 cool, 1 throttling (above 1: past it); -1 unknown.
    float (*thermal_headroom)(int seconds);
    // The battery's charge, 0 to 100, or -1 unknown; *charging is set to 1 while on power.
    int (*battery)(int* charging);
    // Reads `text` aloud with the phone's voice, in the app's language (lang). 1 when taken, 0 when the voice is
    // still speaking or the player has none; nothing is queued, so a game offers its next line when speaking() is 0.
    int (*speak)(const char* text);
    // 1 while the voice reads a line.
    int (*speaking)(void);
    // The AI model the player set up in EmuGaMind's profile (their own key). 1 when one is ready to answer; 0 when
    // there is none, and then the game says nothing about AI.
    int (*ai_ready)(void);
    // Sends `prompt` to that model in the background: a ticket above 0, or 0 when there is no model or the last
    // request is still waiting (one at a time).
    int (*ai_ask)(const char* prompt);
    // The answer to `ticket`: 0 while it is coming, -1 when it failed or the ticket is not the latest, otherwise the
    // answer's length in bytes. Copies up to `size` - 1 bytes of it and a 0 into `text`, and the model's name the
    // same way into `model`.
    int (*ai_answer)(int ticket, char* text, size_t size, char* model, size_t model_size);
};

// Where the game draws: 32-bit pixels 0x00RRGGBB, `pitch` bytes from one row to the next.
struct gd_frame {
    uint32_t* pixels;
    int width, height;
    size_t pitch;
};

// The game, as `gamdroid_game()` returns it.
struct gd_game {
    uint32_t abi;     // GAMDROID_ABI
    int width, height;  // the frame
    double fps;         // frames a second the console asks for
    void* (*create)(const gd_host* host);  // null when the game cannot start (it said why through host->log)
    void (*destroy)(void* game);           // saves what it keeps, then frees everything
    // One frame: reads `input`, draws into `frame`. Returns 0 when the picture did not change (the console shows the
    // last one again). The console stops calling it while the player's pause menu or a question is on screen, so a
    // game that keeps time by frames is paused with it.
    int (*frame)(void* game, const gd_input* input, const gd_frame* frame);
    void (*reset)(void* game);  // Reset in the pause menu
    void (*save)(void* game);   // keep what must not be lost, now (the console calls it before destroy)
    // The sound of the frame just played, called right after frame(): `count` stereo samples (left, right) of 16 bits
    // at GAMDROID_SAMPLE_RATE into `samples`. Null for a silent game.
    void (*audio)(void* game, int16_t* samples, size_t count);
    // Save states (EmuGaMind's save and load in the pause menu), always between two frames. state_size: the bytes
    // save_state would write now, 0 when there is nothing to save at this moment. save_state writes the game's state
    // into `data` (`size` bytes at most) and returns the bytes written, 0 when it cannot. load_state puts the game back
    // in a state save_state wrote: 1, or 0 when `data` is not one (the game is left as it was).
    size_t (*state_size)(void* game);
    size_t (*save_state)(void* game, void* data, size_t size);
    int (*load_state)(void* game, const void* data, size_t size);
};

typedef const gd_game* (*gd_entry)(void);

}  // extern "C"

#endif  // GAMDROID_H
