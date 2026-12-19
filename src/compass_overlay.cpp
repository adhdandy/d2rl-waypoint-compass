#include "compass_overlay.h"
#include <D2RLPlugin/api.h>
#include <objbase.h>
#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace CompassOverlay {
namespace {
using namespace D2RL;

constexpr UINT CompassResourceId = 3001;
constexpr char PanelName[] = "compass-hud/Compass";
constexpr char LayoutResourcePath[] = "data/global/ui/layouts/compass-hud/Compasshd.json";
constexpr char SpriteFilenamePrefix[] = "d2rloader/compass-hud/compass-";
constexpr char PinnedSpriteFilename[] = "d2rloader/compass-hud/compass-pinned";
constexpr char PinnedSpriteResourcePath[] = "data/hd/global/ui/d2rloader/compass-hud/compass-pinned.sprite";
constexpr char PinnedLowendSpriteResourcePath[] = "data/hd/global/ui/d2rloader/compass-hud/compass-pinned.lowend.sprite";
constexpr float SourceWidth = 640.0f;
constexpr float SourceHeight = 640.0f;
constexpr float SourceCenterX = 320.0f;
constexpr float SourceCenterY = 363.75f;
constexpr float SourceMaxRadius = 362.5f;
constexpr float PinnedAlpha = 0.32f;
constexpr int MinSafetyMargin = 8;
constexpr int AngleSteps = 180;
constexpr float AngleStepDegrees = 360.0f / static_cast<float>(AngleSteps);
constexpr int PinnedIndex = AngleSteps;
constexpr size_t SpriteCount = AngleSteps + 1;
constexpr int DesignHeight = 1801;
constexpr int CompassBox = 194;
constexpr double NativePanelScale = 1.6;

struct SharedState {
    bool inSession{};
    bool active{};
    float dirX{};
    float dirY{};
    float width{};
    float height{};
};

Anchor g_anchor{Anchor::BottomRight};
int g_offsetX{9};
int g_offsetY{9};
double g_scale{1.0};
HMODULE g_module{};
const PluginContext* g_ctx{};
const ResourceService* g_resources{};
const PanelService* g_panels{};
const WidgetService* g_widgets{};
const ThreadService* g_threads{};
std::atomic<bool> g_started{};
std::atomic<bool> g_syncQueued{};
SRWLOCK g_stateLock = SRWLOCK_INIT;
SharedState g_shared{};
uint64_t g_stateVersion{};
Panels::RegistrationHandle g_panelHandle{};
Resources::RegistrationHandle g_layoutHandle{};
std::array<Resources::RegistrationHandle, SpriteCount> g_spriteHandles{};
std::array<Resources::RegistrationHandle, SpriteCount> g_lowendSpriteHandles{};
Widgets::WidgetHandle g_widgetHandle{};
Widgets::WidgetHandle g_canvasHandle{};
Widgets::Rect g_widgetRect{};
bool g_canCorrectLayout{};
int g_correctionAttempts{4};
float g_layoutStateWidth{};
float g_layoutStateHeight{};
bool g_loggedLayout{};
int g_lastSpriteIndex{-1};
uint64_t g_retryDeadlineMs{};
ULONG_PTR g_gdiplusToken{};
bool g_gdiplusStarted{};
int g_clientWidth{1920};
int g_clientHeight{1080};
double g_aspect{16.0 / 9.0};
int g_boxDesign{CompassBox};
int g_spriteSize{225};

int ScaleLayoutX(int value) noexcept {
    return static_cast<int>(std::lround(
        static_cast<double>(value) * (2560.0 / 3200.0) * NativePanelScale));
}

int ScaleLayoutY(int value) noexcept {
    return static_cast<int>(std::lround(
        static_cast<double>(value) * (1440.0 / 1801.0) * NativePanelScale));
}

int CompassBoxPixels(int clientWidth, int clientHeight) noexcept {
    const int base = std::clamp(static_cast<int>(std::lround(
        std::min(clientWidth, clientHeight) * 0.1089)), 79, 198);
    return static_cast<int>(std::lround(static_cast<double>(base) * g_scale));
}

struct ViewportSearch {
    HWND window{};
    long long area{};
};

BOOL CALLBACK FindViewportWindow(HWND window, LPARAM parameter) noexcept {
    auto* search = reinterpret_cast<ViewportSearch*>(parameter);
    DWORD processId{};
    GetWindowThreadProcessId(window, &processId);
    if (processId != GetCurrentProcessId() || !IsWindowVisible(window) || IsIconic(window)) return TRUE;
    RECT client{};
    if (!GetClientRect(window, &client)) return TRUE;
    const long long width = client.right - client.left;
    const long long height = client.bottom - client.top;
    if (width < 320 || height < 240) return TRUE;
    const long long area = width * height;
    if (area > search->area) {
        search->window = window;
        search->area = area;
    }
    return TRUE;
}

void DetectViewport(int& width, int& height) noexcept {
    const auto tryWindow = [&width, &height](HWND window) noexcept {
        if (!window) return false;
        DWORD processId{};
        GetWindowThreadProcessId(window, &processId);
        if (processId != GetCurrentProcessId() || !IsWindowVisible(window) || IsIconic(window)) return false;
        RECT client{};
        if (!GetClientRect(window, &client)) return false;
        const int w = client.right - client.left;
        const int h = client.bottom - client.top;
        if (w < 320 || h < 240) return false;
        width = w;
        height = h;
        return true;
    };
    if (tryWindow(GetForegroundWindow())) return;
    ViewportSearch search{};
    EnumWindows(FindViewportWindow, reinterpret_cast<LPARAM>(&search));
    if (tryWindow(search.window)) return;
    width = GetSystemMetrics(SM_CXSCREEN);
    height = GetSystemMetrics(SM_CYSCREEN);
    if (width < 320 || height < 240) {
        width = 1920;
        height = 1080;
    }
}

void Publish(const SharedState& state) noexcept {
    AcquireSRWLockExclusive(&g_stateLock);
    if (std::memcmp(&g_shared, &state, sizeof(SharedState)) != 0) {
        g_shared = state;
        ++g_stateVersion;
    }
    ReleaseSRWLockExclusive(&g_stateLock);
}

SharedState ReadState(uint64_t& version) noexcept {
    SharedState state{};
    AcquireSRWLockShared(&g_stateLock);
    state = g_shared;
    version = g_stateVersion;
    ReleaseSRWLockShared(&g_stateLock);
    return state;
}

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

void RenderUpright(Gdiplus::Bitmap* image, Gdiplus::Bitmap* target) noexcept {
    Gdiplus::Graphics graphics(target);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
    const float half = static_cast<float>(target->GetWidth()) * 0.5f;
    const float scale = (half - 1.0f) / SourceMaxRadius;
    graphics.TranslateTransform(half, half);
    const Gdiplus::RectF destination(-SourceCenterX * scale, -SourceCenterY * scale, SourceWidth * scale, SourceHeight * scale);
    graphics.DrawImage(image, destination, 0.0f, 0.0f, SourceWidth, SourceHeight, Gdiplus::UnitPixel);
    graphics.Flush(Gdiplus::FlushIntentionSync);
}

bool BuildSprite(Gdiplus::Bitmap* upright, float angleDegrees, float alpha, std::vector<uint8_t>& bytes) noexcept {
    try {
        const int spriteSize = static_cast<int>(upright->GetWidth());
        Gdiplus::Bitmap target(spriteSize, spriteSize, PixelFormat32bppARGB);
        if (target.GetLastStatus() != Gdiplus::Ok) return false;
        Gdiplus::Graphics graphics(&target);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
        const float half = static_cast<float>(spriteSize) * 0.5f;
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
        const Gdiplus::RectF destination(-half, -half, static_cast<float>(spriteSize), static_cast<float>(spriteSize));
        graphics.DrawImage(upright, destination, 0.0f, 0.0f, static_cast<float>(spriteSize), static_cast<float>(spriteSize), Gdiplus::UnitPixel, &attributes);
        graphics.Flush(Gdiplus::FlushIntentionSync);

        Gdiplus::Rect lockRect(0, 0, spriteSize, spriteSize);
        Gdiplus::BitmapData locked{};
        if (target.LockBits(&lockRect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &locked) != Gdiplus::Ok) return false;
        constexpr size_t HeaderSize = 40;
        const size_t pixelBytes = static_cast<size_t>(spriteSize) * spriteSize * 4;
        bytes.assign(HeaderSize + pixelBytes, 0);
        std::memcpy(bytes.data(), "SpA1", 4);
        const uint16_t version = 31;
        const uint16_t frameWidth = static_cast<uint16_t>(spriteSize);
        const uint32_t width = static_cast<uint32_t>(spriteSize);
        const uint32_t height = static_cast<uint32_t>(spriteSize);
        const uint32_t frameCount = 1;
        std::memcpy(bytes.data() + 4, &version, sizeof(version));
        std::memcpy(bytes.data() + 6, &frameWidth, sizeof(frameWidth));
        std::memcpy(bytes.data() + 8, &width, sizeof(width));
        std::memcpy(bytes.data() + 12, &height, sizeof(height));
        std::memcpy(bytes.data() + 20, &frameCount, sizeof(frameCount));
        uint8_t* output = bytes.data() + HeaderSize;
        for (int y = 0; y < spriteSize; ++y) {
            const uint8_t* row = static_cast<const uint8_t*>(locked.Scan0) + static_cast<size_t>(y) * locked.Stride;
            for (int x = 0; x < spriteSize; ++x) {
                output[0] = row[2];
                output[1] = row[1];
                output[2] = row[0];
                output[3] = row[3];
                output += 4;
                row += 4;
            }
        }
        target.UnlockBits(&locked);
        return true;
    } catch (...) {
        return false;
    }
}

bool RegisterResource(const char* path, const void* bytes, uint64_t byteCount, Resources::RegistrationHandle& handle) noexcept {
    if (!g_ctx || !g_resources || !g_resources->registerResource || !path || !bytes || !byteCount) return false;
    Resources::ResourceRegistration registration{};
    registration.structSize = Resources::ResourceRegistrationSize;
    registration.flags = 0;
    registration.path = path;
    registration.bytes = bytes;
    registration.byteCount = byteCount;
    return g_resources->registerResource(g_ctx, &registration, &handle) == Resources::Result::Success
        && handle != Resources::InvalidHandle;
}

std::string BuildLayout(Anchor anchor, int offsetX, int offsetY) noexcept {
    const int designWidth = std::max(CompassBox, static_cast<int>(std::lround(1800.0 * g_aspect)));
    const double xUnitsPerPixel = 1800.0 / static_cast<double>(g_clientHeight);
    const double yUnitsPerPixel = static_cast<double>(DesignHeight) / static_cast<double>(g_clientHeight);
    const int offX = std::clamp(static_cast<int>(std::lround(std::max(offsetX, MinSafetyMargin) * xUnitsPerPixel)),
        0, std::max(0, designWidth - g_boxDesign));
    const int offY = std::clamp(static_cast<int>(std::lround(std::max(offsetY, MinSafetyMargin) * yUnitsPerPixel)),
        0, std::max(0, DesignHeight - g_boxDesign));
    const bool right = anchor == Anchor::TopRight || anchor == Anchor::BottomRight;
    const bool bottom = anchor == Anchor::BottomLeft || anchor == Anchor::BottomRight;
    const int x = right ? designWidth - g_boxDesign - offX : offX;
    const int y = bottom ? DesignHeight - g_boxDesign - offY : offY;
    const int rootWidth = ScaleLayoutX(designWidth);
    const int rootHeight = ScaleLayoutY(DesignHeight);
    const int rootX = -rootWidth / 2;
    const int rootY = -rootHeight;
    const int boxWidth = ScaleLayoutX(g_boxDesign);
    const int boxHeight = ScaleLayoutY(g_boxDesign);
    const int childX = ScaleLayoutX(x);
    const int childY = ScaleLayoutY(y);
    g_widgetRect = {childX, childY, boxWidth, boxHeight};
    char json[1536]{};
    std::snprintf(json, sizeof(json),
        "{\n"
        "  \"type\": \"Panel\",\n"
        "  \"name\": \"compass-hud/Compass\",\n"
        "  \"fields\": {\n"
        "    \"priority\": 9000,\n"
        "    \"anchor\": { \"x\": 0.5, \"y\": 1.0 },\n"
        "    \"rect\": { \"x\": %d, \"y\": %d, \"width\": %d, \"height\": %d }\n"
        "  },\n"
        "  \"children\": [\n"
        "    {\n"
        "      \"type\": \"Widget\",\n"
        "      \"name\": \"CompassCanvas\",\n"
        "      \"fields\": {\n"
        "        \"rect\": { \"x\": 0, \"y\": 0, \"width\": %d, \"height\": %d }\n"
        "      },\n"
        "      \"children\": [\n"
        "        {\n"
        "          \"type\": \"ImageWidget\",\n"
        "          \"name\": \"CompassImage\",\n"
        "          \"fields\": {\n"
        "            \"rect\": { \"x\": %d, \"y\": %d, \"width\": %d, \"height\": %d },\n"
        "            \"filename\": \"d2rloader/compass-hud/compass-000\"\n"
        "          }\n"
        "        }\n"
        "      ]\n"
        "    }\n"
        "  ]\n"
        "}",
        rootX, rootY, rootWidth, rootHeight, rootWidth, rootHeight,
        childX, childY, boxWidth, boxHeight);
    return json;
}

bool PanelIsOpen() noexcept {
    if (!g_ctx || !g_panels || !g_panels->getPanelInfo || !g_panelHandle) return false;
    Panels::PanelInfo info{};
    info.structSize = Panels::PanelInfoSize;
    return g_panels->getPanelInfo(g_ctx, g_panelHandle, &info) == Panels::Result::Success
        && info.presentationState == Panels::PresentationState::Open;
}

bool ResolveWidget() noexcept {
    if (!g_ctx || !g_widgets || !g_widgets->findPanel || !g_widgets->findWidget) return false;
    Widgets::WidgetHandle panel{};
    if (g_widgets->findPanel(g_ctx, PanelName, &panel) != Widgets::Result::Success || !panel) return false;
    Widgets::WidgetHandle canvas{};
    if (g_widgets->findWidget(g_ctx, panel, "CompassCanvas", &canvas) != Widgets::Result::Success || !canvas) return false;
    Widgets::WidgetHandle widget{};
    if (g_widgets->findWidget(g_ctx, panel, "CompassImage", &widget) != Widgets::Result::Success || !widget) return false;
    g_canvasHandle = canvas;
    g_widgetHandle = widget;
    return true;
}

bool CorrectLayout(const SharedState& state) noexcept {
    if (!g_canCorrectLayout || !g_ctx || !g_widgets || !g_widgets->getWidgetRect
            || !g_widgets->getWidgetScreenRect || !g_canvasHandle || !g_widgetHandle) {
        g_correctionAttempts = 4;
        return false;
    }
    ++g_correctionAttempts;
    if (!std::isfinite(state.width) || !std::isfinite(state.height) || state.width < 320.0f || state.height < 240.0f) {
        g_correctionAttempts = 4;
        return false;
    }
    Widgets::ScreenRect canvasScreen{};
    Widgets::ScreenRect widgetScreen{};
    Widgets::Rect local{};
    if (g_widgets->getWidgetScreenRect(g_ctx, g_canvasHandle, &canvasScreen) != Widgets::Result::Success
            || g_widgets->getWidgetScreenRect(g_ctx, g_widgetHandle, &widgetScreen) != Widgets::Result::Success
            || g_widgets->getWidgetRect(g_ctx, g_widgetHandle, &local) != Widgets::Result::Success
            || canvasScreen.width < 1.0f || canvasScreen.height < 1.0f
            || widgetScreen.width < 1.0f || widgetScreen.height < 1.0f
            || local.width < 1 || local.height < 1) {
        g_correctionAttempts = 4;
        return false;
    }
    const int clientWidth = static_cast<int>(std::lround(state.width));
    const int clientHeight = static_cast<int>(std::lround(state.height));
    const int boxPixels = CompassBoxPixels(clientWidth, clientHeight);
    const int maxX = std::max(0, clientWidth - boxPixels);
    const int maxY = std::max(0, clientHeight - boxPixels);
    const int offsetX = std::clamp(g_offsetX, MinSafetyMargin, std::max(MinSafetyMargin, maxX - MinSafetyMargin));
    const int offsetY = std::clamp(g_offsetY, MinSafetyMargin, std::max(MinSafetyMargin, maxY - MinSafetyMargin));
    const bool right = g_anchor == Anchor::TopRight || g_anchor == Anchor::BottomRight;
    const bool bottom = g_anchor == Anchor::BottomLeft || g_anchor == Anchor::BottomRight;
    const float desiredX = static_cast<float>(right ? std::clamp(maxX - offsetX, 0, maxX) : std::clamp(offsetX, 0, maxX));
    const float desiredY = static_cast<float>(bottom ? std::clamp(maxY - offsetY, 0, maxY) : std::clamp(offsetY, 0, maxY));
    const float desiredWidth = static_cast<float>(boxPixels);
    const float desiredHeight = static_cast<float>(boxPixels);
    if (!g_loggedLayout) {
        g_loggedLayout = true;
        char message[384]{};
        std::snprintf(message, sizeof(message),
            "Waypoint Compass: layout canvas=(%.1f,%.1f %.1fx%.1f) widget=(%.1f,%.1f %.1fx%.1f) local=(%d,%d %dx%d) target=(%.1f,%.1f %.1fx%.1f) client=%.0fx%.0f.",
            canvasScreen.x, canvasScreen.y, canvasScreen.width, canvasScreen.height,
            widgetScreen.x, widgetScreen.y, widgetScreen.width, widgetScreen.height,
            local.x, local.y, local.width, local.height,
            desiredX, desiredY, desiredWidth, desiredHeight, state.width, state.height);
        g_ctx->LogInfo(message);
    }
    const float error = std::max(std::max(std::fabs(desiredX - widgetScreen.x), std::fabs(desiredY - widgetScreen.y)),
        std::max(std::fabs(desiredWidth - widgetScreen.width), std::fabs(desiredHeight - widgetScreen.height)));
    if (error <= 1.5f) {
        g_correctionAttempts = 4;
        return false;
    }
    const double localPerScreenX = static_cast<double>(local.width) / static_cast<double>(widgetScreen.width);
    const double localPerScreenY = static_cast<double>(local.height) / static_cast<double>(widgetScreen.height);
    Widgets::Rect adjusted{};
    adjusted.x = static_cast<int>(std::lround(local.x + (desiredX - widgetScreen.x) * localPerScreenX));
    adjusted.y = static_cast<int>(std::lround(local.y + (desiredY - widgetScreen.y) * localPerScreenY));
    adjusted.width = std::max(1, static_cast<int>(std::lround(desiredWidth * localPerScreenX)));
    adjusted.height = std::max(1, static_cast<int>(std::lround(desiredHeight * localPerScreenY)));
    if (adjusted.x == local.x && adjusted.y == local.y
            && adjusted.width == local.width && adjusted.height == local.height) {
        g_correctionAttempts = 4;
        return false;
    }
    g_widgetRect = adjusted;
    return true;
}

void ApplyState(const SharedState& state) noexcept {
    if (!g_panels || !g_widgets) return;
    const bool open = PanelIsOpen();
    if (!state.inSession) {
        if (open) (void)g_panels->closePanel(g_ctx, g_panelHandle);
        g_lastSpriteIndex = -1;
        g_retryDeadlineMs = 0;
        g_correctionAttempts = 4;
        g_layoutStateWidth = 0.0f;
        g_layoutStateHeight = 0.0f;
        g_loggedLayout = false;
        return;
    }
    if (!open && g_panels->openPanel(g_ctx, g_panelHandle) != Panels::Result::Success) return;
    if (!g_widgetHandle && !ResolveWidget()) return;
    if (state.width != g_layoutStateWidth || state.height != g_layoutStateHeight) {
        g_layoutStateWidth = state.width;
        g_layoutStateHeight = state.height;
        g_correctionAttempts = 0;
        g_loggedLayout = false;
    }
    bool forceSprite = false;
    if (g_correctionAttempts < 4) {
        forceSprite = CorrectLayout(state);
    }
    int index = PinnedIndex;
    if (state.active) {
        float angle = std::atan2(state.dirX, -state.dirY) * 57.2957795f;
        angle = std::fmod(angle, 360.0f);
        if (angle < 0.0f) angle += 360.0f;
        index = static_cast<int>(std::lround(angle / AngleStepDegrees)) % AngleSteps;
    }
    if (index == g_lastSpriteIndex && !forceSprite) return;
    char filename[96]{};
    if (index == PinnedIndex) {
        std::snprintf(filename, sizeof(filename), "%s", PinnedSpriteFilename);
    } else {
        std::snprintf(filename, sizeof(filename), "%s%03d", SpriteFilenamePrefix, index);
    }
    if (g_widgets->setImageSprite(g_ctx, g_widgetHandle, filename, &g_widgetRect) == Widgets::Result::Success) {
        g_lastSpriteIndex = index;
        g_retryDeadlineMs = 0;
    }
}

void RequestSync() noexcept;

void __cdecl OnSync(const PluginContext* context, void*) noexcept {
    if (context != g_ctx || !g_started.load(std::memory_order_acquire)) {
        g_syncQueued.store(false, std::memory_order_release);
        return;
    }
    uint64_t version{};
    const SharedState state = ReadState(version);
    ApplyState(state);
    g_syncQueued.store(false, std::memory_order_release);
    uint64_t latest{};
    (void)ReadState(latest);
    bool retry = false;
    const uint64_t now = GetTickCount64();
    const bool layoutPending = state.inSession && g_widgetHandle && g_correctionAttempts < 4;
    if (state.inSession && (g_lastSpriteIndex < 0 || layoutPending)) {
        if (g_retryDeadlineMs == 0) g_retryDeadlineMs = now + 2000;
        retry = now < g_retryDeadlineMs;
    } else if (g_lastSpriteIndex >= 0) {
        g_retryDeadlineMs = 0;
    }
    if (latest != version || retry) RequestSync();
}

void RequestSync() noexcept {
    if (!g_started.load(std::memory_order_acquire) || !g_threads || !g_threads->runOnUiThread || !g_ctx) return;
    if (g_syncQueued.exchange(true, std::memory_order_acq_rel)) return;
    if (g_threads->runOnUiThread(g_ctx, OnSync, nullptr) != Threads::Result::Success) {
        g_syncQueued.store(false, std::memory_order_release);
    }
}
} // namespace

