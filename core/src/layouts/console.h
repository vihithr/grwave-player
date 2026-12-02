// Layout 0 "Console": one haunted hardware face (design §5).
#pragma once

#include "layouts/frame.h"
#include "render/drawlist.h"

namespace grwave {
namespace console {

constexpr float kNarrowWidth = 640.0f;

void build(DrawList& dl, const Frame& f, Rect viewport);

}  // namespace console
}  // namespace grwave
