// license:BSD-3-Clause

#include "vaultrun.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>

namespace vaultrun {
namespace {

// # wall, . coin, o diamond, V vault, P player, B bear
const char *const MAP[ROWS] = {
    "#############",
    "#...........#",
    "#.##.###.##.#",
    "#.#...o...#.#",
    "#.#.##.##.#.#",
    "#B..##B##..B#",
    "###.##.##.###",
    "###...V...###",
    "###.##.##.###",
    "#...##.##...#",
    "#.#.##.##.#.#",
    "#.#...o...#.#",
    "#.##.###.##.#",
    "#.....P.....#",
    "#############",
};

constexpr int LEFT_EDGE = (WIDTH - COLS * TILE) / 2;
constexpr int TOP_EDGE = 40;
constexpr int STEP = TILE * 256;
constexpr int ARRIVE_READY = 90;

const Dir DIRS[4] = { Dir::UP, Dir::LEFT, Dir::DOWN, Dir::RIGHT };

int dx(Dir d) { return d == Dir::LEFT ? -1 : d == Dir::RIGHT ? 1 : 0; }
int dy(Dir d) { return d == Dir::UP ? -1 : d == Dir::DOWN ? 1 : 0; }
Dir back(Dir d)
{
    switch (d)
    {
    case Dir::UP:    return Dir::DOWN;
    case Dir::DOWN:  return Dir::UP;
    case Dir::LEFT:  return Dir::RIGHT;
    case Dir::RIGHT: return Dir::LEFT;
    default:         return Dir::NONE;
    }
}
bool can_go(int col, int row, Dir d) { return d != Dir::NONE && open_tile(col + dx(d), row + dy(d)); }

constexpr uint32_t rgb(int r, int g, int b) { return 0xff000000u | (r << 16) | (g << 8) | b; }

constexpr uint32_t BLACK = rgb(8, 10, 18);
constexpr uint32_t WHITE = rgb(235, 240, 245);
constexpr uint32_t GREY = rgb(120, 132, 150);
constexpr uint32_t GOLD = rgb(255, 196, 40);
constexpr uint32_t GREEN = rgb(60, 220, 130);
constexpr uint32_t RED = rgb(230, 70, 70);
constexpr uint32_t CYAN = rgb(110, 225, 255);
constexpr uint32_t STEEL = rgb(46, 66, 92);
constexpr uint32_t STEEL_LIGHT = rgb(78, 104, 136);
constexpr uint32_t STEEL_DARK = rgb(26, 38, 56);
constexpr uint32_t FUR = rgb(168, 98, 52);
constexpr uint32_t ICE = rgb(150, 190, 215);

// 'x' body colour, 'o' detail colour
const char *const RUNNER[12] = {
    "....xxxx....",
    "...xxxxxx...",
    "...xooooxx..",
    "...xooooxx..",
    "....xxxx....",
    "..xxxxxxxx..",
    ".xx.xxxx.xx.",
    ".x..xxxx..x.",
    "....xxxx....",
    "...xx..xx...",
    "...xx..xx...",
    "..xxx..xxx..",
};
const char *const BEAR[12] = {
    ".xx......xx.",
    "xxxx....xxxx",
    "xxxxxxxxxxxx",
    ".xxxxxxxxxx.",
    "xxooxxxxooxx",
    "xxooxxxxooxx",
    "xxxxxxxxxxxx",
    "xxxxooooxxxx",
    "xxxooooooxxx",
    ".xxxooooxxx.",
    "..xxxxxxxx..",
    "...xxxxxx...",
};

// 3x5 letters, one number per row, bit 2 on the left.
struct Glyph { char letter; uint8_t rows[5]; };
const Glyph FONT[] = {
    {'A',{2,5,7,5,5}}, {'B',{6,5,6,5,6}}, {'C',{3,4,4,4,3}}, {'D',{6,5,5,5,6}}, {'E',{7,4,6,4,7}},
    {'F',{7,4,6,4,4}}, {'G',{3,4,5,5,3}}, {'H',{5,5,7,5,5}}, {'I',{7,2,2,2,7}}, {'K',{5,5,6,5,5}},
    {'L',{4,4,4,4,7}}, {'M',{5,7,7,5,5}}, {'N',{6,5,5,5,5}}, {'O',{2,5,5,5,2}}, {'P',{6,5,6,4,4}},
    {'R',{6,5,6,5,5}}, {'S',{3,4,2,1,6}}, {'T',{7,2,2,2,2}}, {'U',{5,5,5,5,7}}, {'V',{5,5,5,5,2}},
    {'W',{5,5,7,7,5}}, {'Y',{5,5,2,2,2}},
    {'0',{7,5,5,5,7}}, {'1',{2,6,2,2,7}}, {'2',{6,1,2,4,7}}, {'3',{6,1,2,1,6}}, {'4',{5,5,7,1,1}},
    {'5',{7,4,6,1,6}}, {'6',{3,4,7,5,7}}, {'7',{7,1,2,2,2}}, {'8',{7,5,7,5,7}}, {'9',{7,5,7,1,6}},
    {'+',{0,2,7,2,0}}, {'-',{0,0,7,0,0}},
};

} // anonymous namespace

char map_at(int col, int row)
{
    return col >= 0 && col < COLS && row >= 0 && row < ROWS ? MAP[row][col] : '#';
}

bool open_tile(int col, int row) { return map_at(col, row) != '#'; }

int Mover::x() const { return col * TILE + dx(dir) * (along / 256); }
int Mover::y() const { return row * TILE + dy(dir) * (along / 256); }

Game::Game(uint32_t seed) : m_seed(seed ? seed : 1), m_pixels(WIDTH * HEIGHT), m_audio(SAMPLES_PER_TICK * 2)
{
    new_level();
    draw();
}

uint32_t Game::random(uint32_t below)
{
    m_seed ^= m_seed << 13;
    m_seed ^= m_seed >> 17;
    m_seed ^= m_seed << 5;
    return m_seed % below;
}

void Game::new_game()
{
    level = 1;
    lives = 3;
    score = 0;
    new_level();
    phase = Phase::READY;
    timer = ARRIVE_READY;
}

void Game::new_level()
{
    for (int row = 0; row < ROWS; row++)
        for (int col = 0; col < COLS; col++)
            items[row * COLS + col] = MAP[row][col] == '.' ? 1 : MAP[row][col] == 'o' ? 2 : 0;
    carried.clear();
    place_movers();
}

void Game::place_movers()
{
    int bear = 0;
    for (int row = 0; row < ROWS; row++)
        for (int col = 0; col < COLS; col++)
        {
            if (MAP[row][col] == 'P')
                player = Mover{ col, row };
            else if (MAP[row][col] == 'B' && bear < BEARS)
                bears[bear++] = Mover{ col, row };
        }
    frozen = 0;
}

int Game::coins_on_floor() const { return int(std::count(items.begin(), items.end(), uint8_t(1))); }

void Game::tick(uint32_t buttons)
{
    uint32_t const pressed = buttons & ~m_before;
    m_before = buttons;
    m_ticks++;

    switch (phase)
    {
    case Phase::TITLE:
        if (pressed & (HODL_START1 | HODL_BUTTON1))
            new_game();
        break;
    case Phase::READY:
        if (--timer <= 0)
            phase = Phase::PLAYING;
        break;
    case Phase::PLAYING:
        play(buttons);
        break;
    case Phase::CAUGHT:
        if (--timer <= 0)
        {
            if (--lives <= 0)
            {
                lives = 0;
                best = std::max(best, score);
                phase = Phase::OVER;
                timer = 240;
            }
            else
            {
                place_movers();
                phase = Phase::READY;
                timer = ARRIVE_READY;
            }
        }
        break;
    case Phase::CLEARED:
        if (--timer <= 0)
        {
            level++;
            new_level();
            phase = Phase::READY;
            timer = ARRIVE_READY;
        }
        break;
    case Phase::OVER:
        if (--timer <= 0)
            phase = Phase::TITLE;
        break;
    }
    draw();
    sound();
}

void Game::play(uint32_t buttons)
{
    move_player(buttons);
    if (phase != Phase::PLAYING)
        return;
    if (frozen > 0)
        frozen--;
    else
        for (int i = 0; i < BEARS; i++)
            move_bear(i);

    for (Mover const &bear : bears)
        if (!frozen && std::abs(bear.x() - player.x()) < 10 && std::abs(bear.y() - player.y()) < 10)
        {
            caught();
            return;
        }
}

void Game::move_player(uint32_t buttons)
{
    Dir wanted = Dir::NONE;
    if (buttons & HODL_UP) wanted = Dir::UP;
    else if (buttons & HODL_DOWN) wanted = Dir::DOWN;
    else if (buttons & HODL_LEFT) wanted = Dir::LEFT;
    else if (buttons & HODL_RIGHT) wanted = Dir::RIGHT;

    // Turning round is allowed anywhere, not only at a tile.
    if (player.along > 0 && wanted == back(player.dir))
    {
        player.col += dx(player.dir);
        player.row += dy(player.dir);
        player.dir = wanted;
        player.along = STEP - player.along;
    }
    if (player.along == 0)
    {
        if (can_go(player.col, player.row, wanted))
            player.dir = wanted;
        if (!can_go(player.col, player.row, player.dir))
            return;
    }

    // Heavy pockets slow the runner down.
    int const speed = std::max(200, 330 - int(carried.size() / 6) * 18);
    player.along += speed;
    if (player.along >= STEP)
    {
        int const spare = player.along - STEP;
        player.col += dx(player.dir);
        player.row += dy(player.dir);
        player.along = 0;
        arrive();
        // Keep the leftover movement if the way ahead is the way being held.
        if (phase == Phase::PLAYING && can_go(player.col, player.row, player.dir)
                && (wanted == Dir::NONE || wanted == player.dir || !can_go(player.col, player.row, wanted)))
            player.along = spare;
    }
}

void Game::arrive()
{
    int const tile = player.row * COLS + player.col;
    if (items[tile] == 1)
    {
        items[tile] = 0;
        carried.push_back(tile);
        beep(700 + 20 * int(std::min<size_t>(carried.size(), 40)), 3);
    }
    else if (items[tile] == 2)
    {
        items[tile] = 0;
        frozen = std::max(150, 360 - 30 * (level - 1));
        beep(1500, 6);
        beep(1900, 10);
    }

    if (map_at(player.col, player.row) == 'V' && !carried.empty())
    {
        score += bank_value(int(carried.size()));
        best = std::max(best, score);
        carried.clear();
        beep(520, 5);
        beep(780, 5);
        beep(1040, 9);
        if (coins_on_floor() == 0)
        {
            phase = Phase::CLEARED;
            timer = 150;
        }
    }
}

void Game::move_bear(int index)
{
    Mover &bear = bears[index];
    if (bear.along == 0)
    {
        // One bear heads for the runner, one for where the runner is going, one wanders.
        // A wrong turn now and then keeps them from being a certain thing.
        int target_col = player.col, target_row = player.row;
        if (index == 1)
        {
            target_col += 3 * dx(player.dir);
            target_row += 3 * dy(player.dir);
        }
        bool const wander = index == 2 || random(5) == 0;

        // Shortest way through the maze: distances outwards from the target.
        std::array<int, COLS * ROWS> distance;
        distance.fill(1000);
        if (!open_tile(target_col, target_row))
        {
            target_col = player.col;
            target_row = player.row;
        }
        std::vector<int> queue{ target_row * COLS + target_col };
        distance[queue[0]] = 0;
        for (size_t head = 0; head < queue.size(); head++)
            for (Dir d : DIRS)
            {
                int const col = queue[head] % COLS, row = queue[head] / COLS;
                int const next = (row + dy(d)) * COLS + col + dx(d);
                if (can_go(col, row, d) && distance[next] > distance[queue[head]] + 1)
                {
                    distance[next] = distance[queue[head]] + 1;
                    queue.push_back(next);
                }
            }

        std::array<Dir, 4> choices;
        int count = 0, shortest = 1001;
        Dir best_way = Dir::NONE;
        for (Dir d : DIRS)
        {
            if (!can_go(bear.col, bear.row, d) || d == back(bear.dir))
                continue; // bears do not turn on the spot
            choices[count++] = d;
            int const away = distance[(bear.row + dy(d)) * COLS + bear.col + dx(d)];
            if (away < shortest)
            {
                shortest = away;
                best_way = d;
            }
        }
        if (count == 0)
            bear.dir = back(bear.dir);
        else
            bear.dir = wander ? choices[random(count)] : best_way;
    }

    bear.along += std::min(310, 200 + 18 * (level - 1) + 8 * index);
    if (bear.along >= STEP)
    {
        bear.col += dx(bear.dir);
        bear.row += dy(bear.dir);
        bear.along = 0;
    }
}

void Game::caught()
{
    for (int tile : carried)
        items[tile] = 1; // what was being carried goes back on the floor
    carried.clear();
    phase = Phase::CAUGHT;
    timer = 90;
    beep(300, 10);
    beep(220, 10);
    beep(150, 20);
}

void Game::beep(int hertz, int ticks)
{
    if (m_notes.size() < 8)
        m_notes.emplace_back(hertz, ticks);
}

void Game::sound()
{
    std::fill(m_audio.begin(), m_audio.end(), int16_t(0));
    if (m_notes.empty())
        return;
    int const period = HODL_SAMPLE_RATE / m_notes.front().first;
    for (int i = 0; i < SAMPLES_PER_TICK; i++)
    {
        m_wave = (m_wave + 1) % period;
        m_audio[i * 2] = m_audio[i * 2 + 1] = m_wave < period / 2 ? 3000 : -3000;
    }
    if (--m_notes.front().second <= 0)
        m_notes.erase(m_notes.begin());
}

void Game::fill(int x, int y, int w, int h, uint32_t colour)
{
    for (int row = std::max(y, 0); row < std::min(y + h, HEIGHT); row++)
        for (int col = std::max(x, 0); col < std::min(x + w, WIDTH); col++)
            m_pixels[row * WIDTH + col] = colour;
}

void Game::sprite(int x, int y, const char *const *rows, int height, uint32_t body, uint32_t detail)
{
    for (int row = 0; row < height; row++)
        for (int col = 0; rows[row][col]; col++)
            if (rows[row][col] != '.')
                fill(x + col, y + row, 1, 1, rows[row][col] == 'o' ? detail : body);
}

void Game::text(int x, int y, const char *what, uint32_t colour, int scale)
{
    for (; *what; what++, x += 4 * scale)
        for (Glyph const &glyph : FONT)
            if (glyph.letter == *what)
                for (int row = 0; row < 5; row++)
                    for (int col = 0; col < 3; col++)
                        if (glyph.rows[row] & (4 >> col))
                            fill(x + col * scale, y + row * scale, scale, scale, colour);
}

void Game::centred(int y, const char *what, uint32_t colour, int scale)
{
    text((WIDTH - (int(std::strlen(what)) * 4 - 1) * scale) / 2, y, what, colour, scale);
}

void Game::draw()
{
    fill(0, 0, WIDTH, HEIGHT, BLACK);

    text(8, 6, "SCORE", GREY);
    text(8, 15, std::to_string(score).c_str(), WHITE, 2);
    text(150, 6, "BEST", GREY);
    text(150, 15, std::to_string(best).c_str(), WHITE, 2);

    for (int row = 0; row < ROWS; row++)
        for (int col = 0; col < COLS; col++)
        {
            int const x = LEFT_EDGE + col * TILE, y = TOP_EDGE + row * TILE;
            if (!open_tile(col, row))
            {
                fill(x, y, TILE, TILE, STEEL);
                fill(x, y, TILE, 1, STEEL_LIGHT);
                fill(x, y, 1, TILE, STEEL_LIGHT);
                fill(x, y + TILE - 1, TILE, 1, STEEL_DARK);
                fill(x + TILE - 1, y, 1, TILE, STEEL_DARK);
                fill(x + 3, y + 3, 2, 2, STEEL_DARK); // rivet
                continue;
            }
            if (map_at(col, row) == 'V')
            {
                uint32_t const ring = carried.empty() ? GREY : (m_ticks / 8) % 2 ? GREEN : GOLD;
                fill(x + 1, y + 1, 14, 14, ring);
                fill(x + 3, y + 3, 10, 10, STEEL_DARK);
                fill(x + 7, y + 4, 2, 8, ring);
                fill(x + 4, y + 7, 8, 2, ring);
            }
            else if (items[row * COLS + col] == 1)
            {
                fill(x + 6, y + 5, 4, 6, GOLD);
                fill(x + 5, y + 6, 6, 4, GOLD);
                fill(x + 7, y + 7, 2, 2, rgb(180, 128, 10));
            }
            else if (items[row * COLS + col] == 2)
            {
                static const int HALF[8] = { 3, 5, 6, 5, 4, 3, 2, 1 };
                for (int line = 0; line < 8; line++)
                    fill(x + 8 - HALF[line], y + 4 + line, HALF[line] * 2, 1, line < 3 ? WHITE : CYAN);
            }
        }

    for (int i = 0; i < BEARS; i++)
    {
        bool const thawing = frozen > 90 || (frozen / 8) % 2;
        uint32_t const fur = frozen && thawing ? ICE : FUR;
        sprite(LEFT_EDGE + bears[i].x() + 2, TOP_EDGE + bears[i].y() + 2, BEAR, 12, fur, rgb(40, 24, 16));
    }
    if (phase != Phase::OVER && !(phase == Phase::CAUGHT && (timer / 6) % 2))
        sprite(LEFT_EDGE + player.x() + 2, TOP_EDGE + player.y() + 2, RUNNER, 12, GREEN, rgb(255, 214, 170));

    int const foot = TOP_EDGE + ROWS * TILE + 1;
    text(8, foot + 1, "LIVES", GREY);
    for (int i = 0; i < lives; i++)
        fill(32 + i * 6, foot + 1, 4, 5, GREEN);
    if (!carried.empty())
    {
        std::string const load = "CARRY " + std::to_string(carried.size()) + "  +" + std::to_string(bank_value(int(carried.size())));
        text(WIDTH - 8 - int(load.size()) * 4, foot + 1, load.c_str(), GOLD);
    }

    auto const banner = [this] (const char *line, uint32_t colour) {
        fill(LEFT_EDGE, TOP_EDGE + 100, COLS * TILE, 22, BLACK);
        centred(TOP_EDGE + 106, line, colour, 2);
    };
    if (phase == Phase::TITLE)
    {
        fill(LEFT_EDGE + 8, TOP_EDGE + 40, COLS * TILE - 16, 132, BLACK);
        centred(TOP_EDGE + 52, "VAULT RUN", GOLD, 4);
        centred(TOP_EDGE + 86, "GRAB THE COINS", WHITE, 2);
        centred(TOP_EDGE + 100, "BANK THEM IN THE VAULT", WHITE);
        centred(TOP_EDGE + 112, "CAUGHT - YOU DROP THE LOT", RED);
        centred(TOP_EDGE + 124, "DIAMONDS STOP THE BEARS", CYAN);
        if ((m_ticks / 30) % 2 == 0)
            centred(TOP_EDGE + 148, "PRESS START", GREEN, 2);
    }
    else if (phase == Phase::READY)
        banner("READY", GOLD);
    else if (phase == Phase::CLEARED)
        banner("VAULT FULL", GREEN);
    else if (phase == Phase::OVER)
        banner("GAME OVER", RED);
}

} // namespace vaultrun
