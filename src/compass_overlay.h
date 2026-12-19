#pragma once
#include <Windows.h>

namespace D2RL { struct PluginContext; }

namespace CompassOverlay {
enum class Anchor { TopLeft, TopRight, BottomLeft, BottomRight };
bool Start(const D2RL::PluginContext* context, HMODULE module, Anchor anchor, int offsetX, int offsetY, double scale) noexcept;
void Stop() noexcept;
void SetState(bool inSession, bool active, float dirX, float dirY, float screenWidth, float screenHeight) noexcept;
}
