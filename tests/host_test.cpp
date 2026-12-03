// license:BSD-3-Clause
//
// A stand-in for the game: loads the DLL at run time (as an Unreal plugin would) and
// uses only include/hodl_arcade.h. Built with Microsoft's compiler by tests/host_test.py.
//
//   host_test play  DLL ROM_DIR SAVE_DIR GAME OUT_DIR   play for 16 s, twice
//   host_test cycle DLL ROM_DIR SAVE_DIR                start and stop every built-in game

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>

#include "hodl_arcade.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

#define HODL_FUNCTIONS(X) \
    X(hodl_api_version) X(hodl_game_count) X(hodl_get_game) X(hodl_check_files) X(hodl_start) \
    X(hodl_get_state) X(hodl_stop) X(hodl_set_paused) X(hodl_set_buttons) X(hodl_move_trackball) \
    X(hodl_control_count) X(hodl_get_control) X(hodl_copy_frame) X(hodl_read_audio) X(hodl_get_error)

struct library
{
#define MEMBER(name) decltype(&::name) name = nullptr;
    HODL_FUNCTIONS(MEMBER)
#undef MEMBER
    HMODULE dll = nullptr;

    bool load(const char *path)
    {
        dll = LoadLibraryA(path);
        if (!dll)
        {
            std::printf("FAIL  cannot load %s (Windows error %lu)\n", path, GetLastError());
            return false;
        }
        bool ok = true;
#define LOAD(name) name = reinterpret_cast<decltype(&::name)>(GetProcAddress(dll, #name)); ok = ok && name;
        HODL_FUNCTIONS(LOAD)
#undef LOAD
        if (!ok)
            std::printf("FAIL  a function is missing from the DLL\n");
        return ok;
    }
};

library lib;
int failures = 0;

void check(bool passed, const char *what)
{
    std::printf("%s  %s\n", passed ? "pass" : "FAIL", what);
    std::fflush(stdout);
    if (!passed)
        failures++;
}

std::string last_error()
{
    char text[2000] = "";
    lib.hodl_get_error(text, sizeof(text));
    return text;
}

void write_bmp(std::string const &path, std::vector<uint32_t> const &pixels, int width, int height)
{
    BITMAPFILEHEADER file{};
    BITMAPINFOHEADER info{};
    info.biSize = sizeof(info);
    info.biWidth = width;
    info.biHeight = -height; // top row first
    info.biPlanes = 1;
    info.biBitCount = 32;
    file.bfType = 0x4d42;
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = DWORD(file.bfOffBits + pixels.size() * 4);
    FILE *out = std::fopen(path.c_str(), "wb");
    if (!out)
        return;
    std::fwrite(&file, sizeof(file), 1, out);
    std::fwrite(&info, sizeof(info), 1, out);
    std::fwrite(pixels.data(), 4, pixels.size(), out);
    std::fclose(out);
}

struct session_result
{
    bool ran = false;
    uint64_t frames = 0;
    double seconds = 0;
    size_t audio_frames = 0;
    int loudest = 0;
    bool picture = false;
    int width = 0, height = 0;
    std::vector<uint32_t> last;
};

hodl_status start(const char *game, const char *roms, const char *save, uint32_t flags)
{
    hodl_config config{};
    config.struct_size = sizeof(config);
    config.game = game;
    config.rom_dir = roms;
    config.save_dir = save;
    config.flags = flags;
    return lib.hodl_start(&config);
}

