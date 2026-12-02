// Theme tables. The core emits slot indices only; the host resolves them here.
// Slot order is part of the draw list contract (design.md section 3).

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
});

export const SLOT_COUNT = 11;

export const THEMES = Object.freeze({
  'phosphor-crypt': Object.freeze({
    id: 'phosphor-crypt',
    name: 'Phosphor Crypt',
    // index = slot
    slots: Object.freeze([
      '#070a08', // 0 bg
      '#111813', // 1 panel
      '#1c2720', // 2 bezel
      '#c9f5d6', // 3 ink
      '#4f6e5a', // 4 ink_dim
      '#39ff88', // 5 primary
      '#a8ff3e', // 6 secondary
      '#ff5c39', // 7 warn
      '#b6ffcf', // 8 glow
      '#1f3328', // 9 grid
      '#030604', // 10 screen
    ]),
    glowBlurPx: 6,
  }),
});

export const DEFAULT_THEME_ID = 'phosphor-crypt';

export function getTheme(id = DEFAULT_THEME_ID) {
  return THEMES[id] || THEMES[DEFAULT_THEME_ID];
}

const CSS_NAMES = ['bg', 'panel', 'bezel', 'ink', 'ink-dim', 'primary', 'secondary', 'warn', 'glow', 'grid', 'screen'];

function hexToRgbTriplet(hex) {
  const n = parseInt(hex.slice(1), 16);
  return `${(n >> 16) & 255} ${(n >> 8) & 255} ${n & 255}`;
}

/** Publish the palette as CSS custom properties so the control deck matches the canvas. */
export function applyThemeCss(theme, root = document.documentElement) {
  for (let i = 0; i < CSS_NAMES.length; i++) {
    const c = theme.slots[i];
    root.style.setProperty(`--${CSS_NAMES[i]}`, c);
    root.style.setProperty(`--${CSS_NAMES[i]}-rgb`, hexToRgbTriplet(c));
  }
}
