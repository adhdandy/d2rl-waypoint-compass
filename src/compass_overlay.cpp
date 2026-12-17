#include "compass_overlay.h"
#include <objbase.h>
#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <thread>

namespace CompassOverlay {
namespace {
constexpr UINT CompassResourceId = 3001;
constexpr wchar_t WindowClass[] = L"WaypointCompassOverlay";
constexpr float SourceWidth = 640.0f;
constexpr float SourceHeight = 640.0f;
constexpr float SourceCenterX = 319.74f;
constexpr float SourceCenterY = 338.63f;
constexpr float SourceMaxRadius = 336.63f;
constexpr float PinnedAlpha = 0.32f;
constexpr int MinSafetyMargin = 8;
Anchor g_anchor{Anchor::BottomRight};
int g_offsetX{9};
int g_offsetY{9};
CanShowFn g_canShow{};

struct SharedState {
    bool inSession{};
    bool active{};
    float dirX{};
    float dirY{};
    float width{};
    float height{};
};

SRWLOCK g_stateLock = SRWLOCK_INIT;
SharedState g_shared{};
HMODULE g_module{};
std::thread g_thread;
std::atomic<bool> g_running{};
ULONG_PTR g_gdiplusToken{};
bool g_gdiplusStarted{};

void Publish(bool inSession, bool active, float dirX, float dirY, float width, float height) noexcept {
    AcquireSRWLockExclusive(&g_stateLock);
    g_shared = {inSession, active, dirX, dirY, width, height};
    ReleaseSRWLockExclusive(&g_stateLock);
}

SharedState ReadState() noexcept {
    SharedState state{};
    AcquireSRWLockShared(&g_stateLock);
    state = g_shared;
    ReleaseSRWLockShared(&g_stateLock);
    return state;
}

LRESULT CALLBACK OverlayProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) noexcept {
    if (message == WM_NCHITTEST) return HTTRANSPARENT;
    return DefWindowProcW(window, message, wParam, lParam);
}

bool IsGameWindow(HWND window) noexcept {
    DWORD processId{};
    GetWindowThreadProcessId(window, &processId);
    if (processId == GetCurrentProcessId()) return true;
    wchar_t title[128]{};
    const int length = GetWindowTextW(window, title, 128);
    if (length <= 0) return false;
    for (int i = 0; i + 6 <= length; ++i) {
        if (_wcsnicmp(title + i, L"Diablo", 6) == 0) return true;
    }
    return false;
}

struct Surface {
    int size{};
    Gdiplus::Bitmap* bitmap{};
    HDC memoryDc{};
    HBITMAP dib{};
    HGDIOBJ oldBitmap{};
    void* bits{};

    void Release() noexcept {
        if (bitmap) delete bitmap;
        bitmap = nullptr;
        if (memoryDc && oldBitmap) SelectObject(memoryDc, oldBitmap);
        oldBitmap = nullptr;
        if (dib) DeleteObject(dib);
        dib = nullptr;
        if (memoryDc) DeleteDC(memoryDc);
        memoryDc = nullptr;
        bits = nullptr;
        size = 0;
    }

    bool Ensure(int requested) noexcept {
        if (size == requested && bitmap && memoryDc) return true;
        Release();
        try {
            bitmap = new Gdiplus::Bitmap(requested, requested, PixelFormat32bppPARGB);
        } catch (...) {
            bitmap = nullptr;
        }
        if (!bitmap || bitmap->GetLastStatus() != Gdiplus::Ok) {
            Release();
            return false;
        }
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = requested;
        info.bmiHeader.biHeight = -requested;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        memoryDc = CreateCompatibleDC(nullptr);
        if (!memoryDc) {
            Release();
            return false;
        }
        dib = CreateDIBSection(memoryDc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!dib || !bits) {
            Release();
            return false;
        }
        oldBitmap = SelectObject(memoryDc, dib);
        size = requested;
        return true;
    }
};

bool LoadCompass(HMODULE module, IStream** streamOut, Gdiplus::Bitmap** bitmapOut) noexcept {
    *streamOut = nullptr;
    *bitmapOut = nullptr;
    if (!module) return false;
    const HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(CompassResourceId), RT_RCDATA);
    if (!resource) return false;
    const DWORD size = SizeofResource(module, resource);
    if (!size) return false;
    const void* data = LockResource(LoadResource(module, resource));
    if (!data) return false;
    IStream* stream{};
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) || !stream) return false;
    ULONG written{};
    if (FAILED(stream->Write(data, size, &written)) || written != size) {
        stream->Release();
        return false;
    }
    LARGE_INTEGER zero{};
    stream->Seek(zero, STREAM_SEEK_SET, nullptr);
    Gdiplus::Bitmap* bitmap = Gdiplus::Bitmap::FromStream(stream, FALSE);
    if (!bitmap || bitmap->GetLastStatus() != Gdiplus::Ok) {
        delete bitmap;
        stream->Release();
        return false;
    }
    *streamOut = stream;
    *bitmapOut = bitmap;
    return true;
}

