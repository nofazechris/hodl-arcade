// license:BSD-3-Clause
//
// Rule checks for Vault Run, plus pictures of a few moments for a person to look at.
// Built and run by games/vaultrun/build.py.

#include "vaultrun.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace vaultrun;

namespace {

int failures = 0;

void check(bool passed, const char *what)
{
    std::printf("%s  %s\n", passed ? "pass" : "FAIL", what);
    if (!passed)
        failures++;
}

void save(Game const &game, std::string const &path)
{
    FILE *out = std::fopen(path.c_str(), "wb");
    if (!out)
        return;
    std::fprintf(out, "P6\n%d %d\n255\n", WIDTH, HEIGHT);
    for (int i = 0; i < WIDTH * HEIGHT; i++)
    {
        uint32_t const p = game.pixels()[i];
        unsigned char const rgb[3] = { (unsigned char)(p >> 16), (unsigned char)(p >> 8), (unsigned char)p };
        std::fwrite(rgb, 1, 3, out);
    }
    std::fclose(out);
}

void ticks(Game &game, int count, uint32_t buttons = 0)
{
    while (count--)
        game.tick(buttons);
}

// A game under way, with the bears held still so they cannot interfere.
Game started()
{
    Game game(7);
    game.tick(HODL_START1);
    ticks(game, 90);
    game.frozen = 1000000;
    return game;
}

void maze_checks()
{
    int open = 0, vaults = 0, dead_ends = 0;
    std::vector<int> queue;
    std::vector<bool> seen(COLS * ROWS);
    for (int row = 0; row < ROWS; row++)
        for (int col = 0; col < COLS; col++)
        {
            if (!open_tile(col, row))
                continue;
            open++;
            vaults += map_at(col, row) == 'V';
            dead_ends += open_tile(col - 1, row) + open_tile(col + 1, row) + open_tile(col, row - 1) + open_tile(col, row + 1) < 2;
            if (queue.empty())
            {
                queue.push_back(row * COLS + col);
                seen[queue[0]] = true;
            }
        }
    for (size_t head = 0; head < queue.size(); head++)
    {
        int const col = queue[head] % COLS, row = queue[head] / COLS;
        int const next[4][2] = { { col - 1, row }, { col + 1, row }, { col, row - 1 }, { col, row + 1 } };
        for (auto const &n : next)
            if (open_tile(n[0], n[1]) && !seen[n[1] * COLS + n[0]])
            {
                seen[n[1] * COLS + n[0]] = true;
                queue.push_back(n[1] * COLS + n[0]);
            }
    }
    check(int(queue.size()) == open, "every open tile can be reached");
    check(dead_ends == 0, "the maze has no dead ends");
    check(vaults == 1, "there is one vault");
}

} // anonymous namespace

int main(int argc, char *argv[])
{
    std::string const shots = argc > 1 ? argv[1] : ".";
    maze_checks();

    {
        Game game;
        ticks(game, 100);
        check(game.phase == Phase::TITLE, "it waits on the title screen");
        save(game, shots + "/title.ppm");
        game.tick(HODL_START1);
        check(game.phase == Phase::READY && game.lives == 3, "start begins a game with three lives");
    }
    {
        Game game = started();
        int const col = game.player.col, floor = game.coins_on_floor();
        ticks(game, 40, HODL_LEFT);
        check(game.player.col < col, "the runner moves");
        check(!game.carried.empty() && game.coins_on_floor() == floor - int(game.carried.size()), "coins are picked up and carried");
        check(game.score == 0, "carried coins do not score yet");
        ticks(game, 300, HODL_LEFT);
        check(open_tile(game.player.col, game.player.row) && game.player.col == 1 && game.player.along == 0, "walls stop the runner");
        save(game, shots + "/carrying.ppm");
    }
    {
        Game game = started();
        game.carried = { 14, 15, 16, 17, 18 };
        game.player = Mover{ 5, 7 };
        ticks(game, 20, HODL_RIGHT);
        check(game.score == Game::bank_value(5) && game.carried.empty(), "reaching the vault banks the load");
        check(Game::bank_value(20) > 4 * Game::bank_value(5), "one big load is worth more than several small ones");
    }
    {
        Game game = started();
        int const floor = game.coins_on_floor();
        ticks(game, 60, HODL_LEFT);
        game.frozen = 0;
        game.bears[0] = game.player;
        game.tick(0);
        check(game.phase == Phase::CAUGHT, "a bear catches the runner");
        check(game.carried.empty() && game.coins_on_floor() == floor, "the load goes back on the floor");
        ticks(game, 90);
        check(game.lives == 2 && game.phase == Phase::READY, "a life is lost");
    }
    {
        Game game = started();
        game.frozen = 0;
        game.player = Mover{ 5, 3 };
        ticks(game, 20, HODL_RIGHT);
        check(game.frozen > 0, "a diamond freezes the bears");
        int const x = game.bears[0].x(), y = game.bears[0].y();
        ticks(game, 30);
        check(game.bears[0].x() == x && game.bears[0].y() == y, "frozen bears stay put");
    }
    {
        Game game = started();
        game.items.fill(0);
        game.carried = { 14 };
        game.player = Mover{ 5, 7 };
        ticks(game, 20, HODL_RIGHT);
        check(game.phase == Phase::CLEARED, "banking the last coin clears the level");
        ticks(game, 150);
        check(game.level == 2 && game.coins_on_floor() > 0, "the next level fills the maze again");
    }
    {
        Game game(3);
        game.tick(HODL_START1);
        int waited = 0;
        while (game.phase != Phase::OVER && waited < 60 * 600)
        {
            game.tick(0);
            waited++;
        }
        check(game.phase == Phase::OVER && game.lives == 0, "standing still ends in game over: the bears do hunt");
        save(game, shots + "/over.ppm");
        ticks(game, 240);
        check(game.phase == Phase::TITLE, "then it returns to the title");
    }
    {
        // A long run of random input: nobody may leave the maze.
        Game game(99);
        uint32_t mix = 12345, buttons = 0;
        bool inside = true, loud = false;
        int games = 0;
        for (int i = 0; i < 300000; i++)
        {
            mix = mix * 1664525u + 1013904223u;
            if (i % 20 == 0)
                buttons = 1u << ((mix >> 20) % 4);
            Phase const before = game.phase;
            game.tick(game.phase == Phase::TITLE ? (i % 2 ? HODL_START1 : 0) : buttons);
            games += before == Phase::TITLE && game.phase == Phase::READY;
            inside = inside && open_tile(game.player.col, game.player.row);
            for (Mover const &bear : game.bears)
                inside = inside && open_tile(bear.col, bear.row);
            loud = loud || game.audio()[0] != 0;
            if (i == 800)
                save(game, shots + "/playing.ppm");
        }
        std::printf("      %d games in the long run, best score %d\n", games, game.best);
        check(inside, "nobody leaves the maze in 300000 ticks of random play");
        check(games > 5, "games start and end over and over");
        check(loud, "there is sound");
    }
    std::printf("%d failed\n", failures);
    return failures ? 1 : 0;
}
