// license:BSD-3-Clause
//
// Vault Run: an original maze game. Plain C++17 with no dependencies, so it builds into the
// PC player here or straight into an Unreal module.
//
// Call tick() 60 times a second with the controls held (the HODL_ bits of hodl_arcade.h),
// then show pixels() and play audio(). The picture is 224x288, B,G,R,A, top row first.

#ifndef VAULTRUN_H
#define VAULTRUN_H

#include "hodl_arcade.h" // only for the control bits

#include <array>
#include <cstdint>
#include <vector>

namespace vaultrun {

constexpr int WIDTH = 224;
constexpr int HEIGHT = 288;
constexpr int SAMPLES_PER_TICK = HODL_SAMPLE_RATE / 60; // stereo pairs

constexpr int COLS = 13;
constexpr int ROWS = 15;
constexpr int TILE = 16;
constexpr int BEARS = 3;

enum class Phase { TITLE, READY, PLAYING, CAUGHT, CLEARED, OVER };
enum class Dir { NONE, UP, DOWN, LEFT, RIGHT };

// Someone moving along the maze: the tile last left, a direction and how far along it.
struct Mover
{
    int col = 0, row = 0;
    Dir dir = Dir::NONE;
    int along = 0; // 0 .. TILE*256, in 1/256 pixel

    int x() const; // pixel position inside the maze
    int y() const;
};

bool open_tile(int col, int row);
char map_at(int col, int row);

// The state is public so that the tests can set up situations.
struct Game
{
    explicit Game(uint32_t seed = 1);

    void tick(uint32_t buttons);
    const uint32_t *pixels() const { return m_pixels.data(); }
    const int16_t *audio() const { return m_audio.data(); }

    static int bank_value(int coins) { return 10 * coins + coins * (coins - 1); }
    int coins_on_floor() const;

    Phase phase = Phase::TITLE;
    int timer = 0; // ticks left in the current phase
    int level = 1;
    int lives = 3;
    int score = 0;
    int best = 0;
    int frozen = 0; // ticks the bears stay frozen
    Mover player;
    std::array<Mover, BEARS> bears;
    std::array<uint8_t, COLS * ROWS> items{}; // 0 nothing, 1 coin, 2 diamond
    std::vector<int> carried;                 // tiles the carried coins came from

    void new_game();
    void new_level();
    void place_movers();

private:
    void play(uint32_t buttons);
    void move_player(uint32_t buttons);
    void move_bear(int index);
    void arrive();
    void caught();
    void draw();
    void sound();
    void beep(int hertz, int ticks);
    uint32_t random(uint32_t below);

    void fill(int x, int y, int w, int h, uint32_t colour);
    void sprite(int x, int y, const char *const *rows, int height, uint32_t body, uint32_t detail);
    void text(int x, int y, const char *what, uint32_t colour, int scale = 1);
    void centred(int y, const char *what, uint32_t colour, int scale = 1);

    uint32_t m_seed;
    uint32_t m_before = 0; // controls held on the previous tick
    uint64_t m_ticks = 0;
    std::vector<uint32_t> m_pixels;
    std::vector<int16_t> m_audio;
    std::vector<std::pair<int, int>> m_notes; // hertz, ticks
    int m_wave = 0;
};

} // namespace vaultrun

#endif