void RenderSurface(Surface& surface, Gdiplus::Bitmap* image, float angleDegrees, float alpha) noexcept {
    Gdiplus::Graphics graphics(surface.bitmap);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
    const float half = static_cast<float>(surface.size) * 0.5f;
    const float scale = (half - 1.0f) / SourceMaxRadius;
    graphics.TranslateTransform(half, half);
    graphics.RotateTransform(angleDegrees);
    Gdiplus::ImageAttributes attributes;
    Gdiplus::ColorMatrix matrix{};
    matrix.m[0][0] = 1.0f;
    matrix.m[1][1] = 1.0f;
    matrix.m[2][2] = 1.0f;
    matrix.m[3][3] = alpha;
    matrix.m[4][4] = 1.0f;
    attributes.SetColorMatrix(&matrix);
    const Gdiplus::RectF destination(-SourceCenterX * scale, -SourceCenterY * scale, SourceWidth * scale, SourceHeight * scale);
    graphics.DrawImage(image, destination, 0.0f, 0.0f, SourceWidth, SourceHeight, Gdiplus::UnitPixel, &attributes);
    graphics.Flush(Gdiplus::FlushIntentionSync);
    Gdiplus::Rect lockRect(0, 0, surface.size, surface.size);
    Gdiplus::BitmapData locked{};
    if (surface.bitmap->LockBits(&lockRect, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &locked) != Gdiplus::Ok) return;
    for (int y = 0; y < surface.size; ++y) {
        std::memcpy(static_cast<uint8_t*>(surface.bits) + static_cast<size_t>(y) * surface.size * 4,
            static_cast<const uint8_t*>(locked.Scan0) + static_cast<size_t>(y) * locked.Stride,
            static_cast<size_t>(surface.size) * 4);
    }
    surface.bitmap->UnlockBits(&locked);
}

