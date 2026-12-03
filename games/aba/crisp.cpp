// license:MIT
// Follows the behaviour of crisp-game-lib, Copyright (c) 2021 ABA Games. See LICENSE-ABA-GAMES.txt.

#include "crisp.h"

#include <algorithm>
#include <cstdlib>

namespace aba {
namespace {

uint32_t rgb_of(Color c)
{
    static const uint32_t BASE[8] = { 0xeeeeee, 0xe91e63, 0x4caf50, 0xffc107, 0x3f51b5, 0x9c27b0, 0x03a9f4, 0x616161 };
    if (c <= BLACK)
        return 0xff000000u | BASE[c == TRANSPARENT_INK ? 0 : c - WHITE];
    uint32_t const full = BASE[c - LIGHT_RED + 1];
    uint32_t mix = 0xff000000u;
    for (int shift = 0; shift <= 16; shift += 8)
        mix |= ((0xee - (0xee - int((full >> shift) & 0xff)) / 2) & 0xff) << shift; // halfway to white
    return mix;
}

// 5x5 letters, one number per row, bit 4 on the left.
struct Glyph { char letter; uint8_t rows[5]; };
const Glyph FONT[] = {
    {'A',{14,17,31,17,17}}, {'B',{30,17,30,17,30}}, {'C',{15,16,16,16,15}}, {'D',{30,17,17,17,30}},
    {'E',{31,16,30,16,31}}, {'F',{31,16,30,16,16}}, {'G',{15,16,19,17,15}}, {'H',{17,17,31,17,17}},
    {'I',{31,4,4,4,31}},    {'J',{1,1,1,17,14}},    {'K',{17,18,28,18,17}}, {'L',{16,16,16,16,31}},
    {'M',{17,27,21,17,17}}, {'N',{17,25,21,19,17}}, {'O',{14,17,17,17,14}}, {'P',{30,17,30,16,16}},
    {'Q',{14,17,21,18,13}}, {'R',{30,17,30,18,17}}, {'S',{15,16,14,1,30}},  {'T',{31,4,4,4,4}},
    {'U',{17,17,17,17,14}}, {'V',{17,17,17,10,4}},  {'W',{17,17,21,27,17}}, {'X',{17,10,4,10,17}},
    {'Y',{17,10,4,4,4}},    {'Z',{31,2,4,8,31}},
    {'0',{14,19,21,25,14}}, {'1',{4,12,4,4,14}},    {'2',{14,17,2,4,31}},   {'3',{30,1,14,1,30}},
    {'4',{18,18,31,2,2}},   {'5',{31,16,30,1,30}},  {'6',{14,16,30,17,14}}, {'7',{31,1,2,4,4}},
    {'8',{14,17,14,17,14}}, {'9',{14,17,15,1,14}},
    {'$',{15,20,14,5,30}},  {'<',{2,4,8,4,2}},      {'>',{8,4,2,4,8}},      {'+',{0,4,14,4,0}},
    {'[',{12,8,8,8,12}},    {']',{6,2,2,2,6}},      {'-',{0,0,14,0,0}},
};

Glyph const *glyph(char c)
{
    char const upper = c >= 'a' && c <= 'z' ? char(c - 32) : c;
    for (Glyph const &g : FONT)
        if (g.letter == upper)
            return &g;
    return nullptr;
}

} // anonymous namespace

Game::Game(int width, int height, const char *title, const char *help, uint32_t seed)
    : pointer(width / 2.0, height / 2.0)
    , m_width(width), m_height(height), m_title(title), m_help(help), m_seed(seed ? seed : 1)
    , m_pixels(size_t(width) * height, 0xffeeeeeeu), m_audio(SAMPLES_PER_TICK * 2)
{
}

double Game::random()
{
    m_seed ^= m_seed << 13;
    m_seed ^= m_seed >> 17;
    m_seed ^= m_seed << 5;
    return m_seed / 4294967296.0;
}

void Game::tick(uint32_t buttons, double dx, double dy)
{
    uint32_t const action = HODL_BUTTON1 | HODL_BUTTON2 | HODL_START1;
    isPressed = (buttons & action) != 0;
    isJustPressed = isPressed && !(m_before & action);
    m_before = buttons;

    // A joystick moves the pointer too, so every game can be played on a cabinet.
    pointer.x += dx + ((buttons & HODL_RIGHT) ? 2.5 : 0) - ((buttons & HODL_LEFT) ? 2.5 : 0);
    pointer.y += dy + ((buttons & HODL_DOWN) ? 2.5 : 0) - ((buttons & HODL_UP) ? 2.5 : 0);
    pointer.x = std::clamp(pointer.x, 0.0, double(m_width - 1));
    pointer.y = std::clamp(pointer.y, 0.0, double(m_height - 1));

    if (m_state == State::PLAYING)
    {
        std::fill(m_pixels.begin(), m_pixels.end(), 0xffeeeeeeu);
        m_boxes.clear();
        for (Particle &p : m_particles)
        {
            p.p.add(p.v);
            p.v.mul(0.98);
            p.life--;
            plot(int(p.p.x), int(p.p.y), 1, 1, p.colour);
        }
        m_particles.erase(std::remove_if(m_particles.begin(), m_particles.end(), [] (Particle const &p) { return p.life <= 0; }),
                          m_particles.end());
        difficulty = ticks / 3600.0 + 1;
        m_color = BLACK;
        update();
        ticks++;
        draw_overlay();
    }
    else
    {
        if (m_state == State::OVER)
            m_over++;
        bool const ready = m_state == State::TITLE || m_over > 20;
        if (ready && isJustPressed)
        {
            m_state = State::PLAYING;
            ticks = 0;
            difficulty = 1;
            m_score = 0;
            m_particles.clear();
            m_popups.clear();
            pointer.set(m_width / 2.0, m_height / 2.0);
            isJustPressed = false; // the press that starts the game does nothing else
            start();
        }
        else if (m_state == State::OVER && m_over > 300)
            m_state = State::TITLE;

        if (m_state == State::TITLE)
        {
            std::fill(m_pixels.begin(), m_pixels.end(), 0xffeeeeeeu);
            auto const centred = [this] (std::string const &s, int y) { print(s, (m_width - int(s.size()) * 6) / 2, y, BLACK); };
            centred(m_title, m_height / 4);
            centred(m_help, m_height / 2);
            centred("PRESS BUTTON", m_height * 3 / 4);
        }
    }
    make_sound();
}

void Game::draw_overlay()
{
    for (Popup &p : m_popups)
    {
        p.p.y -= 0.3;
        p.life--;
        print("+" + std::to_string(p.value), int(p.p.x) - 6, int(p.p.y) - 3, BLACK);
    }
    m_popups.erase(std::remove_if(m_popups.begin(), m_popups.end(), [] (Popup const &p) { return p.life <= 0; }), m_popups.end());
    print(std::to_string(m_score), 1, 1, BLACK);
    std::string const best = "HI " + std::to_string(m_best);
    print(best, m_width - int(best.size()) * 6, 1, BLACK);
}

void Game::end()
{
    if (m_state != State::PLAYING)
        return;
    m_state = State::OVER;
    m_over = 0;
    m_best = std::max(m_best, m_score);
    std::string const s = "GAME OVER";
    print(s, (m_width - int(s.size()) * 6) / 2, m_height / 2 - 3, BLACK);
}

void Game::plot(int x, int y, int w, int h, Color c)
{
    if (c == TRANSPARENT_INK)
        return;
    for (int row = std::max(y, 0); row < std::min(y + h, m_height); row++)
        for (int col = std::max(x, 0); col < std::min(x + w, m_width); col++)
            m_pixels[row * m_width + col] = rgb_of(c);
}

void Game::print(std::string const &s, int x, int y, Color c)
{
    for (char letter : s)
    {
        if (Glyph const *g = glyph(letter))
            for (int row = 0; row < 5; row++)
                for (int col = 0; col < 5; col++)
                    if (g->rows[row] & (16 >> col))
                        plot(x + col, y + row, 1, 1, c);
        x += 6;
    }
}

// Reports what the box overlaps, then remembers it (in `into`, if it is to be remembered).
Touch Game::add(Box const &box, std::vector<Box> *into)
{
    Touch found;
    for (Box const &other : m_boxes)
        if (box.x < other.x + other.w && other.x < box.x + box.w && box.y < other.y + other.h && other.y < box.y + box.h)
            found.merge(other.touch);
    if (into)
        into->push_back(box);
    return found;
}

Touch Game::rect(double x, double y, double w, double h)
{
    int px = int(std::floor(x)), py = int(std::floor(y)), sw = int(w), sh = int(h);
    if (sw == 0 || sh == 0)
        return {};
    if (sw < 0) { px += sw; sw = -sw; }
    if (sh < 0) { py += sh; sh = -sh; }
    Box box{ px, py, sw, sh, {} };
    box.touch.colours = 1u << m_color;
    plot(px, py, sw, sh, m_color);
    return add(box, m_color == TRANSPARENT_INK ? nullptr : &m_boxes);
}

// A line made of squares. The squares of one shape do not count as touching each other.
Touch Game::stamp(Vec const &p, double length, double thickness, double rotate, double centre, std::vector<Box> *into)
{
    Vec step = Vec(length).rotate(rotate);
    Vec at(p.x - step.x * centre, p.y - step.y * centre);
    int const t = int(std::clamp(thickness, 3.0, 10.0));
    double const longest = std::max(std::fabs(step.x), std::fabs(step.y));
    int const count = std::clamp(int(std::ceil(longest / t)) + 1, 3, 99);
    step.mul(1.0 / (count - 1));
    int const size = int(thickness);
    Touch found;
    for (int i = 0; i < count; i++, at.add(step))
    {
        if (size <= 0)
            continue;
        Box box{ int(std::floor(at.x - thickness / 2)), int(std::floor(at.y - thickness / 2)), size, size, {} };
        box.touch.colours = 1u << m_color;
        plot(box.x, box.y, size, size, m_color);
        found.merge(add(box, m_color == TRANSPARENT_INK ? nullptr : into));
    }
    return found;
}

Touch Game::bar(Vec const &p, double length, double thickness, double rotate, double centre)
{
    std::vector<Box> own;
    Touch const found = stamp(p, length, thickness, rotate, centre, &own);
    m_boxes.insert(m_boxes.end(), own.begin(), own.end());
    return found;
}

void Game::arc(Vec const &centre, double radius, double thickness)
{
    int const pieces = std::clamp(int(std::ceil(PI * 2 * std::sqrt(radius * 0.25))), 1, 36);
    std::vector<Box> own;
    Vec from = Vec(radius).add(centre);
    for (int i = 1; i <= pieces; i++)
    {
        Vec const to = Vec(radius).rotate(PI * 2 * i / pieces).add(centre);
        Vec const line = Vec(to).sub(from);
        stamp(from, line.length(), thickness, line.angle(), 0, &own);
        from = to;
    }
    m_boxes.insert(m_boxes.end(), own.begin(), own.end());
}

Touch Game::text(std::string const &s, Vec const &p)
{
    int x = int(std::floor(p.x)) - 3;
    int const y = int(std::floor(p.y)) - 3;
    Touch found;
    for (char letter : s)
    {
        Box box{ x, y, 5, 5, {} };
        box.touch.letters = std::string(1, letter);
        found.merge(add(box, &m_boxes));
        print(std::string(1, letter), x, y, m_color);
        x += 6;
    }
    return found;
}

// A 6x6 picture; any non-space is a dot, in the current colour.
Touch Game::character(char letter, const char *const *rows, int count, Vec const &p)
{
    int const x = int(std::floor(p.x)) - 3, y = int(std::floor(p.y)) - 3;
    int left = 6, top = 6, right = 0, bottom = 0;
    for (int row = 0; row < count && row < 6; row++)
        for (int col = 0; rows[row][col] && col < 6; col++)
            if (rows[row][col] != ' ')
            {
                plot(x + col, y + row, 1, 1, m_color);
                left = std::min(left, col);
                right = std::max(right, col + 1);
                top = std::min(top, row);
                bottom = std::max(bottom, row + 1);
            }
    if (right <= left)
        return {};
    Box box{ x + left, y + top, right - left, bottom - top, {} };
    box.touch.letters = std::string(1, letter);
    return add(box, &m_boxes);
}

void Game::particle(Vec const &p, int count, double speed, double angle, double spread)
{
    for (int i = 0; i < count && m_particles.size() < 400; i++)
    {
        Vec v;
        v.addWithAngle(angle + rnd(spread) - spread / 2, speed * rnd(0.5, 1));
        m_particles.push_back({ p, v, int(rnd(10, 20)), m_color });
    }
}

void Game::addScore(int value, Vec const &p)
{
    m_score += value;
    if (m_popups.size() < 20)
        m_popups.push_back({ p, value, 30 });
}

// Plain made-up effects; they are not the originals' sounds.
void Game::play(Sound sound)
{
    auto const tone = [this] (int ticks_long, double from, double to, bool noise) {
        m_tone.left = m_tone.total = ticks_long;
        m_tone.from = from;
        m_tone.to = to;
        m_tone.noise = noise;
    };
    switch (sound)
    {
    case Sound::SELECT:    tone(4, 700, 900, false); break;
    case Sound::COIN:      tone(9, 1000, 1500, false); break;
    case Sound::POWER_UP:  tone(12, 350, 900, false); break;
    case Sound::LASER:     tone(6, 1200, 400, false); break;
    case Sound::HIT:       tone(5, 300, 150, true); break;
    case Sound::EXPLOSION: tone(24, 180, 50, true); break;
    }
}

void Game::make_sound()
{
    std::fill(m_audio.begin(), m_audio.end(), int16_t(0));
    if (m_tone.left <= 0)
        return;
    double const hertz = m_tone.to + (m_tone.from - m_tone.to) * m_tone.left / m_tone.total;
    int const level = 2600 * m_tone.left / m_tone.total + 300;
    uint32_t hiss = m_seed;
    int value = level;
    for (int i = 0; i < SAMPLES_PER_TICK; i++)
    {
        double const before = m_tone.phase;
        m_tone.phase = std::fmod(m_tone.phase + hertz / HODL_SAMPLE_RATE, 1.0);
        if (!m_tone.noise)
            value = m_tone.phase < 0.5 ? level : -level;
        else if (m_tone.phase < before || m_tone.phase < 0.5 != before < 0.5)
        {
            hiss = hiss * 1664525u + 1013904223u;
            value = (hiss >> 31) ? level : -level;
        }
        m_audio[i * 2] = m_audio[i * 2 + 1] = int16_t(value);
    }
    m_tone.left--;
}

} // namespace aba