bool Start(const PluginContext* context, HMODULE module, Anchor anchor, int offsetX, int offsetY, double scale) noexcept {
    if (g_started.load(std::memory_order_acquire)) return true;
    if (!context || !module) return false;
    g_ctx = context;
    g_module = module;
    g_anchor = anchor;
    g_offsetX = offsetX;
    g_offsetY = offsetY;
    g_scale = std::clamp(scale, 0.5, 2.0);
    if (context->QueryService(&g_resources) != ServiceQueryResult::Success
            || !HasResourceServiceField(g_resources, ResourceServiceRequiredSize)
            || !g_resources->registerResource || !g_resources->unregisterResource
        || context->QueryService(&g_panels) != ServiceQueryResult::Success
            || !HasPanelServiceField(g_panels, PanelServiceRequiredSize)
            || !g_panels->registerPanel || !g_panels->unregisterPanel
            || !g_panels->getPanelInfo || !g_panels->openPanel || !g_panels->closePanel
        || context->QueryService(&g_widgets) != ServiceQueryResult::Success
            || !HasWidgetServiceField(g_widgets, WidgetServiceGetWidgetStateFieldEnd)
            || !g_widgets->findPanel || !g_widgets->findWidget || !g_widgets->setImageSprite
        || context->QueryService(&g_threads) != ServiceQueryResult::Success
            || !HasThreadServiceField(g_threads, ThreadServiceRequiredSize)
            || !g_threads->runOnUiThread) {
        Stop();
        return false;
    }
    g_canCorrectLayout = HasWidgetServiceField(g_widgets, WidgetServiceGetWidgetScreenRectFieldEnd)
        && g_widgets->getWidgetRect && g_widgets->setWidgetRect && g_widgets->getWidgetScreenRect;
    DetectViewport(g_clientWidth, g_clientHeight);
    g_aspect = std::clamp(static_cast<double>(g_clientWidth) / static_cast<double>(g_clientHeight), 1.0, 4.0);
    const int boxPixels = CompassBoxPixels(g_clientWidth, g_clientHeight);
    g_boxDesign = std::clamp(static_cast<int>(std::lround(static_cast<double>(boxPixels) * DesignHeight / g_clientHeight)), 48, 400);
    g_spriteSize = ScaleLayoutX(g_boxDesign);
    if (g_spriteSize < 16 || g_spriteSize > 512) {
        g_boxDesign = static_cast<int>(std::lround(static_cast<double>(CompassBox) * g_scale));
        g_spriteSize = std::clamp(static_cast<int>(std::lround(248.0 * g_scale)), 16, 512);
    }
    Gdiplus::GdiplusStartupInput input{};
    if (Gdiplus::GdiplusStartup(&g_gdiplusToken, &input, nullptr) != Gdiplus::Ok) {
        Stop();
        return false;
    }
    g_gdiplusStarted = true;
    IStream* stream{};
    Gdiplus::Bitmap* image{};
    if (!LoadCompass(module, &stream, &image)) {
        Stop();
        return false;
    }
    const int lowendSpriteSize = std::max(16, g_spriteSize / 2);
    Gdiplus::Bitmap* upright{};
    Gdiplus::Bitmap* uprightLowend{};
    try {
        upright = new Gdiplus::Bitmap(g_spriteSize, g_spriteSize, PixelFormat32bppARGB);
        uprightLowend = new Gdiplus::Bitmap(lowendSpriteSize, lowendSpriteSize, PixelFormat32bppARGB);
    } catch (...) {
        uprightLowend = nullptr;
    }
    if (!upright || !uprightLowend || upright->GetLastStatus() != Gdiplus::Ok || uprightLowend->GetLastStatus() != Gdiplus::Ok) {
        delete upright;
        delete uprightLowend;
        delete image;
        stream->Release();
        Stop();
        return false;
    }
    RenderUpright(image, upright);
    RenderUpright(image, uprightLowend);
    delete image;
    stream->Release();
    const float angleStep = AngleStepDegrees;
    std::vector<uint8_t> bytes;
    std::vector<uint8_t> lowendBytes;
    bool ok = true;
    for (int step = 0; step < AngleSteps && ok; ++step) {
        const float angle = static_cast<float>(step) * angleStep;
        if (!BuildSprite(upright, angle, 1.0f, bytes)
                || !BuildSprite(uprightLowend, angle, 1.0f, lowendBytes)) {
            ok = false;
            break;
        }
        char path[128]{};
        char lowendPath[160]{};
        std::snprintf(path, sizeof(path), "data/hd/global/ui/d2rloader/compass-hud/compass-%03d.sprite", step);
        std::snprintf(lowendPath, sizeof(lowendPath), "data/hd/global/ui/d2rloader/compass-hud/compass-%03d.lowend.sprite", step);
        ok = RegisterResource(path, bytes.data(), bytes.size(), g_spriteHandles[step])
            && RegisterResource(lowendPath, lowendBytes.data(), lowendBytes.size(), g_lowendSpriteHandles[step]);
    }
    if (ok && BuildSprite(upright, 0.0f, PinnedAlpha, bytes)
            && BuildSprite(uprightLowend, 0.0f, PinnedAlpha, lowendBytes)) {
        ok = RegisterResource(PinnedSpriteResourcePath, bytes.data(), bytes.size(), g_spriteHandles[PinnedIndex])
            && RegisterResource(PinnedLowendSpriteResourcePath, lowendBytes.data(), lowendBytes.size(), g_lowendSpriteHandles[PinnedIndex]);
    } else {
        ok = false;
    }
    delete upright;
    delete uprightLowend;
    std::string layout;
    if (ok) {
        layout = BuildLayout(anchor, offsetX, offsetY);
        ok = RegisterResource(LayoutResourcePath, layout.data(), layout.size(), g_layoutHandle);
    }
    if (ok) {
        const Panels::PanelRegistration panel{sizeof(Panels::PanelRegistration), Panels::PanelFlags::None, "Compass"};
        ok = g_panels->registerPanel(g_ctx, &panel, &g_panelHandle) == Panels::Result::Success
            && g_panelHandle != Panels::InvalidHandle;
    }
    if (!ok) {
        Stop();
        return false;
    }
    g_lastSpriteIndex = -1;
    g_syncQueued.store(false, std::memory_order_release);
    g_started.store(true, std::memory_order_release);
    char message[160]{};
    std::snprintf(message, sizeof(message),
        "Waypoint Compass: native panel viewport=%dx%d box=%d sprite=%d.",
        g_clientWidth, g_clientHeight, g_boxDesign, g_spriteSize);
    context->LogInfo(message);
    uint64_t version{};
    if (ReadState(version).inSession) RequestSync();
    return true;
}