// Runs until `target` frames have been drawn. With `press`, coin, start and joystick.
session_result follow(uint64_t target, bool press, std::string const &shots)
{
    session_result result;
    std::vector<int16_t> sound(HODL_SAMPLE_RATE * 2);
    std::vector<uint32_t> pixels;
    ULONGLONG const began = GetTickCount64();
    ULONGLONG first_frame_at = 0;
    uint64_t first_frame = 0;
    uint64_t next_shot = 300;

    while (GetTickCount64() - began < 120000)
    {
        hodl_state const state = lib.hodl_get_state();
        if (state == HODL_FAILED || state == HODL_STOPPED)
            break;

        int width = 0, height = 0;
        uint64_t const number = lib.hodl_copy_frame(nullptr, 0, &width, &height);
        if (number)
        {
            if (!first_frame_at)
            {
                first_frame_at = GetTickCount64();
                first_frame = number;
            }
            result.ran = true;
            result.frames = number;
            result.width = width;
            result.height = height;
            pixels.resize(size_t(width) * height);
            lib.hodl_copy_frame(pixels.data(), pixels.size() * 4, &width, &height);
            result.last = pixels;
            for (uint32_t pixel : pixels)
                if ((pixel & 0xffffff) != (pixels[0] & 0xffffff))
                    result.picture = true;

            if (press)
            {
                uint32_t buttons = 0;
                if (number >= 360 && number < 375) buttons |= HODL_COIN1;
                if (number >= 480 && number < 495) buttons |= HODL_START1;
                if (number >= 660 && number < 750) buttons |= HODL_RIGHT;
                if (number >= 750 && number < 840) buttons |= HODL_DOWN;
                lib.hodl_set_buttons(0, buttons);
            }
            if (!shots.empty() && number >= next_shot)
            {
                write_bmp(shots + "_" + std::to_string(next_shot) + ".bmp", pixels, width, height);
                next_shot += 300;
            }
        }

        size_t const got = lib.hodl_read_audio(sound.data(), sound.size() / 2);
        result.audio_frames += got;
        for (size_t i = 0; i < got * 2; i++)
            result.loudest = std::max(result.loudest, std::abs(int(sound[i])));

        if (number >= target)
            break;
        Sleep(2);
    }
    if (first_frame_at && result.frames > first_frame)
        result.seconds = (GetTickCount64() - first_frame_at) / 1000.0;
    return result;
}

int play(const char *roms, const char *save, const char *game, std::string const &out)
{
    check(lib.hodl_api_version() == HODL_API_VERSION, "the DLL and the header agree on the version");
    check(lib.hodl_check_files("no-such-game", roms) == HODL_ERR_UNKNOWN_GAME, "an unknown game is refused");
    check(lib.hodl_check_files("dkong", (std::string(save) + "/nothing-here").c_str()) == HODL_ERR_MISSING_FILES,
          "missing ROM files are reported");
    check(start("dkong", (std::string(save) + "/nothing-here").c_str(), save, 0) == HODL_ERR_MISSING_FILES,
          "a game without files does not start");
    hodl_status const files = lib.hodl_check_files(game, roms);
    check(files == HODL_OK, "the test game's files are accepted");
    if (files != HODL_OK)
    {
        std::printf("      %s\n", last_error().c_str());
        return 1;
    }

    session_result runs[2];
    for (int press = 0; press < 2; press++)
    {
        std::printf("--- session %d: %s\n", press + 1, press ? "coin, start, joystick" : "no controls touched");
        check(start(game, roms, save, 0) == HODL_OK, "the game starts");
        check(start(game, roms, save, 0) == HODL_ERR_BUSY, "a second game at the same time is refused");
        session_result &r = runs[press];
        r = follow(900, press != 0, out + (press ? "/pressed" : "/untouched"));
        if (!r.ran)
            std::printf("      %s\n", last_error().c_str());
        double const rate = r.seconds > 0 ? (r.frames - 1) / r.seconds : 0;
        std::printf("      %llu frames of %dx%d, about %.0f per second, %zu sound samples, loudest %d\n",
                    static_cast<unsigned long long>(r.frames), r.width, r.height, rate, r.audio_frames, r.loudest);
        check(r.frames >= 900, "it ran for 900 frames");
        check(r.picture, "the picture is not blank");
        check(rate > 50 && rate < 70, "it runs at normal speed");
        check(r.audio_frames > HODL_SAMPLE_RATE * 10, "sound arrives continuously");

        if (press)
        {
            int const count = lib.hodl_control_count();
            std::printf("      controls:");
            for (int i = 0; i < count; i++)
            {
                hodl_control control;
                if (lib.hodl_get_control(i, &control) == HODL_OK)
                    std::printf(" [P%d %s]", control.player + 1, control.label);
            }
            std::printf("\n");
            check(count > 0, "the game's controls are listed");

            lib.hodl_set_paused(1);
            Sleep(500);
            uint64_t const held = lib.hodl_copy_frame(nullptr, 0, nullptr, nullptr);
            std::vector<uint32_t> before(runs[1].last.size()), after(runs[1].last.size());
            int width, height;
            lib.hodl_copy_frame(before.data(), before.size() * 4, &width, &height);
            Sleep(1000);
            lib.hodl_copy_frame(after.data(), after.size() * 4, &width, &height);
            check(held != 0 && before == after, "pause freezes the picture");
            lib.hodl_set_paused(0);
        }
        lib.hodl_stop();
        check(lib.hodl_get_state() == HODL_STOPPED, "the game stops");
    }
    std::printf("--- across both sessions\n");
    check(runs[1].loudest > 0, "sound is not silent once a game is being played");
    check(runs[0].last != runs[1].last, "the controls change the game");
    return failures ? 1 : 0;
}

