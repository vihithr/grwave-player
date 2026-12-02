# GRʷAVE Player — A Haunted Retro Audio Console

> *Grave + Wave.* A local music player dressed as possessed analog hardware.
> Spectrum bars, VU needles and a CRT scope that breathe with your music.

**Kiroween 2026 · Costume Contest** · MIT License · Status: 🚧 Phase 1 in progress

[English](#english) · [中文](#中文)

---

## English

### What it is

GRʷAVE Player turns listening into a live hardware show. Load your own audio files
(or press play on the built-in synthesized demo track) and watch a haunted retro
console react in real time:

- **43-band spectrum** with analog-style attack, release and falling peak caps
- **Left / right level meters** with VU ballistics
- **Live waveform scope** with phosphor afterglow
- Full transport: play, pause, stop, seek, volume, playlist, next / previous

Planned: a **Costume Contest** visual system. The console starts as a cold telemetry
instrument and, driven by the music, transforms through four states
(`DORMANT → AWAKE → MANIFEST → POSSESSED`) into one of four cultural "costumes"
(Western Halloween, Día de los Muertos, Chinese folk ghost lore, Japanese yokai) that take
turns on stage. Later: up to 15 layouts and an English / 中文 UI toggle.

### How it works

```
Web Audio graph ──PCM (L/R)──▶ C++ core (WASM) ──draw list──▶ Canvas painter
                               FFT · levels · dynamics · layout
```

- A **platform-agnostic C++17 core** does all analysis and decides what to draw.
  It never touches audio devices, files or the DOM.
- The core emits a compact, versioned **draw-command list**; each platform host only paints it.
- The browser host compiles the core with **Emscripten** to WebAssembly.
  Single-threaded, no special server headers, so it runs on any static host.
- The same core is meant to power a future native Windows desktop host.

### Run locally

Build instructions land with the first playable build. Requirements will be:
Emscripten SDK, CMake ≥ 3.20, Node.js ≥ 20.

### Repository layout

| Path | Purpose |
|------|---------|
| `core/` | Portable C++ analysis + layout core |
| `web/` | Browser host (Web Audio + Canvas) |
| `platform/` | Emscripten glue, future native hosts |
| `scripts/` | Dev and compliance checks |
| `.kiro/` | Kiro steering, hooks and specs used to build this project |

### Built with Kiro

This project is developed spec-first with [Kiro](https://kiro.dev).
`.kiro/steering/` holds the product, architecture, visual and compliance rules;
`.kiro/hooks/` holds small guard hooks (keep `.kiro/` tracked, keep the core portable).

### Provenance

GRʷAVE Player is a **new, clean-room project** written during the Kiroween 2026
submission period (2026-10-30 to 2026-12-04).

The high-level architecture idea (portable C++ audio-analysis core, abstract draw
commands, Emscripten build for the browser) was inspired by the author's earlier
personal Win32 player experiment,
[hellsinker-sound-memoirs](https://github.com/vihithr/hellsinker-sound-memoirs).
**No code, file formats, names, audio or visual assets from that project are used here.**
GRʷAVE Player has its own design, its own code and its own original visual identity.

### Assets and licensing

- Code: [MIT](LICENSE).
- The demo track is synthesized in code. No third-party music is included.
- Every non-code asset is listed in [ASSETS.md](ASSETS.md) with its license.

---

## 中文

### 这是什么

GRʷAVE Player（Grave + Wave）是一款"幽灵附身的复古模拟音频设备"风格的本地音乐播放器。
导入本地音频，或直接播放内置的程序合成示例音轨，即可看到：

- **43 段频谱**，带模拟设备风格的起落与峰值回落
- **左右声道独立电平表**（VU 表动态）
- **实时波形示波器**，带荧光余辉

规划中：**变装大赛视觉系统**。控制台平时是一台冷静的遥测仪器，随音乐经过四个状态
（`DORMANT → AWAKE → MANIFEST → POSSESSED`）变装成四种文化"参赛者"之一
（西方万圣节、墨西哥亡灵节、中国民俗志怪、日本百鬼夜行），并轮番登台。之后再做最多 15 种布局和中英文界面切换。

### 架构简述

平台无关的 C++17 核心负责频谱、电平、动态与布局计算，输出带版本号的绘制指令列表；
浏览器端通过 Emscripten 编译为 WASM，只负责播放音频和绘制。单线程、无需特殊服务端响应头，可直接静态托管。
同一核心未来可接入原生 Windows 桌面端。

### 项目溯源

本项目是在 Kiroween 2026 提交期内全新编写的 Clean-Room 项目。
架构思路受作者此前个人 Win32 播放器实验启发（链接见上方英文 Provenance 一节），
**未使用该项目的任何代码、文件格式、名称、音频或视觉素材。**

### 许可

代码采用 MIT 协议。示例音轨由代码合成，不含任何第三方音乐。