void UpdateWindow(HWND window, Surface& surface, Gdiplus::Bitmap* image, bool& shown, int& lastX, int& lastY, int& lastBox,
    float& lastAngle, float& lastAlpha) noexcept {
    const SharedState state = ReadState();
    HWND foreground = GetForegroundWindow();
    RECT client{};
    POINT origin{};
    bool show = false;
    float clientWidth{};
    float clientHeight{};
    if (state.inSession && (!g_canShow || g_canShow()) && foreground && IsWindowVisible(foreground) && !IsIconic(foreground) && IsGameWindow(foreground)) {
        GetClientRect(foreground, &client);
        clientWidth = static_cast<float>(client.right - client.left);
        clientHeight = static_cast<float>(client.bottom - client.top);
        if (std::fabs(clientWidth - state.width) <= 2.0f && std::fabs(clientHeight - state.height) <= 2.0f) {
            origin.x = client.left;
            origin.y = client.top;
            ClientToScreen(foreground, &origin);
            show = true;
        }
    }
    if (!show) {
        if (shown) {
            ShowWindow(window, SW_HIDE);
            shown = false;
        }
        return;
    }
    const float minDimension = std::min(clientWidth, clientHeight);
    const int box = std::clamp(static_cast<int>(std::lround(minDimension * 0.099f)), 72, 180);
    const int width = static_cast<int>(std::lround(clientWidth));
    const int height = static_cast<int>(std::lround(clientHeight));
    const int maxX = std::max(0, width - box);
    const int maxY = std::max(0, height - box);
    const int offsetX = std::clamp(g_offsetX, MinSafetyMargin, std::max(MinSafetyMargin, maxX - MinSafetyMargin));
    const int offsetY = std::clamp(g_offsetY, MinSafetyMargin, std::max(MinSafetyMargin, maxY - MinSafetyMargin));
    const bool right = g_anchor == Anchor::TopRight || g_anchor == Anchor::BottomRight;
    const bool bottom = g_anchor == Anchor::BottomLeft || g_anchor == Anchor::BottomRight;
    const int x = origin.x + (right ? std::clamp(maxX - offsetX, 0, maxX) : std::clamp(offsetX, 0, maxX));
    const int y = origin.y + (bottom ? std::clamp(maxY - offsetY, 0, maxY) : std::clamp(offsetY, 0, maxY));
    const float angle = state.active ? std::atan2(state.dirX, -state.dirY) * 57.2957795f : 0.0f;
    const float alpha = state.active ? 1.0f : PinnedAlpha;
    bool redraw = false;
    if (!surface.Ensure(box)) return;
    if (std::fabs(angle - lastAngle) > 0.05f || std::fabs(alpha - lastAlpha) > 0.005f || box != lastBox) {
        RenderSurface(surface, image, angle, alpha);
        lastAngle = angle;
        lastAlpha = alpha;
        lastBox = box;
        redraw = true;
    }
    if (!shown || redraw || x != lastX || y != lastY) {
        POINT destination{x, y};
        POINT source{0, 0};
        SIZE size{box, box};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        if (UpdateLayeredWindow(window, nullptr, &destination, &size, surface.memoryDc, &source, 0, &blend, ULW_ALPHA)) {
            lastX = x;
            lastY = y;
            if (!shown) {
                SetWindowPos(window, HWND_TOPMOST, x, y, box, box, SWP_NOACTIVATE | SWP_SHOWWINDOW);
                shown = true;
            } else {
                SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
            }
        }
    }
    if (shown) {
        SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
}

void Worker() noexcept {
    IStream* stream{};
    Gdiplus::Bitmap* image{};
    if (!LoadCompass(g_module, &stream, &image)) {
        if (image) delete image;
        if (stream) stream->Release();
        return;
    }
    const HINSTANCE instance = g_module;
    WNDCLASSEXW windowClass{sizeof(windowClass)};
    windowClass.lpfnWndProc = OverlayProc;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = WindowClass;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassExW(&windowClass)) {
        delete image;
        stream->Release();
        return;
    }
    const DWORD extendedStyle = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST;
    HWND window = CreateWindowExW(extendedStyle, WindowClass, L"", WS_POPUP, -10000, -10000, 8, 8, nullptr, nullptr, instance, nullptr);
    if (!window) {
        UnregisterClassW(WindowClass, instance);
        delete image;
        stream->Release();
        return;
    }
    Surface surface{};
    bool shown = false;
    int lastX{}, lastY{}, lastBox{};
    float lastAngle = 1e9f;
    float lastAlpha = -1.0f;
    while (g_running.load(std::memory_order_acquire)) {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        UpdateWindow(window, surface, image, shown, lastX, lastY, lastBox, lastAngle, lastAlpha);
        Sleep(16);
    }
    surface.Release();
    DestroyWindow(window);
    UnregisterClassW(WindowClass, instance);
    delete image;
    stream->Release();
}
} // namespace

bool Start(HMODULE module, Anchor anchor, int offsetX, int offsetY, CanShowFn canShow) noexcept {
    if (g_running.load(std::memory_order_acquire)) return true;
    g_module = module;
    g_anchor = anchor;
    g_offsetX = offsetX;
    g_offsetY = offsetY;
    g_canShow = canShow;
    Gdiplus::GdiplusStartupInput input{};
    if (Gdiplus::GdiplusStartup(&g_gdiplusToken, &input, nullptr) != Gdiplus::Ok) {
        g_module = nullptr;
        return false;
    }
    g_gdiplusStarted = true;
    g_running.store(true, std::memory_order_release);
    g_thread = std::thread(Worker);
    return true;
}

void Stop() noexcept {
    if (g_thread.joinable()) {
        g_running.store(false, std::memory_order_release);
        g_thread.join();
    }
    g_running.store(false, std::memory_order_release);
    Publish(false, false, 0.0f, 0.0f, 0.0f, 0.0f);
    if (g_gdiplusStarted) {
        Gdiplus::GdiplusShutdown(g_gdiplusToken);
        g_gdiplusStarted = false;
        g_gdiplusToken = 0;
    }
    g_module = nullptr;
}

void SetState(bool inSession, bool active, float dirX, float dirY, float screenWidth, float screenHeight) noexcept {
    Publish(inSession, active, dirX, dirY, screenWidth, screenHeight);
}
} // namespace CompassOverlay