size_t memory_mb()
{
    PROCESS_MEMORY_COUNTERS counters{};
    GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters));
    return counters.WorkingSetSize / (1024 * 1024);
}

// The ways a start can go wrong or be cut short. None may take the host program down.
void rough_handling(const char *roms, const char *save)
{
    std::string const empty = std::string(save) + "/nothing-here";
    check(lib.hodl_check_files("pacman", roms) == HODL_ERR_BAD_FILES, "files with the wrong contents are reported");
    check(start("pacman", roms, save, 0) == HODL_ERR_BAD_FILES, "a game with wrong files does not start");

    check(start("pacman", empty.c_str(), save, HODL_SKIP_FILE_CHECK) == HODL_OK, "a start that is bound to fail");
    for (ULONGLONG const began = GetTickCount64(); lib.hodl_get_state() == HODL_STARTING && GetTickCount64() - began < 30000; )
        Sleep(5);
    check(lib.hodl_get_state() == HODL_FAILED, "it is reported as failed");
    std::printf("      %.200s\n", last_error().c_str());
    lib.hodl_stop();
    check(lib.hodl_get_state() == HODL_STOPPED, "and can be cleared away");

    for (int delay = 0; delay <= 200; delay += 50)
    {
        start("pacman", roms, save, HODL_SKIP_FILE_CHECK);
        Sleep(delay);
        lib.hodl_stop();
    }
    check(lib.hodl_get_state() == HODL_STOPPED, "stopping during start-up works");

    start("pacman", roms, save, HODL_SKIP_FILE_CHECK);
    follow(60, false, "");
    lib.hodl_set_paused(1);
    Sleep(300);
    lib.hodl_stop();
    check(lib.hodl_get_state() == HODL_STOPPED, "stopping while paused works");

    start("pacman", roms, save, HODL_SKIP_FILE_CHECK);
    check(follow(120, false, "").frames >= 120, "a game still runs after all that, and is not left paused");
    lib.hodl_stop();
}

int cycle(const char *roms, const char *save)
{
    rough_handling(roms, save);
    int const handling_failures = failures;

    int const count = lib.hodl_game_count();
    for (int i = 0; i < count; i++)
    {
        hodl_game game;
        if (lib.hodl_get_game(i, &game) != HODL_OK)
            continue;
        hodl_status const status = start(game.name, roms, save, HODL_UNTHROTTLED | HODL_SKIP_FILE_CHECK);
        session_result const r = status == HODL_OK ? follow(120, false, "") : session_result{};
        std::string controls;
        for (int c = 0; c < lib.hodl_control_count(); c++)
        {
            hodl_control control;
            if (lib.hodl_get_control(c, &control) == HODL_OK && control.player == 0)
                controls += std::string(controls.empty() ? "" : ", ") + control.label;
        }
        lib.hodl_stop();
        std::printf("      player 1 controls: %s\n", controls.c_str());
        bool const passed = r.frames >= 120 && !controls.empty();
        std::printf("%s  %-9s %4dx%-4d %zu MB in use%s%s\n", passed ? "pass" : "FAIL", game.name, r.width, r.height,
                    memory_mb(), passed ? "" : "  ", passed ? "" : last_error().c_str());
        std::fflush(stdout);
        if (!passed)
            failures++;
    }
    std::printf("%d of %d games started, ran and stopped in one process\n", count - (failures - handling_failures), count);
    return failures ? 1 : 0;
}

} // anonymous namespace

int main(int argc, char *argv[])
{
    if (argc < 5 || !lib.load(argv[2]))
        return 2;
    int result = 2;
    if (std::strcmp(argv[1], "play") == 0 && argc == 7)
        result = play(argv[3], argv[4], argv[5], argv[6]);
    else if (std::strcmp(argv[1], "cycle") == 0 && argc == 5)
        result = cycle(argv[3], argv[4]);

    // A game engine may unload the DLL when it shuts a plugin down.
    check(FreeLibrary(lib.dll) != 0, "the DLL unloads after use");
    check(lib.load(argv[2]) && lib.hodl_game_count() > 0, "and loads again");
    return failures && !result ? 1 : result;
}
