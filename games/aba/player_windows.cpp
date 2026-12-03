// license:BSD-3-Clause
//
// A window to play the three converted games on a PC.
// 1, 2, 3 choose. Space or Enter is the button. Arrows or the mouse steer. Esc goes back.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <mmsystem.h>

#include "crisp.h"

#include <algorithm>
#include <cstring>

namespace {

std::unique_ptr<aba::Game> game; // null: the list of games
uint32_t held = 0;
double mouse_dx = 0, mouse_dy = 0;
POINT mouse_at{ -1, -1 };
RECT picture{};

uint32_t bit_for(WPARAM key)
{
    switch (key)
    {
    case VK_UP:     return HODL_UP;
    case VK_DOWN:   return HODL_DOWN;
    case VK_LEFT:   return HODL_LEFT;
    case VK_RIGHT:  return HODL_RIGHT;
    case VK_SPACE:  return HODL_BUTTON1;
    case 'Z':       return HODL_BUTTON1;
    case VK_RETURN: return HODL_START1;
    default:        return 0;
    }
}

void paint(HWND window, HDC dc)
{
    RECT area;
    GetClientRect(window, &area);
    if (!game)
    {
        FillRect(dc, &area, HBRUSH(GetStockObject(WHITE_BRUSH)));
        const wchar_t *const list = L"Press a number:\n\n1   Accel B\n2   Ant Lion\n3   Balloon\n\n"
                                    L"Space = button      Arrows or mouse = steer      Esc = back\n\n"
                                    L"Converted from games by ABA Games (MIT License).";
        RECT text = area;
        InflateRect(&text, -60, -120);
        DrawTextW(dc, list, -1, &text, DT_LEFT | DT_NOPREFIX | DT_WORDBREAK);
        return;
    }
    // Whole-number scaling keeps the pixels square and sharp.
    int const scale = std::max(1, std::min(int(area.right) / game->width(), int(area.bottom) / game->height()));
    int const w = game->width() * scale, h = game->height() * scale;
    int const left = (area.right - w) / 2, top = (area.bottom - h) / 2;
    picture = RECT{ left, top, left + w, top + h };
    PatBlt(dc, 0, 0, left, area.bottom, BLACKNESS);
    PatBlt(dc, left + w, 0, area.right - left - w, area.bottom, BLACKNESS);
    PatBlt(dc, 0, 0, area.right, top, BLACKNESS);
    PatBlt(dc, 0, top + h, area.right, area.bottom - top - h, BLACKNESS);

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = game->width();
    info.bmiHeader.biHeight = -game->height();
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, left, top, w, h, 0, 0, game->width(), game->height(), game->pixels(), &info, DIB_RGB_COLORS, SRCCOPY);
}

LRESULT CALLBACK handle(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message)
    {
    case WM_KEYDOWN:
        if (wparam == VK_ESCAPE)
        {
            if (!game)
                DestroyWindow(window);
            game.reset();
            InvalidateRect(window, nullptr, TRUE);
        }
        else if (!game && wparam >= '1' && wparam < '1' + aba::GAME_COUNT)
        {
            game = aba::create(int(wparam - '1'), GetTickCount() | 1);
            held = 0;
            InvalidateRect(window, nullptr, TRUE);
        }
        else
            held |= bit_for(wparam);
        return 0;
    case WM_KEYUP:
        held &= ~bit_for(wparam);
        return 0;
    case WM_LBUTTONDOWN:
        held |= HODL_BUTTON1;
        return 0;
    case WM_LBUTTONUP:
        held &= ~HODL_BUTTON1;
        return 0;
    case WM_MOUSEMOVE:
    {
        POINT const now{ GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        if (game && mouse_at.x >= 0 && picture.right > picture.left)
        {
            double const scale = double(picture.right - picture.left) / game->width();
            mouse_dx += (now.x - mouse_at.x) / scale;
            mouse_dy += (now.y - mouse_at.y) / scale;
        }
        mouse_at = now;
        return 0;
    }
    case WM_KILLFOCUS:
        held = 0;
        return 0;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        paint(window, BeginPaint(window, &ps));
        EndPaint(window, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

struct speaker
{
    static constexpr int COUNT = 6;
    HWAVEOUT out = nullptr;
    WAVEHDR headers[COUNT] = {};
    int16_t data[COUNT][aba::SAMPLES_PER_TICK * 2] = {};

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
            out = nullptr;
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
    WNDCLASSW type{};
    type.lpfnWndProc = handle;
    type.hInstance = instance;
    type.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
    type.lpszClassName = L"HodlAbaGames";
    RegisterClassW(&type);

    RECT frame{ 0, 0, 800, 600 };
    AdjustWindowRect(&frame, WS_OVERLAPPEDWINDOW, FALSE);
    HWND const window = CreateWindowW(type.lpszClassName, L"Three arcade games", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                                      CW_USEDEFAULT, frame.right - frame.left, frame.bottom - frame.top, nullptr, nullptr,
                                      instance, nullptr);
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
            DispatchMessageW(&message);
        }
        QueryPerformanceCounter(&now);
        if (now.QuadPart < next)
        {
            Sleep(1);
            continue;
        }
        next = std::max(next + rate.QuadPart / 60, now.QuadPart - rate.QuadPart / 20);
        if (!game)
            continue;
        game->tick(held, mouse_dx, mouse_dy);
        mouse_dx = mouse_dy = 0;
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
