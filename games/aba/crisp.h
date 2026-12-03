// license:MIT
// Follows the behaviour of crisp-game-lib, Copyright (c) 2021 ABA Games. See LICENSE-ABA-GAMES.txt.
//
// A small engine, only as large as the converted games need. Plain C++17, no dependencies.
// Call tick() 60 times a second, then show pixels() (B,G,R,A, top row first, SQUARE pixels)
// and play audio() (48 kHz stereo).

#ifndef HODL_CRISP_H
#define HODL_CRISP_H

#include "hodl_arcade.h" // only for the control bits

#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace aba {

constexpr double PI = 3.14159265358979323846;
constexpr int SAMPLES_PER_TICK = HODL_SAMPLE_RATE / 60;

struct Vec
{
    double x = 0, y = 0;
    Vec() = default;
    Vec(double px, double py = 0) : x(px), y(py) { }
    Vec &add(Vec const &o) { x += o.x; y += o.y; return *this; }
    Vec &sub(Vec const &o) { x -= o.x; y -= o.y; return *this; }
    Vec &mul(double s) { x *= s; y *= s; return *this; }
    Vec &set(double px = 0, double py = 0) { x = px; y = py; return *this; }
    Vec &addWithAngle(double a, double length) { x += std::cos(a) * length; y += std::sin(a) * length; return *this; }
    Vec &rotate(double a)
    {
        double const tx = x;
        x = tx * std::cos(a) - y * std::sin(a);
        y = tx * std::sin(a) + y * std::cos(a);
        return *this;
    }
    double length() const { return std::sqrt(x * x + y * y); }
    double angle() const { return std::atan2(y, x); }
    double angleTo(Vec const &o) const { return std::atan2(o.y - y, o.x - x); }
    double distanceTo(Vec const &o) const { return std::hypot(o.x - x, o.y - y); }
};

enum Color { TRANSPARENT_INK, WHITE, RED, GREEN, YELLOW, BLUE, PURPLE, CYAN, BLACK,
             LIGHT_RED, LIGHT_GREEN, LIGHT_YELLOW, LIGHT_BLUE, LIGHT_PURPLE, LIGHT_CYAN, LIGHT_BLACK };

enum class Sound { SELECT, COIN, POWER_UP, LASER, HIT, EXPLOSION };

// What a shape touched among those already drawn in this frame.
struct Touch
{
    uint32_t colours = 0; // bit per Color
    std::string letters;  // text and character letters
    bool colour(Color c) const { return (colours >> c) & 1; }
    bool letter(char c) const { return letters.find(c) != std::string::npos; }
    void merge(Touch const &o) { colours |= o.colours; letters += o.letters; }
};

enum class State { TITLE, PLAYING, OVER };

class Game
{
public:
    Game(int width, int height, const char *title, const char *help, uint32_t seed);
    virtual ~Game() = default;

    // buttons: HODL_ bits. dx, dy: pointer movement in game pixels (trackball or mouse).
    void tick(uint32_t buttons, double dx = 0, double dy = 0);

    int width() const { return m_width; }
    int height() const { return m_height; }
    const char *title() const { return m_title; }
    const uint32_t *pixels() const { return m_pixels.data(); }
    const int16_t *audio() const { return m_audio.data(); }
    State state() const { return m_state; }
    int score() const { return m_score; }

protected:
    virtual void start() = 0;
    virtual void update() = 0;

    // The names crisp-game-lib uses.
    int ticks = 0;
    double difficulty = 1;
    bool isPressed = false, isJustPressed = false;
    Vec pointer;

    void color(Color c) { m_color = c; }
    Touch rect(double x, double y, double w, double h);
    Touch box(Vec const &p, double w, double h) { return rect(p.x - w / 2, p.y - h / 2, w, h); }
    Touch box(Vec const &p, double size) { return box(p, size, size); }
    Touch bar(Vec const &p, double length, double thickness, double rotate, double centre = 0.5);
    void arc(Vec const &centre, double radius, double thickness);
    Touch text(std::string const &s, Vec const &p);
    Touch character(char letter, const char *const *rows, int count, Vec const &p);
    void particle(Vec const &p, int count = 16, double speed = 1, double angle = 0, double spread = PI * 2);
    void addScore(int value, Vec const &p);
    void play(Sound sound);
    void end();

    double random(); // 0 up to 1
    double rnd(double low, double high) { return low + random() * (high - low); }
    double rnd(double high) { return rnd(0, high); }
    double rnds(double low, double high) { return (random() < 0.5 ? -1 : 1) * rnd(low, high); }
    double rnds(double high) { return rnds(0, high); }

private:
    struct Box { int x, y, w, h; Touch touch; };
    struct Particle { Vec p, v; int life; Color colour; };
    struct Popup { Vec p; int value, life; };

    Touch add(Box const &box, std::vector<Box> *into);
    Touch stamp(Vec const &p, double length, double thickness, double rotate, double centre, std::vector<Box> *into);
    void plot(int x, int y, int w, int h, Color c);
    void print(std::string const &s, int x, int y, Color c);
    void draw_overlay();
    void make_sound();

    int const m_width, m_height;
    const char *const m_title;
    const char *const m_help;
    uint32_t m_seed;
    State m_state = State::TITLE;
    Color m_color = BLACK;
    uint32_t m_before = 0;
    int m_score = 0, m_best = 0, m_over = 0;
    std::vector<uint32_t> m_pixels;
    std::vector<int16_t> m_audio;
    std::vector<Box> m_boxes;
    std::vector<Particle> m_particles;
    std::vector<Popup> m_popups;
    struct { int left = 0, total = 0; double from = 0, to = 0, phase = 0; bool noise = false; } m_tone;
};

constexpr int GAME_COUNT = 3;
std::unique_ptr<Game> create(int index, uint32_t seed);

} // namespace aba

#endif
