#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include "sim_platform.h"
#include "pico/stdlib.h"

static HWND gHwnd = NULL;
static HDC gHdc = NULL;
static bool gShouldQuit = false;
static int gDisplayW = 240;
static int gDisplayH = 320;
static int gScale = 2;

static LARGE_INTEGER gQpcFreq;
static LARGE_INTEGER gQpcStart;

static uint32_t* gDibBuffer = NULL;
static BITMAPINFO gBmi;

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CLOSE:
        case WM_DESTROY:
            gShouldQuit = true;
            PostQuitMessage(0);
            return 0;

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (gDibBuffer && gHdc) {
                SetStretchBltMode(hdc, COLORONCOLOR);
                StretchDIBits(
                    hdc,
                    0, 0, gDisplayW * gScale, gDisplayH * gScale,
                    0, 0, gDisplayW, gDisplayH,
                    gDibBuffer, &gBmi, DIB_RGB_COLORS, SRCCOPY
                );
            }
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_ERASEBKGND:
            return 1; // Prevent flicker

        default:
            return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

bool simPlatformInit(const char* title, int displayWidth, int displayHeight, int scale) {
    gDisplayW = displayWidth;
    gDisplayH = displayHeight;
    gScale = (scale < 1) ? 1 : scale;

    // High-resolution timer initialization
    QueryPerformanceFrequency(&gQpcFreq);
    QueryPerformanceCounter(&gQpcStart);
    timeBeginPeriod(1);

    // Allocate 32-bit DIB pixel buffer (ARGB)
    gDibBuffer = (uint32_t*)calloc((size_t)(gDisplayW * gDisplayH), sizeof(uint32_t));
    if (!gDibBuffer) {
        fprintf(stderr, "[SIM] Failed to allocate DIB pixel buffer\n");
        return false;
    }

    // Configure BITMAPINFO for top-down 32-bit DIB
    memset(&gBmi, 0, sizeof(gBmi));
    gBmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    gBmi.bmiHeader.biWidth = gDisplayW;
    gBmi.bmiHeader.biHeight = -gDisplayH; // Negative = top-down
    gBmi.bmiHeader.biPlanes = 1;
    gBmi.bmiHeader.biBitCount = 32;
    gBmi.bmiHeader.biCompression = BI_RGB;

    // Register Win32 Window Class
    WNDCLASSEXA wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(WNDCLASSEXA);
    wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = "PicoPortableSimClass";

    RegisterClassExA(&wc);

    // Calculate window rectangle for exact desired client dimensions
    int clientW = gDisplayW * gScale;
    int clientH = gDisplayH * gScale;

    RECT wr = {0, 0, clientW, clientH};
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&wr, style, FALSE);

    int winW = wr.right - wr.left;
    int winH = wr.bottom - wr.top;

    // Center window on desktop
    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);
    int posX = (screenW - winW) / 2;
    int posY = (screenH - winH) / 2;

    gHwnd = CreateWindowExA(
        0,
        "PicoPortableSimClass",
        title,
        style,
        posX, posY, winW, winH,
        NULL, NULL, GetModuleHandleA(NULL), NULL
    );

    if (!gHwnd) {
        fprintf(stderr, "[SIM] Failed to create Win32 window\n");
        return false;
    }

    gHdc = GetDC(gHwnd);
    SetStretchBltMode(gHdc, COLORONCOLOR);

    ShowWindow(gHwnd, SW_SHOW);
    UpdateWindow(gHwnd);

    return true;
}

void simPlatformShutdown(void) {
    timeEndPeriod(1);
    if (gHdc && gHwnd) {
        ReleaseDC(gHwnd, gHdc);
        gHdc = NULL;
    }
    if (gHwnd) {
        DestroyWindow(gHwnd);
        gHwnd = NULL;
    }
    if (gDibBuffer) {
        free(gDibBuffer);
        gDibBuffer = NULL;
    }
}

void simPlatformPollEvents(void) {
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            gShouldQuit = true;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

bool simPlatformShouldQuit(void) {
    return gShouldQuit;
}

void simPlatformPresentRGB565(const uint16_t* pixels, int width, int height) {
    if (!gDibBuffer || !gHdc || !pixels) return;

    int totalPixels = width * height;
    for (int i = 0; i < totalPixels; i++) {
        uint16_t p = pixels[i];
        // Extract RGB565 to 32-bit XRGB8888
        uint8_t r = (uint8_t)(((p >> 11) & 0x1F) * 255 / 31);
        uint8_t g = (uint8_t)(((p >> 5)  & 0x3F) * 255 / 63);
        uint8_t b = (uint8_t)((p & 0x1F)         * 255 / 31);
        gDibBuffer[i] = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
    }

    StretchDIBits(
        gHdc,
        0, 0, gDisplayW * gScale, gDisplayH * gScale,
        0, 0, width, height,
        gDibBuffer, &gBmi, DIB_RGB_COLORS, SRCCOPY
    );
}

void simPlatformSetWindowTitle(const char* title) {
    if (gHwnd && title) {
        SetWindowTextA(gHwnd, title);
    }
}

uint64_t simPlatformGetTimeUs(void) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (uint64_t)((now.QuadPart - gQpcStart.QuadPart) * 1000000ULL / gQpcFreq.QuadPart);
}

void simPlatformSleepUs(uint64_t us) {
    if (us == 0) return;
    uint64_t start = simPlatformGetTimeUs();
    if (us >= 2000) {
        Sleep((DWORD)((us - 1000) / 1000));
    }
    while ((simPlatformGetTimeUs() - start) < us) {
        tight_loop_contents();
    }
}

void simPlatformSleepMs(uint32_t ms) {
    simPlatformSleepUs((uint64_t)ms * 1000ULL);
}

// Implementations for pico/stdlib.h functions
void stdio_init_all(void) {
    // Console output on Windows standard console
}

uint64_t time_us_64(void) {
    return simPlatformGetTimeUs();
}

void sleep_us(uint64_t us) {
    simPlatformSleepUs(us);
}

void sleep_ms(uint32_t ms) {
    simPlatformSleepMs(ms);
}

