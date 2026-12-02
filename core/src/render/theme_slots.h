// Palette slot indices (Phase 2 design §5). The core never knows RGB; the host resolves slots.
//   0..10  base LAB slots, identical for every archetype (names kept from Phase 1)
//   11..15 reserved base slots
//   16 + 8 * archetype + k  archetype accent blocks (see costumes/archetype.h AccentSlot)
#pragma once

namespace grwave {

enum ThemeSlot {
    kSlotBg = 0,
    kSlotPanel = 1,
    kSlotBezel = 2,
    kSlotInk = 3,
    kSlotInkDim = 4,
    kSlotPrimary = 5,     // data, channel 1
    kSlotSecondary = 6,   // data, channel 2
    kSlotWarn = 7,
    kSlotGlow = 8,
    kSlotGrid = 9,
    kSlotScreen = 10,
    kSlotHud = 11,        // HUD text, >= 4.5:1 on bg
    kSlotHudDim = 12,     // HUD secondary text, >= 4.5:1 on bg
    kSlotFlash = 13,      // surge flash wash
    kSlotField = 14,      // neutral field pattern
    kSlotVoid = 15,       // pure black cut-outs
    kSlotCount = 16,
};

constexpr int kPaletteSlotCount = 16 + 8 * 4;   // base + four accent blocks

}  // namespace grwave
