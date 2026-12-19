#include <D2RLPlugin/api.h>
#include <Windows.h>
#include "compass_overlay.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cfloat>
#include <cwchar>
#include <string_view>

namespace {
using namespace D2RL;

constexpr uintptr_t ClientGameGlobalRva = 0x2A9E020;
constexpr uintptr_t GetUnitRoomRva = 0x34B440;
constexpr uintptr_t GetServerUnitRva = 0x48FE80;
constexpr uintptr_t GetRoomListRva = 0x2EFDE0;
constexpr uintptr_t GetRoomFirstUnitRva = 0x2EFD90;
constexpr uintptr_t GetNextUnitRva = 0x34B4A0;
constexpr uintptr_t UnitTypeRva = 0x34B9D0;
constexpr uintptr_t ClassGetterRva = 0x349860;
constexpr uintptr_t ClassTailRva = 0x349865;
constexpr uintptr_t VersionGetterRva = 0x34A0E0;
constexpr uintptr_t ObjectLookupRva = 0x38FD00;
constexpr uintptr_t AimStateRva = 0x144640;
constexpr uintptr_t ReadAimRva = 0x1446C0;
constexpr uintptr_t RendererRva = 0x7E65A0;
constexpr uintptr_t PickWitnessRva = 0x7E7CE0;

constexpr std::array<uint8_t, 32> GetUnitRoomExpected{
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
    0xD9, 0x48, 0x85, 0xC9, 0x75, 0x13, 0x88, 0x4C,
    0x24, 0x30, 0x48, 0x8D, 0x4C, 0x24, 0x30, 0xE8,
    0x54, 0xA7, 0xFF, 0xFF, 0x84, 0xC0, 0x74, 0x01,
};
constexpr std::array<uint8_t, 32> GetServerUnitExpected{
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74,
    0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x41,
    0x8B, 0xD8, 0x8B, 0xF2, 0x48, 0x8B, 0xF9, 0x48,
    0x85, 0xC9, 0x75, 0x13, 0x88, 0x4C, 0x24, 0x38,
};
constexpr std::array<uint8_t, 13> GetRoomListExpected{
    0x8B, 0x41, 0x40, 0x41, 0x89, 0x00, 0x48, 0x8B,
    0x01, 0x48, 0x89, 0x02, 0xC3,
};
constexpr std::array<uint8_t, 8> GetRoomFirstUnitExpected{
    0x48, 0x8B, 0x81, 0xA8, 0x00, 0x00, 0x00, 0xC3,
};
constexpr std::array<uint8_t, 32> GetNextUnitExpected{
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
    0xD9, 0x48, 0x85, 0xC9, 0x75, 0x20, 0x88, 0x4C,
    0x24, 0x30, 0x48, 0x8D, 0x4C, 0x24, 0x30, 0xE8,
    0xB4, 0x9E, 0xFF, 0xFF, 0x84, 0xC0, 0x74, 0x01,
};
constexpr std::array<uint8_t, 32> UnitTypeExpected{
    0x48, 0x83, 0xEC, 0x28, 0x48, 0x85, 0xC9, 0x75,
    0x1D, 0x88, 0x4C, 0x24, 0x30, 0x48, 0x8D, 0x4C,
    0x24, 0x30, 0xE8, 0x39, 0x9E, 0xFF, 0xFF, 0x84,
    0xC0, 0x74, 0x01, 0xCC, 0xB8, 0x06, 0x00, 0x00,
};
constexpr std::array<uint8_t, 27> ClassTailExpected{
    0x85, 0xC9, 0x75, 0x1D, 0x88, 0x4C, 0x24, 0x30,
    0x48, 0x8D, 0x4C, 0x24, 0x30, 0xE8, 0x49, 0xCB,
    0xFF, 0xFF, 0x84, 0xC0, 0x74, 0x01, 0xCC, 0xB8,
    0xFF, 0xFF, 0xFF,
};
constexpr std::array<uint8_t, 32> VersionExpected{
    0x48, 0x83, 0xEC, 0x28, 0x48, 0x85, 0xC9, 0x75,
    0x1A, 0x88, 0x4C, 0x24, 0x30, 0x48, 0x8D, 0x4C,
    0x24, 0x30, 0xE8, 0x49, 0xC7, 0xFF, 0xFF, 0x84,
    0xC0, 0x74, 0x01, 0xCC, 0x32, 0xC0, 0x48, 0x83,
};
constexpr std::array<uint8_t, 32> ObjectsExpected{
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74,
    0x24, 0x20, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x8B,
    0xDA, 0xE8, 0x7A, 0x0D, 0xF7, 0xFF, 0x48, 0x8B,
    0xF0, 0x8B, 0xFB, 0x48, 0x3B, 0x98, 0x30, 0x15,
};
constexpr std::array<uint8_t, 32> AimStateExpected{
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x65, 0x48,
    0x8B, 0x04, 0x25, 0x58, 0x00, 0x00, 0x00, 0x8B,
    0x0D, 0x73, 0xFE, 0x46, 0x03, 0xBA, 0x6C, 0x12,
    0x00, 0x00, 0x48, 0x8B, 0x0C, 0xC8, 0x8B, 0x04,
};
constexpr std::array<uint8_t, 32> ReadAimExpected{
    0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57,
    0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x40,
    0x4C, 0x8B, 0xF1, 0x33, 0xFF, 0x48, 0x8B, 0xCA,
    0x89, 0x7C, 0x24, 0x78, 0x89, 0x7C, 0x24, 0x30,
};
constexpr std::array<uint8_t, 32> RendererExpected{
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x65, 0x48,
    0x8B, 0x04, 0x25, 0x58, 0x00, 0x00, 0x00, 0x8B,
    0x0D, 0x13, 0xDF, 0xDC, 0x02, 0xBA, 0x6C, 0x12,
    0x00, 0x00, 0x48, 0x8B, 0x0C, 0xC8, 0x8B, 0x04,
};
constexpr std::array<uint8_t, 32> PickWitnessExpected{
    0x40, 0x53, 0x57, 0x48, 0x81, 0xEC, 0x98, 0x00,
    0x00, 0x00, 0x48, 0x8B, 0x05, 0xD7, 0x35, 0x1E,
    0x02, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x84, 0x24,
    0x80, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x81, 0x28,
};
using GetUnitRoomFn = void*(__fastcall*)(void*);
using GetServerUnitFn = void*(__fastcall*)(void*, uint32_t, uint32_t);
using GetRoomListFn = void(__fastcall*)(void*, void***, uint32_t*);
using UnitFn = void*(__fastcall*)(void*);
using UnitTypeFn = uint32_t(__fastcall*)(void*);
using GetClassFn = uint32_t(__fastcall*)(void*, const char*, uint32_t);
using GetVersionFn = uint8_t(__fastcall*)(void*);
using ObjectLookupFn = const uint8_t*(__fastcall*)(uint8_t, uint32_t);
using AimStateFn = void*(__fastcall*)();
using ReadAimFn = void(__fastcall*)(void*, void*, float*, float*);
using RendererFn = void*(__fastcall*)();
using PickWitnessFn = bool(__fastcall*)(void*, float*, float*, uint64_t);

const PluginContext* g_ctx{};
const OverlayService* g_overlay{};
const ThreadService* g_threads{};
const LifecycleService* g_lifecycle{};
const SharedEventService* g_events{};
const WidgetService* g_widgets{};
uint8_t* g_base{};
Overlay::CallbackHandle g_frameHandle{};
std::array<Lifecycle::ListenerHandle, 4> g_lifeHandles{};
SharedEvents::ListenerHandle g_uiMessageHandle{};

GetUnitRoomFn g_getUnitRoom{};
GetServerUnitFn g_getServerUnit{};
GetRoomListFn g_getRoomList{};
UnitFn g_getRoomFirstUnit{};
UnitFn g_getNextUnit{};
UnitTypeFn g_unitType{};
GetClassFn g_getClass{};
GetVersionFn g_getVersion{};
ObjectLookupFn g_lookupObject{};
AimStateFn g_getAimState{};
ReadAimFn g_readAim{};
RendererFn g_getRenderer{};
PickWitnessFn g_pickWitness{};

std::atomic<bool> g_ready{};
std::atomic<bool> g_inSession{};
std::atomic<bool> g_gameplayVisible{};
std::atomic<bool> g_forceHidden{};
std::atomic<bool> g_moviePlaying{};
std::atomic<uint64_t> g_movieStartedMs{};
std::atomic<uint32_t> g_panelCodes{};
std::atomic<bool> g_panelProbeQueued{};
std::atomic<uint64_t> g_lastPanelProbeMs{};
std::atomic<bool> g_queued{};
std::atomic<uint32_t> g_playerId{UINT32_MAX};
std::atomic<int32_t> g_levelId{-1};
std::atomic<uint64_t> g_levelEpoch{1};
std::atomic<uint64_t> g_lastQueueMs{};

struct TargetState {
    bool hasTarget{};
    float playerX{};
    float playerY{};
    float targetX{};
    float targetY{};
    uint64_t tick{};
    uint64_t epoch{};
};
SRWLOCK g_stateLock = SRWLOCK_INIT;
TargetState g_published{};

struct FrameDirectionCache {
    bool valid{};
    uint64_t tick{};
    uint64_t epoch{};
    float width{};
    float height{};
    float dirX{};
    float dirY{};
    bool active{};
};
FrameDirectionCache g_frameDirection{};

struct WorldPoint {
    float x{};
    float y{};
};

bool FinitePoint(float x, float y) noexcept {
    return std::isfinite(x) && std::isfinite(y);
}

bool ValidWorldPoint(const WorldPoint& p) noexcept {
    return std::isfinite(p.x) && std::isfinite(p.y) && p.x >= 1.0f && p.x < 65535.0f && p.y >= 1.0f && p.y < 65535.0f;
}

constexpr uint32_t MaxLevelRooms = 1024;
constexpr uint32_t MaxLevelPresets = 16384;
constexpr uint32_t MaxLevelWaypoints = 16;
constexpr int SubtilesPerTile = 5;

struct LevelScan {
    uint32_t rooms{};
    uint32_t presets{};
    uint32_t waypointCount{};
    WorldPoint waypoints[MaxLevelWaypoints]{};
};

bool SamePoint(const WorldPoint& a, const WorldPoint& b) noexcept {
    return std::fabs(a.x - b.x) < 0.5f && std::fabs(a.y - b.y) < 0.5f;
}

void AddWaypoint(LevelScan& scan, int x, int y) noexcept {
    const WorldPoint point{static_cast<float>(x), static_cast<float>(y)};
    for (uint32_t i = 0; i < scan.waypointCount; ++i) {
        if (SamePoint(scan.waypoints[i], point)) return;
    }
    if (scan.waypointCount < MaxLevelWaypoints) scan.waypoints[scan.waypointCount++] = point;
}

bool ValidTileRect(int x, int y, int width, int height) noexcept {
    constexpr int MaxTile = 65535 / SubtilesPerTile;
    return x >= 0 && y >= 0 && width > 0 && height > 0 && width <= MaxTile && height <= MaxTile
        && x <= MaxTile - width && y <= MaxTile - height;
}

bool ScanLevelPresets(void* activeRoom, uint8_t dataFlag, LevelScan& out) noexcept {
    out = {};
    uintptr_t visitedRooms[MaxLevelRooms]{};
    __try {
        const uintptr_t roomEx = *reinterpret_cast<const uintptr_t*>(reinterpret_cast<const uint8_t*>(activeRoom) + 0x18);
        if (!roomEx) return false;
        const uintptr_t level = *reinterpret_cast<const uintptr_t*>(roomEx + 0x90);
        if (!level) return false;
        uintptr_t current = *reinterpret_cast<const uintptr_t*>(level + 0x10);
        while (current) {
            if (out.rooms >= MaxLevelRooms) return false;
            for (uint32_t i = 0; i < out.rooms; ++i) {
                if (visitedRooms[i] == current) return false;
            }
            visitedRooms[out.rooms++] = current;
            if (*reinterpret_cast<const uintptr_t*>(current + 0x90) != level) return false;
            const int rx = *reinterpret_cast<const int32_t*>(current + 0x60);
            const int ry = *reinterpret_cast<const int32_t*>(current + 0x64);
            const int rw = *reinterpret_cast<const int32_t*>(current + 0x68);
            const int rh = *reinterpret_cast<const int32_t*>(current + 0x6C);
            if (!ValidTileRect(rx, ry, rw, rh)) return false;
            uintptr_t preset = *reinterpret_cast<const uintptr_t*>(current + 0x98);
            while (preset) {
                if (out.presets >= MaxLevelPresets) return false;
                ++out.presets;
                const uint32_t type = *reinterpret_cast<const uint32_t*>(preset + 0x20);
                const uint32_t row = *reinterpret_cast<const uint32_t*>(preset + 0x04);
                const int px = *reinterpret_cast<const int32_t*>(preset + 0x08);
                const int py = *reinterpret_cast<const int32_t*>(preset + 0x24);
                if (type == 2 && px >= 0 && py >= 0 && px < rw * SubtilesPerTile && py < rh * SubtilesPerTile) {
                    const uint8_t* record = g_lookupObject(dataFlag, row);
                    if (record && (record[0x127] & 0x40) != 0) {
                        AddWaypoint(out, rx * SubtilesPerTile + px, ry * SubtilesPerTile + py);
                    }
                }
                const uintptr_t next = *reinterpret_cast<const uintptr_t*>(preset + 0x10);
                if (!next) break;
                if (next == preset) return false;
                preset = next;
            }
            current = *reinterpret_cast<const uintptr_t*>(current + 0x48);
        }
        return out.rooms != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool NearestPoint(const WorldPoint* points, uint32_t count, float px, float py, float& outX, float& outY, float& outDistanceSq) noexcept {
    bool found = false;
    outDistanceSq = FLT_MAX;
    for (uint32_t i = 0; i < count; ++i) {
        if (!FinitePoint(points[i].x, points[i].y)) continue;
        const float dx = points[i].x - px;
        const float dy = points[i].y - py;
        const float distanceSq = dx * dx + dy * dy;
        if (distanceSq < outDistanceSq) {
            outDistanceSq = distanceSq;
            outX = points[i].x;
            outY = points[i].y;
            found = true;
        }
    }
    return found;
}

void OfferActivePoint(float playerX, float playerY, float x, float y, float& bestDistanceSq, float& outX, float& outY, bool& found) noexcept {
    const float dx = x - playerX;
    const float dy = y - playerY;
    const float distanceSq = dx * dx + dy * dy;
    if (distanceSq < bestDistanceSq) {
        bestDistanceSq = distanceSq;
        outX = x;
        outY = y;
        found = true;
    }
}

constexpr char DefaultConfig[] = R"toml(# Waypoint Compass position in the game client.
# enabled: false disables the plugin without uninstalling it.
# anchor: "top_left", "top_right", "bottom_left" or "bottom_right".
# offset_x / offset_y: pixels inward from anchored edges (minimum 8). Restart D2R after editing.
# scale: compass size multiplier, clamped between 0.5 and 2.0.
[waypoint-compass]
enabled = true
anchor = "bottom_right"
offset_x = 9
offset_y = 9
scale = 1.0
)toml";

constexpr int DefaultOffset = 9;

struct CompassConfig {
    bool enabled{true};
    CompassOverlay::Anchor anchor{CompassOverlay::Anchor::BottomRight};
    int offsetX{DefaultOffset};
    int offsetY{DefaultOffset};
    double scale{1.0};
};

std::string_view Trim(std::string_view text) noexcept {
    const size_t first = text.find_first_not_of(" \t\r");
    if (first == std::string_view::npos) return {};
    return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

bool ParseConfigInt(std::string_view text, int& out) noexcept {
    text = Trim(text);
    if (text.empty()) return false;
    int value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) return false;
    out = value;
    return true;
}

bool ParseConfigDouble(std::string_view text, double& out) noexcept {
    text = Trim(text);
    if (text.empty()) return false;
    double value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size() || !std::isfinite(value)) return false;
    out = value;
    return true;
}

bool ParseConfigBool(std::string_view text, bool& out) noexcept {
    text = Trim(text);
    if (text == "true") {
        out = true;
        return true;
    }
    if (text == "false") {
        out = false;
        return true;
    }
    return false;
}

bool ParseAnchor(std::string_view text, CompassOverlay::Anchor& out) noexcept {
    text = Trim(text);
    if (text.size() < 2 || (text.front() != '"' && text.front() != '\'') || text.back() != text.front()) return false;
    const std::string_view value = text.substr(1, text.size() - 2);
    if (value == "top_left") out = CompassOverlay::Anchor::TopLeft;
    else if (value == "top_right") out = CompassOverlay::Anchor::TopRight;
    else if (value == "bottom_left") out = CompassOverlay::Anchor::BottomLeft;
    else if (value == "bottom_right") out = CompassOverlay::Anchor::BottomRight;
    else return false;
    return true;
}

bool ParseCompassConfig(std::string_view remaining, CompassConfig& out) noexcept {
    out = {};
    bool inSection = false;
    bool seenEnabled = false;
    bool seenAnchor = false;
    bool seenOffsetX = false;
    bool seenOffsetY = false;
    bool seenScale = false;
    bool valid = true;
    while (!remaining.empty()) {
        const size_t lineEnd = remaining.find('\n');
        std::string_view line = Trim(remaining.substr(0, lineEnd));
        remaining = lineEnd == std::string_view::npos ? std::string_view{} : remaining.substr(lineEnd + 1);
        if (const size_t hash = line.find('#'); hash != std::string_view::npos) line = Trim(line.substr(0, hash));
        if (line.empty()) continue;
        if (line.front() == '[') {
            inSection = line == "[waypoint-compass]";
            continue;
        }
        if (!inSection) continue;
        const size_t equals = line.find('=');
        if (equals == std::string_view::npos) {
            valid = false;
            continue;
        }
        const std::string_view key = Trim(line.substr(0, equals));
        const std::string_view value = Trim(line.substr(equals + 1));
        if (key == "enabled") {
            bool parsed{};
            if (seenEnabled || !ParseConfigBool(value, parsed)) valid = false;
            else {
                seenEnabled = true;
                out.enabled = parsed;
            }
        } else if (key == "anchor") {
            CompassOverlay::Anchor parsed{};
            if (seenAnchor || !ParseAnchor(value, parsed)) valid = false;
            else {
                seenAnchor = true;
                out.anchor = parsed;
            }
        } else if (key == "offset_x") {
            int parsed{};
            if (seenOffsetX || !ParseConfigInt(value, parsed)) valid = false;
            else {
                seenOffsetX = true;
                out.offsetX = parsed;
            }
        } else if (key == "offset_y") {
            int parsed{};
            if (seenOffsetY || !ParseConfigInt(value, parsed)) valid = false;
            else {
                seenOffsetY = true;
                out.offsetY = parsed;
            }
        } else if (key == "scale") {
            double parsed{};
            if (seenScale || !ParseConfigDouble(value, parsed)) valid = false;
            else {
                seenScale = true;
                out.scale = std::clamp(parsed, 0.5, 2.0);
            }
        }
    }
    return valid;
}

void DeleteLegacyConfig(const PluginContext* context) noexcept {
    if (!context || !context->pluginConfigPath || !context->pluginConfigPath[0]) return;
    wchar_t path[1024]{};
    if (wcsncpy_s(path, _countof(path), context->pluginConfigPath, _TRUNCATE) != 0) return;
    wchar_t* separator = nullptr;
    for (wchar_t* cursor = path; *cursor; ++cursor) {
        if (*cursor == L'\\' || *cursor == L'/') separator = cursor;
    }
    if (!separator) return;
    separator[1] = L'\0';
    if (wcscat_s(path, L"waypoint-compass.toml") == 0) (void)DeleteFileW(path);
}

bool ReadCompassConfig(const PluginContext* context, CompassConfig& out) noexcept {
    DeleteLegacyConfig(context);
    char buffer[4096]{};
    uint32_t required{};
    if (!context->ReadConfig(buffer, sizeof(buffer), &required) || required > sizeof(buffer)) return false;
    const size_t length = strnlen_s(buffer, sizeof(buffer));
    if (length >= sizeof(buffer)) return false;
    return ParseCompassConfig(std::string_view(buffer, length), out);
}

struct PanelTarget {
    const char* name;
    int parent;
};
constexpr size_t PanelCount = 7;
constexpr size_t PanelHud = 0;
constexpr size_t PanelHudHd = 1;
constexpr size_t PanelMovie = 2;
constexpr size_t PanelMovieAlt = 3;
constexpr size_t PanelLoad = 4;
constexpr size_t PanelMoviePlayer = 5;
constexpr size_t PanelMovieWidget = 6;
constexpr PanelTarget PanelTargets[PanelCount] = {
    {"HUDPanel", -1},
    {"HUDPanelHD", -1},
    {"InGameMoviePlayerPanel", -1},
    {"MoviePlayerPanel", -1},
    {"LoadScreenPanel", -1},
    {"MoviePlayer", static_cast<int>(PanelMovie)},
    {"MoviePlayerWidget", static_cast<int>(PanelMovie)},
};
constexpr uint64_t PanelProbeIntervalMs = 40;
constexpr bool DiagnosticLogging = false;

struct PanelObservation {
    Widgets::WidgetHandle handle{};
    bool found{};
    bool visible{};
};
PanelObservation g_panels[PanelCount]{};
bool g_panelLogInitialized{};
bool g_panelLogGameplay{};
bool g_panelLogForced{};
bool g_panelLogSession{};
std::array<uint8_t, PanelCount> g_panelLogStates{};

uint8_t ObservePanel(size_t index) noexcept {
    PanelObservation& panel = g_panels[index];
    if (!panel.handle) {
        Widgets::WidgetHandle handle{};
        const PanelTarget& target = PanelTargets[index];
        bool found = false;
        if (target.parent < 0) {
            found = g_widgets->findPanel(g_ctx, target.name, &handle) == Widgets::Result::Success;
        } else if (g_panels[target.parent].handle) {
            found = g_widgets->findWidget(g_ctx, g_panels[target.parent].handle, target.name, &handle) == Widgets::Result::Success;
        }
        if (found && handle) {
            panel.handle = handle;
            panel.found = true;
        }
    }
    bool visible = false;
    if (panel.handle) {
        Widgets::State state{};
        if (g_widgets->getWidgetState(g_ctx, panel.handle, &state) == Widgets::Result::Success) {
            panel.found = true;
            visible = state.visible;
        }
    }
    panel.visible = visible;
    return !panel.found ? 0 : (visible ? 2 : 1);
}

const char* PanelStateText(uint8_t state) noexcept {
    return state == 2 ? "visible" : (state == 1 ? "hidden" : "missing");
}

bool MoviePlaying() noexcept;

void __cdecl PollPanelGate(const PluginContext*, void*) noexcept {
    g_panelProbeQueued.store(false, std::memory_order_release);
    if (!g_ready.load(std::memory_order_acquire) || !g_widgets) return;
    std::array<uint8_t, PanelCount> states{};
    for (size_t i = 0; i < PanelCount; ++i) states[i] = ObservePanel(i);
    if (!g_ready.load(std::memory_order_acquire)) return;
    uint32_t packed = 0;
    for (size_t i = 0; i < PanelCount; ++i) packed |= static_cast<uint32_t>(states[i]) << (i * 2);
    g_panelCodes.store(packed, std::memory_order_release);
    const bool forced = g_forceHidden.load(std::memory_order_acquire);
    const bool moviePlaying = MoviePlaying();
    const bool hudVisible = states[PanelHud] == 2 || states[PanelHudHd] == 2;
    const bool blockingPanelVisible = states[PanelLoad] == 2;
    const bool gameplay = hudVisible && !blockingPanelVisible && !moviePlaying && !forced;
    g_gameplayVisible.store(gameplay, std::memory_order_release);
    if constexpr (DiagnosticLogging) {
        const bool session = g_inSession.load(std::memory_order_acquire);
        if (g_panelLogInitialized && gameplay == g_panelLogGameplay && forced == g_panelLogForced && session == g_panelLogSession && states == g_panelLogStates) return;
        g_panelLogInitialized = true;
        g_panelLogGameplay = gameplay;
        g_panelLogForced = forced;
        g_panelLogSession = session;
        g_panelLogStates = states;
        char message[640]{};
        std::snprintf(message, sizeof(message),
            "Waypoint Compass: panel gate session=%d gameplay=%d movie=%d forced=%d HUDPanel=%s HUDPanelHD=%s InGameMoviePlayerPanel=%s MoviePlayerPanel=%s LoadScreenPanel=%s MoviePlayer=%s MoviePlayerWidget=%s",
            session ? 1 : 0, gameplay ? 1 : 0, moviePlaying ? 1 : 0, forced ? 1 : 0, PanelStateText(states[PanelHud]), PanelStateText(states[PanelHudHd]),
            PanelStateText(states[PanelMovie]), PanelStateText(states[PanelMovieAlt]), PanelStateText(states[PanelLoad]),
            PanelStateText(states[PanelMoviePlayer]), PanelStateText(states[PanelMovieWidget]));
        if (g_ctx) g_ctx->LogInfo(message);
    }
}

constexpr uint64_t MovieGateTimeoutMs = 8ULL * 60ULL * 1000ULL;

bool MoviePlaying() noexcept {
    if (!g_moviePlaying.load(std::memory_order_acquire)) return false;
    if (GetTickCount64() - g_movieStartedMs.load(std::memory_order_relaxed) < MovieGateTimeoutMs) return true;
    g_moviePlaying.store(false, std::memory_order_release);
    return false;
}

SharedEvents::UiMessageAction __cdecl OnUiMessage(const PluginContext*, const SharedEvents::UiMessageEvent* event, void*) noexcept {
    if (!event || event->structSize < SharedEvents::UiMessageEventRequiredSize || !event->target || !event->command) {
        return SharedEvents::UiMessageAction::Continue;
    }
    const std::string_view target(event->target);
    const std::string_view command(event->command);
    if (target == "MoviePlayerMessage" && command == "Play") {
        g_movieStartedMs.store(GetTickCount64(), std::memory_order_relaxed);
        g_moviePlaying.store(true, std::memory_order_release);
        if constexpr (DiagnosticLogging) {
            if (g_ctx) g_ctx->LogInfo("Waypoint Compass: movie gate start.");
        }
    } else if (target == "Cinematics" && command == "MovieComplete") {
        g_moviePlaying.store(false, std::memory_order_release);
        if constexpr (DiagnosticLogging) {
            if (g_ctx) g_ctx->LogInfo("Waypoint Compass: movie gate end.");
        }
    }
    return SharedEvents::UiMessageAction::Continue;
}

void RequestPanelProbe() noexcept {
    if (!g_ready.load(std::memory_order_acquire) || !g_threads || !g_ctx) return;
    const uint64_t now = GetTickCount64();
    if (now - g_lastPanelProbeMs.load(std::memory_order_relaxed) < PanelProbeIntervalMs) return;
    if (g_panelProbeQueued.exchange(true, std::memory_order_acq_rel)) return;
    g_lastPanelProbeMs.store(now, std::memory_order_relaxed);
    if (g_threads->runOnUiThread(g_ctx, PollPanelGate, nullptr) != Threads::Result::Success) {
        g_panelProbeQueued.store(false, std::memory_order_release);
    }
}

bool GameplayVisible() noexcept {
    if (!g_ready.load(std::memory_order_acquire)) return false;
    if (MoviePlaying()) return false;
    RequestPanelProbe();
    return g_gameplayVisible.load(std::memory_order_acquire);
}

ConsoleCommandResult __cdecl OnCompassCommand(D2R::Game::Client*, const ConsoleCommandContext* command, void*) noexcept {
    const std::string_view args = command && command->args ? Trim(command->args) : std::string_view{};
    const PluginContext* plugin = command && command->plugin ? command->plugin : g_ctx;
    if (args == "hide") {
        g_forceHidden.store(true, std::memory_order_release);
        g_lastPanelProbeMs.store(0, std::memory_order_relaxed);
        if (plugin) plugin->WriteConsoleMessage("Waypoint Compass: test override active, compass forced hidden. Use 'wpcompass show' to restore.", ConsoleMessageKind::Output);
        return ConsoleCommandResult::Handled;
    }
    if (args == "show") {
        g_forceHidden.store(false, std::memory_order_release);
        g_lastPanelProbeMs.store(0, std::memory_order_relaxed);
        if (plugin) plugin->WriteConsoleMessage("Waypoint Compass: test override cleared.", ConsoleMessageKind::Output);
        return ConsoleCommandResult::Handled;
    }
    if (args == "status") {
        const uint32_t codes = g_panelCodes.load(std::memory_order_acquire);
        auto code = [codes](size_t index) noexcept { return static_cast<uint8_t>((codes >> (index * 2)) & 3u); };
        char message[640]{};
        std::snprintf(message, sizeof(message),
            "Waypoint Compass: session=%d gameplay=%d movie=%d forced=%d HUDPanel=%s HUDPanelHD=%s InGameMoviePlayerPanel=%s MoviePlayerPanel=%s LoadScreenPanel=%s MoviePlayer=%s MoviePlayerWidget=%s",
            g_inSession.load(std::memory_order_acquire) ? 1 : 0, g_gameplayVisible.load(std::memory_order_acquire) ? 1 : 0,
            MoviePlaying() ? 1 : 0, g_forceHidden.load(std::memory_order_acquire) ? 1 : 0, PanelStateText(code(PanelHud)), PanelStateText(code(PanelHudHd)),
            PanelStateText(code(PanelMovie)), PanelStateText(code(PanelMovieAlt)), PanelStateText(code(PanelLoad)),
            PanelStateText(code(PanelMoviePlayer)), PanelStateText(code(PanelMovieWidget)));
        if (plugin) plugin->WriteConsoleMessage(message, ConsoleMessageKind::Output);
        return ConsoleCommandResult::Handled;
    }
    if (plugin) plugin->WriteConsoleMessage("Usage: wpcompass hide | show | status", ConsoleMessageKind::Output);
    return ConsoleCommandResult::InvalidArguments;
}

void ClearPublished() noexcept {
    AcquireSRWLockExclusive(&g_stateLock);
    g_published = {};
    ReleaseSRWLockExclusive(&g_stateLock);
}

bool Admit(const PluginContext* ctx) noexcept {
    if (!ctx || !ctx->exeBase) return false;
    bool ok = true;
    ok = ctx->CheckExpectedBytes(GetUnitRoomRva, GetUnitRoomExpected.data(), static_cast<uint32_t>(GetUnitRoomExpected.size())) && ok;
    ok = ctx->CheckExpectedBytes(GetServerUnitRva, GetServerUnitExpected.data(), static_cast<uint32_t>(GetServerUnitExpected.size())) && ok;
    ok = ctx->CheckExpectedBytes(GetRoomListRva, GetRoomListExpected.data(), static_cast<uint32_t>(GetRoomListExpected.size())) && ok;
    ok = ctx->CheckExpectedBytes(GetRoomFirstUnitRva, GetRoomFirstUnitExpected.data(), static_cast<uint32_t>(GetRoomFirstUnitExpected.size())) && ok;
    ok = ctx->CheckExpectedBytes(GetNextUnitRva, GetNextUnitExpected.data(), static_cast<uint32_t>(GetNextUnitExpected.size())) && ok;
    ok = ctx->CheckExpectedBytes(UnitTypeRva, UnitTypeExpected.data(), static_cast<uint32_t>(UnitTypeExpected.size())) && ok;
    ok = ctx->CheckExpectedBytes(ClassTailRva, ClassTailExpected.data(), static_cast<uint32_t>(ClassTailExpected.size())) && ok;
    ok = ctx->CheckExpectedBytes(VersionGetterRva, VersionExpected.data(), static_cast<uint32_t>(VersionExpected.size())) && ok;
    ok = ctx->CheckExpectedBytes(ObjectLookupRva, ObjectsExpected.data(), static_cast<uint32_t>(ObjectsExpected.size())) && ok;
    ok = ctx->CheckExpectedBytes(AimStateRva, AimStateExpected.data(), static_cast<uint32_t>(AimStateExpected.size())) && ok;
    ok = ctx->CheckExpectedBytes(ReadAimRva, ReadAimExpected.data(), static_cast<uint32_t>(ReadAimExpected.size())) && ok;
    ok = ctx->CheckExpectedBytes(RendererRva, RendererExpected.data(), static_cast<uint32_t>(RendererExpected.size())) && ok;
    ok = ctx->CheckExpectedBytes(PickWitnessRva, PickWitnessExpected.data(), static_cast<uint32_t>(PickWitnessExpected.size())) && ok;
    return ok;
}

template <class Fn>
Fn At(uintptr_t rva) noexcept {
    return reinterpret_cast<Fn>(g_base + rva);
}

void Resolve() noexcept {
    g_getUnitRoom = At<GetUnitRoomFn>(GetUnitRoomRva);
    g_getServerUnit = At<GetServerUnitFn>(GetServerUnitRva);
    g_getRoomList = At<GetRoomListFn>(GetRoomListRva);
    g_getRoomFirstUnit = At<UnitFn>(GetRoomFirstUnitRva);
    g_getNextUnit = At<UnitFn>(GetNextUnitRva);
    g_unitType = At<UnitTypeFn>(UnitTypeRva);
    g_getClass = At<GetClassFn>(ClassGetterRva);
    g_getVersion = At<GetVersionFn>(VersionGetterRva);
    g_lookupObject = At<ObjectLookupFn>(ObjectLookupRva);
    g_getAimState = At<AimStateFn>(AimStateRva);
    g_readAim = At<ReadAimFn>(ReadAimRva);
    g_getRenderer = At<RendererFn>(RendererRva);
    g_pickWitness = At<PickWitnessFn>(PickWitnessRva);
}

struct ScanResult {
    bool ok{};
    bool hasTarget{};
    bool presetScanOk{};
    float playerX{};
    float playerY{};
    float targetX{};
    float targetY{};
    uint32_t rooms{};
    uint32_t levelRooms{};
    uint32_t presets{};
    uint32_t units{};
    uint32_t objects{};
    uint32_t waypoints{};
    uint64_t epoch{};
};

ScanResult ScanZone(uint32_t playerId, uint64_t epoch) noexcept {
    ScanResult result{};
    result.epoch = epoch;
    __try {
        auto* game = *reinterpret_cast<void**>(g_base + ClientGameGlobalRva);
        if (!game || playerId == UINT32_MAX || !g_getServerUnit || !g_getUnitRoom) return result;
        void* player = g_getServerUnit(game, 0, playerId);
        if (!player || g_unitType(player) != 0) return result;
        void* aimState = g_getAimState();
        if (!aimState) return result;
        float playerPos[2]{};
        float facing[2]{};
        g_readAim(aimState, player, playerPos, facing);
        if (!FinitePoint(playerPos[0], playerPos[1])) return result;
        result.playerX = playerPos[0];
        result.playerY = playerPos[1];
        void* room = g_getUnitRoom(player);
        if (!room) return result;

        LevelScan levelScan{};
        const uint8_t dataFlag = g_getVersion(player);
        const bool levelOk = ScanLevelPresets(room, dataFlag, levelScan);
        result.presetScanOk = levelOk;
        result.levelRooms = levelScan.rooms;
        result.presets = levelScan.presets;

        bool hasWaypoint = false;
        float waypointX{};
        float waypointY{};
        float waypointDistanceSq = FLT_MAX;
        uint32_t waypointCount = 0;
        if (levelOk) {
            waypointCount = levelScan.waypointCount;
            hasWaypoint = NearestPoint(levelScan.waypoints, levelScan.waypointCount, playerPos[0], playerPos[1],
                waypointX, waypointY, waypointDistanceSq);
        }

        if (!hasWaypoint) {
            void** rooms{};
            uint32_t roomCount{};
            g_getRoomList(room, &rooms, &roomCount);
            if (!rooms || !roomCount || roomCount > 4096) return result;
            result.rooms = roomCount;
            float bestWaypointDistanceSq = FLT_MAX;
            float activeWaypointX{};
            float activeWaypointY{};
            bool hasActiveWaypoint = false;
            uint32_t visited = 0;
            for (uint32_t i = 0; i < roomCount; ++i) {
                void* levelRoom = rooms[i];
                if (!levelRoom) continue;
                for (void* unit = g_getRoomFirstUnit(levelRoom); unit; unit = g_getNextUnit(unit)) {
                    if (++visited > 262144) break;
                    if (g_unitType(unit) != 2) continue;
                    ++result.objects;
                    const uint32_t classId = g_getClass(unit, "Waypoint Compass", 0);
                    const uint8_t* record = g_lookupObject(g_getVersion(unit), classId);
                    if (!record || (record[0x127] & 0x40) == 0) continue;
                    auto* path = *reinterpret_cast<uint8_t* const*>(reinterpret_cast<uint8_t*>(unit) + 0x38);
                    if (!path) continue;
                    const float x = static_cast<float>(*reinterpret_cast<const uint32_t*>(path + 0x10));
                    const float y = static_cast<float>(*reinterpret_cast<const uint32_t*>(path + 0x14));
                    if (!FinitePoint(x, y)) continue;
                    OfferActivePoint(playerPos[0], playerPos[1], x, y, bestWaypointDistanceSq, activeWaypointX, activeWaypointY, hasActiveWaypoint);
                }
            }
            result.units = visited;
            if (hasActiveWaypoint) {
                hasWaypoint = true;
                waypointX = activeWaypointX;
                waypointY = activeWaypointY;
                waypointCount = 1;
            }
        }

        if (hasWaypoint) {
            result.hasTarget = true;
            result.targetX = waypointX;
            result.targetY = waypointY;
            result.waypoints = waypointCount ? waypointCount : 1u;
        }
        result.ok = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        result = {};
        result.epoch = epoch;
    }
    return result;
}

void Publish(const TargetState& state) noexcept {
    AcquireSRWLockExclusive(&g_stateLock);
    g_published = state;
    ReleaseSRWLockExclusive(&g_stateLock);
}

void __cdecl GameTick(const PluginContext*, void*) noexcept {
    g_queued.store(false, std::memory_order_release);
    if (!g_ready.load(std::memory_order_acquire) || !g_inSession.load(std::memory_order_acquire)) return;
    const uint32_t playerId = g_playerId.load(std::memory_order_acquire);
    const uint64_t epoch = g_levelEpoch.load(std::memory_order_acquire);
    const ScanResult result = ScanZone(playerId, epoch);
    TargetState state{};
    state.hasTarget = result.hasTarget;
    state.playerX = result.playerX;
    state.playerY = result.playerY;
    state.targetX = result.targetX;
    state.targetY = result.targetY;
    state.tick = GetTickCount64();
    state.epoch = result.epoch;
    Publish(state);
    if constexpr (DiagnosticLogging) {
        const int32_t level = g_levelId.load(std::memory_order_acquire);
        static thread_local uint64_t loggedEpoch = 0;
        static thread_local uint32_t loggedWaypoints = UINT32_MAX;
        if (result.ok && (result.epoch != loggedEpoch || result.waypoints != loggedWaypoints)) {
            loggedEpoch = result.epoch;
            loggedWaypoints = result.waypoints;
            const float dx = result.targetX - result.playerX;
            const float dy = result.targetY - result.playerY;
            char message[512]{};
            std::snprintf(message, sizeof(message),
                "Waypoint Compass: level=%d rooms=%u levelRooms=%u presets=%u presetScan=%u units=%u objects=%u waypoints=%u player=(%.1f,%.1f) target=(%.1f,%.1f) distance=%.1f",
                static_cast<int>(level), result.rooms, result.levelRooms, result.presets, result.presetScanOk ? 1u : 0u,
                result.units, result.objects, result.waypoints, result.playerX, result.playerY, result.targetX, result.targetY,
                result.hasTarget ? std::sqrt(dx * dx + dy * dy) : -1.0f);
            if (g_ctx) g_ctx->LogInfo(message);
        }
    }
}

void __cdecl OnSessionEvent(const PluginContext*, const Lifecycle::GameplayEvent* event, void*) noexcept {
    if (!event || !Lifecycle::HasGameplayEventField(event, Lifecycle::GameplayEventRequiredSize)) return;
    g_queued.store(false, std::memory_order_release);
    switch (event->kind) {
    case Lifecycle::GameplayEventKind::LocalPlayerReady:
        if (event->playerId != UINT32_MAX) g_playerId.store(event->playerId, std::memory_order_release);
        g_levelEpoch.fetch_add(1, std::memory_order_acq_rel);
        ClearPublished();
        g_inSession.store(true, std::memory_order_release);
        g_gameplayVisible.store(false, std::memory_order_release);
        break;
    case Lifecycle::GameplayEventKind::LevelChanged:
        g_levelId.store(event->currentValue, std::memory_order_release);
        g_levelEpoch.fetch_add(1, std::memory_order_acq_rel);
        g_gameplayVisible.store(false, std::memory_order_release);
        ClearPublished();
        break;
    case Lifecycle::GameplayEventKind::GameJoined:
        g_moviePlaying.store(false, std::memory_order_release);
        g_gameplayVisible.store(false, std::memory_order_release);
        ClearPublished();
        break;
    case Lifecycle::GameplayEventKind::GameLeft:
        g_moviePlaying.store(false, std::memory_order_release);
        g_inSession.store(false, std::memory_order_release);
        g_gameplayVisible.store(false, std::memory_order_release);
        g_playerId.store(UINT32_MAX, std::memory_order_release);
        g_levelId.store(-1, std::memory_order_release);
        g_levelEpoch.fetch_add(1, std::memory_order_acq_rel);
        ClearPublished();
        CompassOverlay::SetState(false, false, 0.0f, 0.0f, 0.0f, 0.0f);
        break;
    default:
        break;
    }
}

struct Basis {
    WorldPoint origin{};
    WorldPoint xAxis{};
    WorldPoint yAxis{};
    float step{};
};

bool ProbeBasis(float width, float height, Basis& basis) noexcept {
    basis = {};
    if (width < 640.0f || height < 360.0f || !g_getRenderer || !g_pickWitness) return false;
    const float step = std::min(width, height) * 0.15f;
    const float centerX = width * 0.5f;
    const float centerY = height * 0.5f;
    const float screens[4][2] = {
        {centerX, centerY},
        {centerX + step, centerY},
        {centerX, centerY + step},
        {centerX + step, centerY + step},
    };
    WorldPoint points[4]{};
    __try {
        void* renderer = g_getRenderer();
        if (!renderer) return false;
        for (int i = 0; i < 4; ++i) {
            uint64_t packed{};
            std::memcpy(&packed, screens[i], sizeof(packed));
            if (!g_pickWitness(renderer, &points[i].x, &points[i].y, packed)) return false;
            if (!ValidWorldPoint(points[i])) return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    const float predictedX = points[1].x + points[2].x - points[0].x;
    const float predictedY = points[1].y + points[2].y - points[0].y;
    const float errorX = predictedX - points[3].x;
    const float errorY = predictedY - points[3].y;
    const float worldStepX = points[1].x - points[0].x;
    const float worldStepY = points[1].y - points[0].y;
    const float worldStep2 = worldStepX * worldStepX + worldStepY * worldStepY;
    if (errorX * errorX + errorY * errorY > 0.25f) return false;
    if (worldStep2 < 1.0f || worldStep2 > 2500.0f) return false;
    basis.origin = points[0];
    basis.xAxis = {points[1].x - points[0].x, points[1].y - points[0].y};
    basis.yAxis = {points[2].x - points[0].x, points[2].y - points[0].y};
    basis.step = step;
    return true;
}

bool ProjectOnScreen(const Basis& basis, float worldX, float worldY, float screenWidth, float screenHeight, float& outX, float& outY) noexcept {
    const float determinant = basis.xAxis.x * basis.yAxis.y - basis.xAxis.y * basis.yAxis.x;
    if (!std::isfinite(determinant) || std::fabs(determinant) < 0.01f) return false;
    const float dx = worldX - basis.origin.x;
    const float dy = worldY - basis.origin.y;
    outX = screenWidth * 0.5f + basis.step * (dx * basis.yAxis.y - dy * basis.yAxis.x) / determinant;
    outY = screenHeight * 0.5f + basis.step * (basis.xAxis.x * dy - basis.xAxis.y * dx) / determinant;
    return FinitePoint(outX, outY);
}

void __cdecl Frame(const PluginContext*, const Overlay::Frame* frame, void*) noexcept {
    if (!frame || frame->structSize < Overlay::FrameRequiredSize || !g_overlay) return;
    if (!g_ready.load(std::memory_order_acquire) || !g_inSession.load(std::memory_order_acquire)) return;
    if (!GameplayVisible()) {
        g_frameDirection.valid = false;
        CompassOverlay::SetState(false, false, 0.0f, 0.0f, 0.0f, 0.0f);
        return;
    }
    const uint64_t now = GetTickCount64();
    if (now - g_lastQueueMs.load(std::memory_order_relaxed) >= 40 && !g_queued.exchange(true, std::memory_order_acq_rel)) {
        g_lastQueueMs.store(now, std::memory_order_relaxed);
        if (g_threads->runOnGameThread(g_ctx, GameTick, nullptr) != Threads::Result::Success) {
            g_queued.store(false, std::memory_order_release);
        }
    }
    TargetState state{};
    AcquireSRWLockShared(&g_stateLock);
    state = g_published;
    ReleaseSRWLockShared(&g_stateLock);
    const float width = frame->screenWidth;
    const float height = frame->screenHeight;
    if (!FinitePoint(width, height) || width < 320.0f || height < 240.0f) return;
    const bool fresh = state.hasTarget && state.epoch == g_levelEpoch.load(std::memory_order_acquire) && now - state.tick <= 1000;
    float dirX = 0.0f;
    float dirY = 0.0f;
    bool active = false;
    if (fresh) {
        const bool cached = g_frameDirection.valid && g_frameDirection.tick == state.tick && g_frameDirection.epoch == state.epoch
            && g_frameDirection.width == width && g_frameDirection.height == height;
        if (cached) {
            dirX = g_frameDirection.dirX;
            dirY = g_frameDirection.dirY;
            active = g_frameDirection.active;
        } else {
            Basis basis{};
            float playerScreenX{}, playerScreenY{}, targetScreenX{}, targetScreenY{};
            if (ProbeBasis(width, height, basis) &&
                ProjectOnScreen(basis, state.playerX, state.playerY, width, height, playerScreenX, playerScreenY) &&
                ProjectOnScreen(basis, state.targetX, state.targetY, width, height, targetScreenX, targetScreenY)) {
                dirX = targetScreenX - playerScreenX;
                dirY = targetScreenY - playerScreenY;
            } else {
                const float dx = state.targetX - state.playerX;
                const float dy = state.targetY - state.playerY;
                dirX = dx - dy;
                dirY = (dx + dy) * 0.5f;
            }
            const float length = std::sqrt(dirX * dirX + dirY * dirY);
            if (std::isfinite(length) && length > 0.01f) {
                dirX /= length;
                dirY /= length;
                active = true;
            }
            g_frameDirection = {true, state.tick, state.epoch, width, height, dirX, dirY, active};
        }
    } else {
        g_frameDirection.valid = false;
    }
    CompassOverlay::SetState(true, active, dirX, dirY, width, height);
}

void Stop() noexcept {
    g_ready.store(false, std::memory_order_release);
    g_inSession.store(false, std::memory_order_release);
    g_gameplayVisible.store(false, std::memory_order_release);
    g_forceHidden.store(false, std::memory_order_release);
    g_moviePlaying.store(false, std::memory_order_release);
    g_movieStartedMs.store(0, std::memory_order_relaxed);
    g_panelCodes.store(0, std::memory_order_release);
    CompassOverlay::Stop();
    if (g_ctx && g_overlay && g_frameHandle) {
        (void)g_overlay->unregisterFrameCallback(g_ctx, g_frameHandle);
    }
    g_frameHandle = 0;
    if (g_ctx && g_events && g_uiMessageHandle != SharedEvents::InvalidHandle) {
        (void)g_events->unregisterUiMessageListener(g_ctx, g_uiMessageHandle);
    }
    g_uiMessageHandle = {};
    if (g_ctx && g_lifecycle) {
        for (auto handle : g_lifeHandles) {
            if (handle) (void)g_lifecycle->unregisterGameplayEventListener(g_ctx, handle);
        }
    }
    g_lifeHandles = {};
    ClearPublished();
    g_overlay = nullptr;
    g_threads = nullptr;
    g_lifecycle = nullptr;
    g_events = nullptr;
    g_widgets = nullptr;
    g_base = nullptr;
    g_ctx = nullptr;
}
} // namespace

D2RL_PLUGIN_EXPORT auto D2RLoaderGetPluginInfo() noexcept -> const PluginInfo* {
    static constexpr PluginInfo info{
        .infoSize = PluginInfoSize,
        .abiVersion = D2RL_PLUGIN_ABI_VERSION,
        .id = "compass-hud",
        .name = "Waypoint Compass",
        .version = "0.6.12",
        .author = "adhdandy",
        .description = "Compass pointing to the waypoint in the current zone.",
        .flags = PluginFlags::Client | PluginFlags::NativeHooks,
    };
    return &info;
}

D2RL_PLUGIN_EXPORT auto D2RLoaderLoadPlugin(const PluginContext* context) noexcept -> bool {
    if (!context || !context->GetApi()) return false;
    const bool configEnsured = context->EnsureConfig(DefaultConfig);
    CompassConfig config{};
    const bool configRead = ReadCompassConfig(context, config);
    if (!configRead) {
        context->LogWarn(configEnsured
            ? "Waypoint Compass: invalid compass-hud.toml entry; defaults used for invalid values."
            : "Waypoint Compass: could not read compass-hud.toml; default position used.");
    }
    if (!config.enabled) {
        context->LogInfo("Waypoint Compass 0.6.12 loaded disabled by config.");
        return true;
    }
    g_ctx = context;
    if (!Admit(context)) {
        context->LogWarn("Waypoint Compass: native byte guards do not match this D2R build; plugin remains inert.");
        g_ctx = nullptr;
        return true;
    }
    if (context->QueryService(&g_overlay) != ServiceQueryResult::Success ||
        !HasOverlayServiceField(g_overlay, OverlayServiceRequiredSize) ||
        context->QueryService(&g_threads) != ServiceQueryResult::Success ||
        !HasThreadServiceField(g_threads, ThreadServiceRequiredSize) ||
        context->QueryService(&g_lifecycle) != ServiceQueryResult::Success ||
        !HasLifecycleServiceField(g_lifecycle, LifecycleServiceRequiredSize) ||
        context->QueryService(&g_events) != ServiceQueryResult::Success ||
        !HasSharedEventServiceField(g_events, SharedEventServiceRequiredSize) ||
        !g_events->registerUiMessageListener || !g_events->unregisterUiMessageListener ||
        context->QueryService(&g_widgets) != ServiceQueryResult::Success ||
        !HasWidgetServiceField(g_widgets, WidgetServiceGetWidgetStateFieldEnd) ||
        !g_widgets->findPanel || !g_widgets->findWidget || !g_widgets->getWidgetState) {
        context->LogWarn("Waypoint Compass: required D2RLoader services unavailable; plugin remains inert.");
        Stop();
        return true;
    }
    g_base = reinterpret_cast<uint8_t*>(context->exeBase);
    Resolve();
    (void)context->RegisterConsoleCommand("wpcompass", &OnCompassCommand, "Temporary Waypoint Compass panel gate test.", nullptr);
    const Lifecycle::GameplayEventKind kinds[4] = {
        Lifecycle::GameplayEventKind::GameJoined,
        Lifecycle::GameplayEventKind::LocalPlayerReady,
        Lifecycle::GameplayEventKind::LevelChanged,
        Lifecycle::GameplayEventKind::GameLeft,
    };
    for (size_t i = 0; i < 4; ++i) {
        const Lifecycle::GameplayEventListener listener{sizeof(listener), 0, kinds[i], 0, OnSessionEvent, nullptr};
        if (g_lifecycle->registerGameplayEventListener(context, &listener, &g_lifeHandles[i]) != Lifecycle::Result::Success) {
            context->LogWarn("Waypoint Compass: failed to register session listener; plugin remains inert.");
            Stop();
            return true;
        }
    }
    const SharedEvents::UiMessageListener messageListener{sizeof(messageListener), 0, 0, 0, OnUiMessage, nullptr};
    if (g_events->registerUiMessageListener(context, &messageListener, &g_uiMessageHandle) != SharedEvents::Result::Success ||
        g_uiMessageHandle == SharedEvents::InvalidHandle) {
        context->LogWarn("Waypoint Compass: failed to register UI message listener; plugin remains inert.");
        Stop();
        return true;
    }
    const Overlay::CallbackRegistration callback{sizeof(callback), 0, Overlay::Phase::AfterGameUi, 0, Frame, nullptr};
    if (g_overlay->registerFrameCallback(context, &callback, &g_frameHandle) != Overlay::Result::Success) {
        context->LogWarn("Waypoint Compass: failed to register overlay callback; plugin remains inert.");
        Stop();
        return true;
    }
    HMODULE self{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&D2RLoaderGetPluginInfo), &self) ||
        !CompassOverlay::Start(context, self, config.anchor, config.offsetX, config.offsetY, config.scale)) {
        context->LogWarn("Waypoint Compass: native compass panel unavailable; plugin remains inert.");
        Stop();
        return true;
    }
    g_ready.store(true, std::memory_order_release);
    context->LogInfo("Waypoint Compass 0.6.12 loaded; watching current zone waypoint.");
    return true;
}

D2RL_PLUGIN_EXPORT void D2RLoaderUnloadPlugin() noexcept {
    Stop();
}