void Stop() noexcept {
    g_started.store(false, std::memory_order_release);
    g_syncQueued.store(false, std::memory_order_release);
    if (g_ctx && g_panels && g_panelHandle) {
        if (PanelIsOpen() && g_panels->closePanel) (void)g_panels->closePanel(g_ctx, g_panelHandle);
        if (g_panels->unregisterPanel) (void)g_panels->unregisterPanel(g_ctx, g_panelHandle);
        g_panelHandle = Panels::InvalidHandle;
    }
    if (g_ctx && g_resources && g_resources->unregisterResource) {
        if (g_layoutHandle != Resources::InvalidHandle) {
            (void)g_resources->unregisterResource(g_ctx, g_layoutHandle);
            g_layoutHandle = Resources::InvalidHandle;
        }
        for (auto& handle : g_spriteHandles) {
            if (handle != Resources::InvalidHandle) {
                (void)g_resources->unregisterResource(g_ctx, handle);
                handle = Resources::InvalidHandle;
            }
        }
        for (auto& handle : g_lowendSpriteHandles) {
            if (handle != Resources::InvalidHandle) {
                (void)g_resources->unregisterResource(g_ctx, handle);
                handle = Resources::InvalidHandle;
            }
        }
    }
    g_widgetHandle = Widgets::InvalidHandle;
    g_canvasHandle = Widgets::InvalidHandle;
    g_canCorrectLayout = false;
    g_correctionAttempts = 4;
    g_layoutStateWidth = 0.0f;
    g_layoutStateHeight = 0.0f;
    g_loggedLayout = false;
    g_lastSpriteIndex = -1;
    g_retryDeadlineMs = 0;
    g_widgetRect = {};
    Publish(SharedState{});
    g_module = nullptr;
    g_resources = nullptr;
    g_panels = nullptr;
    g_widgets = nullptr;
    g_threads = nullptr;
    g_ctx = nullptr;
    if (g_gdiplusStarted) {
        Gdiplus::GdiplusShutdown(g_gdiplusToken);
        g_gdiplusStarted = false;
        g_gdiplusToken = 0;
    }
}

void SetState(bool inSession, bool active, float dirX, float dirY, float screenWidth, float screenHeight) noexcept {
    SharedState state{};
    state.inSession = inSession;
    state.active = inSession && active;
    state.dirX = state.active ? dirX : 0.0f;
    state.dirY = state.active ? dirY : 0.0f;
    state.width = inSession ? screenWidth : 0.0f;
    state.height = inSession ? screenHeight : 0.0f;
    SharedState previous{};
    AcquireSRWLockShared(&g_stateLock);
    previous = g_shared;
    ReleaseSRWLockShared(&g_stateLock);
    if (std::memcmp(&previous, &state, sizeof(SharedState)) == 0) return;
    Publish(state);
    RequestSync();
}
} // namespace CompassOverlay
