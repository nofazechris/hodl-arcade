// license:BSD-3-Clause
//
// Checks that the converted games start, play, score and end, and leaves pictures of them.
// Built and run by games/aba/build.py.

#include "crisp.h"

#include <algorithm>
#include <cstdio>
#include <string>

namespace {

int failures = 0;

void check(bool passed, std::string const &what)
{
    std::printf("%s  %s\n", passed ? "pass" : "FAIL", what.c_str());
    if (!passed)
        failures++;
}

void save(aba::Game const &game, std::string const &path)
{
    FILE *out = std::fopen(path.c_str(), "wb");
    if (!out)
        return;
    std::fprintf(out, "P6\n%d %d\n255\n", game.width(), game.height());
    for (int i = 0; i < game.width() * game.height(); i++)
    {
        uint32_t const p = game.pixels()[i];
        unsigned char const rgb[3] = { (unsigned char)(p >> 16), (unsigned char)(p >> 8), (unsigned char)p };
        std::fwrite(rgb, 1, 3, out);
    }
    std::fclose(out);
}

} // anonymous namespace

int main(int argc, char *argv[])
{
    std::string const shots = argc > 1 ? argv[1] : ".";
    const char *const names[aba::GAME_COUNT] = { "accelb", "antlion", "balloon" };

    for (int index = 0; index < aba::GAME_COUNT; index++)
    {
        std::string const name = names[index];

        // Left alone after starting, every one of them must end.
        auto idle = aba::create(index, 5);
        for (int i = 0; i < 60; i++)
            idle->tick(0);
        check(idle->state() == aba::State::TITLE, name + ": waits on its title screen");
        save(*idle, shots + "/" + name + "_title.ppm");
        idle->tick(HODL_BUTTON1);
        check(idle->state() == aba::State::PLAYING, name + ": the button starts it");
        int lasted = 0;
        while (idle->state() == aba::State::PLAYING && lasted < 60 * 120)
        {
            idle->tick(0);
            lasted++;
        }
        std::printf("      untouched, it lasted %.1f seconds\n", lasted / 60.0);
        check(idle->state() == aba::State::OVER && lasted > 60, name + ": it ends if nothing is done, but not at once");

        // A long run of random play: games start, score and end over and over.
        auto game = aba::create(index, 11);
        uint32_t mix = 4321, buttons = 0;
        int games = 0, best = 0, pictures = 0;
        bool sound = false, moving = false;
        std::vector<uint32_t> before;
        for (int i = 0; i < 200000; i++)
        {
            mix = mix * 1664525u + 1013904223u;
            if (i % 12 == 0)
            {
                buttons = ((mix >> 20) & 1) ? HODL_BUTTON1 : 0;
                buttons |= 1u << ((mix >> 24) % 4);
            }
            aba::State const was = game->state();
            game->tick(buttons);
            games += was != aba::State::PLAYING && game->state() == aba::State::PLAYING;
            best = std::max(best, game->score());
            sound = sound || game->audio()[0] != 0;
            if (game->state() == aba::State::PLAYING && game->score() > 0 && pictures == 0 && i % 7 == 0)
            {
                save(*game, shots + "/" + name + "_playing.ppm");
                pictures++;
            }
        }
        std::vector<uint32_t> const first(game->pixels(), game->pixels() + game->width() * game->height());
        for (int i = 0; i < 400 && !moving; i++)
        {
            game->tick(i % 40 < 20 ? HODL_BUTTON1 : 0);
            moving = !std::equal(first.begin(), first.end(), game->pixels());
        }
        std::printf("      %d games in the long run, best score %d\n", games, best);
        check(games > 3, name + ": starts again after game over");
        check(best > 0, name + ": points can be scored");
        check(sound, name + ": there is sound");
        check(moving, name + ": the picture moves");
    }
    std::printf("%d failed\n", failures);
    return failures ? 1 : 0;
}
