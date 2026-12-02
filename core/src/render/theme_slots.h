// Theme slot indices (design §3). The core never knows RGB; the host resolves slots.
#pragma once

namespace grwave {

enum ThemeSlot {
    kSlotBg = 0,
    kSlotPanel = 1,
    kSlotBezel = 2,
    kSlotInk = 3,
    kSlotInkDim = 4,
    kSlotPrimary = 5,
    kSlotSecondary = 6,
    kSlotWarn = 7,
    kSlotGlow = 8,
    kSlotGrid = 9,
    kSlotScreen = 10,
    kSlotCount = 11,
};

}  // namespace grwave
