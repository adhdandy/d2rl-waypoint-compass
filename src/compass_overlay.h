#pragma once
#include <Windows.h>

namespace CompassOverlay {
enum class Anchor { TopLeft, TopRight, BottomLeft, BottomRight };
using CanShowFn = bool (*)() noexcept;
bool Start(HMODULE module, Anchor anchor, int offsetX, int offsetY, CanShowFn canShow) noexcept;
void Stop() noexcept;
void SetState(bool inSession, bool active, float dirX, float dirY, float screenWidth, float screenHeight) noexcept;
}
