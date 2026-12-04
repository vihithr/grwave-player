// Palette tables. The core emits slot indices only; the host resolves them here (design §5).
//
//   0-10   base LAB slots, identical for every archetype ("the same stage")
//   11-15  reserved base: hud, hud_dim, flash, field, void
//   16 + 8 * id + k   archetype accent block, k = ACCENT.*
//
// Every slot is resolved on every frame, so two archetypes can share one frame during a
// contest transition and no palette switching is ever needed.

export const SLOT = Object.freeze({
  BG: 0,
  PANEL: 1,
  BEZEL: 2,
  INK: 3,
  INK_DIM: 4,
  PRIMARY: 5,
  SECONDARY: 6,
  WARN: 7,
  GLOW: 8,
  GRID: 9,
  SCREEN: 10,
  HUD: 11,
  HUD_DIM: 12,
  FLASH: 13,
  FIELD: 14,
  VOID: 15,
});

export const ACCENT = Object.freeze({
  ACCENT: 0,
  ACCENT2: 1,
  ACCENT3: 2,
  HOT: 3,
  GLOW: 4,
  FIELD: 5,
  INK: 6,
  SPARE: 7,
});

export const BASE_SLOT_COUNT = 16;
export const ACCENT_SLOT_FIRST = 16;
export const ACCENTS_PER_ARCHETYPE = 8;
export const ARCHETYPE_COUNT = 4;
export const SLOT_COUNT = ACCENT_SLOT_FIRST + ACCENTS_PER_ARCHETYPE * ARCHETYPE_COUNT;

export function accentSlot(archetypeId, k) {
  return ACCENT_SLOT_FIRST + ACCENTS_PER_ARCHETYPE * archetypeId + k;
}

// Base palette "LAB" (visual-design §7). Panel, bezel, secondary and glow are chosen in the
// same cold neutral family.
const BASE = [
  '#050608', // 0  bg
  '#0b0e13', // 1  panel
  '#1a212b', // 2  bezel
  '#dbe4ee', // 3  ink
  '#5b6675', // 4  ink_dim (decoration only; text uses hud_dim)
  '#8fe8ff', // 5  primary / data
  '#5fb4d4', // 6  secondary
  '#ff3b4a', // 7  warn
  '#bff3ff', // 8  glow
  '#141a22', // 9  grid
  '#020304', // 10 screen
  '#c8d4e0', // 11 hud
  '#8d99a8', // 12 hud_dim (>= 4.5:1 on screen and panel)
  '#ffffff', // 13 flash
  '#1c2430', // 14 field (decorative patterns, alpha-capped by the core)
  '#000000', // 15 void
];

// Accent blocks, k = accent, accent2, accent3, hot, glow, field, ink, spare.
const ACCENTS = [
  // C-01 WITCHING HOUR: pumpkin / phosphor / violet
  ['#ff7a1a', '#9dff6a', '#a66bff', '#ffb066', '#ffc890', '#5a2b0c', '#ffe0c8', '#2a1405'],
  // C-02 CALAVERA: marigold / magenta / turquoise
  ['#ffb000', '#ff2d8a', '#19e3d0', '#ffd35c', '#ffe4a0', '#5c4000', '#fff0cc', '#2b1f00'],
  // C-03 TALISMAN: cinnabar / talisman paper / jade
  ['#ff2a1a', '#e8c66a', '#3fd6a0', '#ff7a5c', '#ffa89c', '#5a1510', '#f6e7b8', '#2a0a07'],
  // C-04 HYAKKI: vermilion / hitodama blue / bone white
  ['#ff4a2a', '#7fd8ff', '#f2efe6', '#ff866c', '#bfeaff', '#1d4a60', '#f2efe6', '#0f2430'],
];

/** Archetype metadata for the UI (the core owns the drawn HUD strings). */
export const ARCHETYPES = Object.freeze([
  Object.freeze({
    id: 0,
    code: 'C-01',
    name: 'WITCHING HOUR',
    note: 'Western Halloween: occult symbols and ghost-hunting EMF telemetry.',
  }),
  Object.freeze({
    id: 1,
    code: 'C-02',
    name: 'CALAVERA',
    note: 'Día de los Muertos: a Mexican festival honouring the dead with marigolds and calaveras.',
  }),
  Object.freeze({
    id: 2,
    code: 'C-03',
    name: 'TALISMAN',
    note: 'Chinese folk ghost lore: a jiangshi held still by a talisman strip in an invented stroke grammar.',
  }),
  Object.freeze({
    id: 3,
    code: 'C-04',
    name: 'HYAKKI',
    note: 'Japanese yokai night parade: masks, torii and hitodama folklore imagery.',
  }),
]);

export const STATE_NAMES = Object.freeze(['DORMANT', 'AWAKE', 'MANIFEST', 'POSSESSED']);

function buildSlots() {
  const slots = BASE.slice();
  for (let id = 0; id < ARCHETYPE_COUNT; id++) {
    for (let k = 0; k < ACCENTS_PER_ARCHETYPE; k++) slots.push(ACCENTS[id][k]);
  }
  return Object.freeze(slots);
}

export const PALETTE = Object.freeze({
  id: 'lab',
  name: 'LAB',
  slots: buildSlots(),
  glowBlurPx: 6,
});

export function getPalette() {
  return PALETTE;
}

const BASE_CSS_NAMES = [
  'bg', 'panel', 'bezel', 'ink', 'ink-dim', 'primary', 'secondary', 'warn',
  'glow', 'grid', 'screen', 'hud', 'hud-dim', 'flash', 'field', 'void',
];

function hexToRgbTriplet(hex) {
  const n = parseInt(hex.slice(1), 16);
  return `${(n >> 16) & 255} ${(n >> 8) & 255} ${n & 255}`;
}

/** Publish the base palette as CSS custom properties so the control deck matches the canvas. */
export function applyPaletteCss(palette = PALETTE, root = document.documentElement) {
  const s = root.style;
  for (let i = 0; i < BASE_CSS_NAMES.length; i++) {
    const c = palette.slots[i];
    s.setProperty(`--${BASE_CSS_NAMES[i]}`, c);
    s.setProperty(`--${BASE_CSS_NAMES[i]}-rgb`, hexToRgbTriplet(c));
  }
  applyArchetypeCss(0, palette, root);
}

/** Publish the CURRENT archetype's accents: --accent, --accent2, --accent3 (+ -rgb, --accent-ink). */
export function applyArchetypeCss(id, palette = PALETTE, root = document.documentElement) {
  const s = root.style;
  const a = palette.slots[accentSlot(id, ACCENT.ACCENT)];
  const a2 = palette.slots[accentSlot(id, ACCENT.ACCENT2)];
  const a3 = palette.slots[accentSlot(id, ACCENT.ACCENT3)];
  s.setProperty('--accent', a);
  s.setProperty('--accent-rgb', hexToRgbTriplet(a));
  s.setProperty('--accent2', a2);
  s.setProperty('--accent2-rgb', hexToRgbTriplet(a2));
  s.setProperty('--accent3', a3);
  s.setProperty('--accent3-rgb', hexToRgbTriplet(a3));
  s.setProperty('--accent-ink', palette.slots[accentSlot(id, ACCENT.INK)]);
}
