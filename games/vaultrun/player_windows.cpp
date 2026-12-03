// license:BSD-3-Clause
//
// A window to play Vault Run on a PC: arrows move, Enter starts, Esc quits.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>

#include "vaultrun.h"

#include <algorithm>
#include <cstring>

namespace {

vaultrun::Game *game;
uint32_t held = 0;

uint32_t bit_for(WPARAM key)
{
    switch (key)
    {
    case VK_UP:       return HODL_UP;
    case VK_DOWN:     return HODL_DOWN;
    case VK_LEFT:     return HODL_LEFT;
    case VK_RIGHT:    return HODL_RIGHT;
    case VK_RETURN:   return HODL_START1;
    case VK_SPACE:    return HODL_BUTTON1;
    default:          return 0;
    }
}

void paint(HWND window, HDC dc)
{
    RECT area;
    GetClientRect(window, &area);
    // Keep the cabinet's 3:4 shape, with black around it.
    int height = area.bottom, width = height * 3 / 4;
    if (width > area.right)
    {
        width = area.right;
        height = width * 4 / 3;
    }
    int const left = (area.right - width) / 2, top = (area.bottom - height) / 2;
    PatBlt(dc, 0, 0, left, area.bottom, BLACKNESS);
    PatBlt(dc, left + width, 0, area.right - left - width, area.bottom, BLACKNESS);
    PatBlt(dc, 0, 0, area.right, top, BLACKNESS);
    PatBlt(dc, 0, top + height, area.right, area.bottom - top - height, BLACKNESS);

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = vaultrun::WIDTH;
    info.bmiHeader.biHeight = -vaultrun::HEIGHT; // top row first
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, left, top, width, height, 0, 0, vaultrun::WIDTH, vaultrun::HEIGHT, game->pixels(), &info,
                  DIB_RGB_COLORS, SRCCOPY);
}

LRESULT CALLBACK handle(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message)
    {
    case WM_KEYDOWN:
        if (wparam == VK_ESCAPE)
            DestroyWindow(window);
        held |= bit_for(wparam);
        return 0;
    case WM_KEYUP:
        held &= ~bit_for(wparam);
        return 0;
    case WM_KILLFOCUS:
        held = 0;
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        paint(window, BeginPaint(window, &ps));
        EndPaint(window, &ps);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

// A few short buffers going round; if the sound card has not freed one, that tick is silent.
struct speaker
{
    static constexpr int COUNT = 6;
    HWAVEOUT out = nullptr;
    WAVEHDR headers[COUNT] = {};
    int16_t data[COUNT][vaultrun::SAMPLES_PER_TICK * 2] = {};

    void open()
    {
        WAVEFORMATEX format{};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = 2;
        format.nSamplesPerSec = HODL_SAMPLE_RATE;
        format.wBitsPerSample = 16;
        format.nBlockAlign = 4;
        format.nAvgBytesPerSec = HODL_SAMPLE_RATE * 4;
        if (waveOutOpen(&out, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR)
            out = nullptr; // play on without sound
    }

    void play(const int16_t *samples)
    {
        if (!out)
            return;
        for (int i = 0; i < COUNT; i++)
        {
            WAVEHDR &header = headers[i];
            if (header.dwFlags & WHDR_PREPARED)
            {
                if (!(header.dwFlags & WHDR_DONE))
                    continue;
                waveOutUnprepareHeader(out, &header, sizeof(header));
            }
            std::memcpy(data[i], samples, sizeof(data[i]));
            header = WAVEHDR{};
            header.lpData = reinterpret_cast<LPSTR>(data[i]);
            header.dwBufferLength = sizeof(data[i]);
            waveOutPrepareHeader(out, &header, sizeof(header));
            waveOutWrite(out, &header, sizeof(header));
            return;
        }
    }
};

} // anonymous namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show)
{
    SetProcessDPIAware();
    static vaultrun::Game the_game(GetTickCount() | 1);
    game = &the_game;

    WNDCLASSW type{};
    type.lpfnWndProc = handle;
    type.hInstance = instance;
    type.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
    type.lpszClassName = L"VaultRun";
    RegisterClassW(&type);

    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int const height = std::max(288, std::min(864, int(work.bottom - work.top) - 80));
    RECT frame{ 0, 0, height * 3 / 4, height };
    AdjustWindowRect(&frame, WS_OVERLAPPEDWINDOW, FALSE);
    HWND const window = CreateWindowW(type.lpszClassName, L"Vault Run", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, work.top,
                                      frame.right - frame.left, frame.bottom - frame.top, nullptr, nullptr, instance, nullptr);
    if (!window)
        return 1;
    ShowWindow(window, show);

    static speaker sound;
    sound.open();
    timeBeginPeriod(1);

    LARGE_INTEGER rate, now;
    QueryPerformanceFrequency(&rate);
    QueryPerformanceCounter(&now);
    long long next = now.QuadPart;
    bool running = true;
    while (running)
    {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            if (message.message == WM_QUIT)
                running = false;
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        QueryPerformanceCounter(&now);
        if (now.QuadPart < next)
        {
            Sleep(1);
            continue;
        }
        // After a stall (window being dragged) carry on from now; do not rush to catch up.
        next = std::max(next + rate.QuadPart / 60, now.QuadPart - rate.QuadPart / 20);
        game->tick(held);
        sound.play(game->audio());
        HDC const dc = GetDC(window);
        paint(window, dc);
        ReleaseDC(window, dc);
    }

    timeEndPeriod(1);
    if (sound.out)
        waveOutReset(sound.out);
    return 0;
}
