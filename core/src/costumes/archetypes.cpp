// Archetype table (Phase 2 design §3). Pure data: shared routines in costumes/forms.cpp draw from it.
#include "costumes/archetype.h"
#include "costumes/glyphs.h"

namespace grwave {

namespace {

const Archetype kArchetypes[kArchetypeCount] = {
    {"C-01", "WITCHING HOUR", "WESTERN OCCULT",
     "Western Halloween: occult symbols and ghost-hunting EMF telemetry.",
     kAccentSlotFirst + kAccentSlotsPerArchetype * 0,
     glyphs::kC01Emblem, glyphs::kC01Cap, glyphs::kC01Corner,
     kBarRibs, kCapGlyph, kDialEye, kRailBones, kScopeSpikes, kFieldAlchemy,
     0.35f, 0.55f, 0.50f,
     {9.3f, 14.8f, 3.4f, 2.6f, 0.0f},    // hexagon sockets
     kAuraEmf},
    {"C-02", "CALAVERA", "MX FESTIVAL",
     "Dia de los Muertos: a Mexican festival honouring the dead with marigolds and calaveras.",
     kAccentSlotFirst + kAccentSlotsPerArchetype * 1,
     glyphs::kC02Emblem, glyphs::kC02Cap, glyphs::kC02Corner,
     kBarPetals, kCapGlyph, kDialPetalEye, kRailPapelPicado, kScopeDotted, kFieldSunburst,
     0.60f, 0.20f, 0.90f,
     {9.0f, 12.0f, 2.6f, 2.6f, 0.0f},    // marigold centres
     kAuraNone},                         // the sunburst field is its radiance
    {"C-03", "TALISMAN", "CN FOLK",
     "Chinese folk ghost lore: a jiangshi held still by a talisman strip in an invented stroke grammar.",
     kAccentSlotFirst + kAccentSlotsPerArchetype * 2,
     glyphs::kC03Emblem, glyphs::kC03Cap, glyphs::kC03Corner,
     kBarStrips, kCapGlyph, kDialCompass, kRailTrigrams, kScopeBrush, kFieldLuopan,
     0.15f, 0.15f, 0.40f,
     {9.0f, 17.0f, 2.8f, 1.0f, -0.5f},   // heavy-lidded eyes beside the strip
     kAuraTrigrams},
    {"C-04", "HYAKKI", "JP YOKAI",
     "Japanese yokai night parade: masks, torii and hitodama folklore imagery.",
     kAccentSlotFirst + kAccentSlotsPerArchetype * 3,
     glyphs::kC04Emblem, glyphs::kC04Cap, glyphs::kC04Corner,
     kBarWisps, kCapGlyph, kDialSlitEye, kRailShide, kScopeWisp, kFieldTorii,
     0.70f, 0.35f, 0.80f,
     {9.0f, 15.0f, 4.2f, 0.9f, 2.0f},    // slanted slit eyes
     kAuraWisps},
};

}  // namespace

const Archetype& archetype(int id) {
    if (id < 0 || id >= kArchetypeCount) id = 0;
    return kArchetypes[id];
}

}  // namespace grwave
