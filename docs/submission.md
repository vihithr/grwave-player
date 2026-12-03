# GRʷAVE Player: Devpost submission text

Category: **Costume Contest**. Bonus: **Bonus Blog Prize** ([blog post](<BLOG_URL>)).

Links: [Live demo](https://vihithr.github.io/grwave-player/) · [Demo video](<YOUTUBE_URL>) · [GitHub](https://github.com/vihithr/grwave-player)

English first. A Chinese translation follows.

---

## English

### Tagline

A music player that gets possessed by the music.

### Inspiration

Most "spooky" interfaces are a skin: a dark theme, a pumpkin, a ghost font. We wanted the
costume to be earned. GRʷAVE starts as a cold lab instrument, a paranormal telemetry console,
and only puts on its costume when the music pushes it there. The Costume Contest name gave us
the design: the **costume** is a transformation, the **party** is a gathering of traditions that
deal with the dead, and the **contest** is those traditions taking turns on the same stage.

### What it does

GRʷAVE Player is a working local music player in the browser: a playlist, your own files by
picker or drag and drop, seek, volume, full keyboard control, a track list and a whole-track
overview drawn on the canvas, and measured tempo, bar position and loudness.

Its face is a precision instrument: L/R channel wings, a 43-band spectrum with a frequency axis,
correlation and pan readouts, and a central stage window. What it shows depends on the music.

- **Four activation states.** `DORMANT` is a clean instrument. `AWAKE` lets faint marks creep into
  the corners. `MANIFEST` swaps the structure: bars become ribs, petals, talisman strips or wisps,
  the dial becomes an eye or a compass. `POSSESSED` is the climax: the costume takes over the whole
  face and holds through the song's loudest section, then lets go. Each song gets its own
  thresholds from its own loudness, so every song with real dynamics goes through a full cycle.
  States use hysteresis and minimum dwell, so they never flicker.
- **Four cultural costumes**, one tradition each, every symbol drawn by code:
  C-01 Witching Hour (Western Halloween and EMF ghost hunting), C-02 Calavera (Día de los Muertos,
  joyful, never gory), C-03 Talisman (Chinese folk ghost lore, an invented stroke grammar with no
  real characters), C-04 Hyakki (the Japanese yokai night parade). Contest Mode rotates them and
  lands each switch near a phrase boundary.
- **Ten scenes** in the stage window. Each turns one music feature the face does not show into a
  physical object: a séance circle of 43 candles that ducks and flares on the downbeat, a radar that
  turns once per bar, a polygraph that stamps sudden spectral change, a spirit-voice tape recorder,
  a gate where the left and right channels merge as the mix turns mono.
- **Data never lies.** A costume changes the shape of a bar, never its height. The data layer keeps
  full contrast in every state, and the flash budget follows WCAG 2.3.1. Reduced motion caps the
  state at `MANIFEST`.

### How we built it

A C++17 core does all analysis and layout and compiles to WebAssembly with Emscripten. Each frame
the web host copies the audio it is playing into the core's buffers. The core runs its own FFT,
dynamics, tempo tracking, activation and scene layout, and returns a flat draw list. A small
Canvas 2D painter draws it. The analysers tap the same Web Audio graph the listener hears, so sync
comes for free. There are no threads and no special server headers, so it runs from any static
host. The core never touches the DOM, files or a clock, so all of it is tested natively.

The demo video is rendered offline, frame by frame, from the same WebAssembly core, with the
music laid under it, so picture and sound are exact.

### How Kiro was used

The whole project was built in **Kiro Crew**, after starting in Kiro IDE. Crew was the better fit:
one lead agent planned, wrote contracts and accepted work, while background sub-agents built in
parallel. About forty sub-agent runs happened over the project, up to five at a time.

- **Steering** (`.kiro/steering/`): five files. `product.md`, `architecture.md` and
  `compliance.md` are always included; `cpp-core.md` and `visual-design.md` load only when matching
  files are touched, which keeps long design text out of audio work. Each owner pivot (soft console
  to hard telemetry, page to single stage, show to player-first) was written into steering with its
  reason.
- **Specs** (`.kiro/specs/`): one folder per phase, each with requirements, a design that doubles as
  the contract between parallel streams, and tasks with an owner, a model and owned paths. One
  design doc, `prior-study.md`, is a source study of the author's own earlier MIT player, with a
  reuse table that feeds the README Provenance section.
- **Hooks** (`.kiro/hooks/`): `core-boundary-check` runs when a core file changes and flags
  platform headers inside the core and a draw-list change without a version bump.
  `guard-kiro-tracked` runs when an ignore file changes and stops `.kiro/` from being ignored. Both
  call the same script CI runs before deploy.
- **Custom routing of sub-agents by model**: Opus for aesthetics and hard logic, Sonnet for
  engineering with a test oracle, Haiku for environment and lookups. Failed sub-agents were resumed
  with their context or, for very long contexts, split into small fresh tasks.
- **Memory**: Crew's memory kept durable rules across context compaction, such as the model split
  and shell conventions on Windows, and recorded the author's licence decisions so they were not
  asked again.
- **MCP**: Crew's own MCP tools drove the sub-agent fleet, memory, file delivery and the review of
  artifacts.
- **Testing**: we did not use property-based testing. Every DSP change got a native unit test with
  a synthetic signal (a sine at a known frequency, silence decaying in a known time, kicks at a
  known tempo). An independent QA agent then reviewed the running build and found bugs the unit
  tests had missed.

A full write-up is in [`docs/kiro-usage.md`](https://github.com/vihithr/grwave-player/blob/main/docs/kiro-usage.md).

### Challenges

- **Making it feel like a player, not a show.** An early version was an impressive animation that
  happened to play music. We rebuilt the face so the track list, time, overview, spectrum and wings
  stay on screen in every state, and so every moving part answers a measured feature: the beat, the
  bar, a phrase lifting, a sound decaying, left against right.
- **States that feel right on every song.** Fixed thresholds left a quiet classical piece stuck half
  awake and a brick-walled EDM track stuck at one level. Per-song thresholds from the track's own
  loudness, plus a drop detector for flat masters, fixed both.
- **Beat timing.** The kick had to show on the frame it is heard. The response now reaches half
  height about 9 ms after the kick on average.
- **Cultural respect.** Each costume stays within one tradition. Día de los Muertos is a celebration,
  so its climax is a petal burst. The talisman uses an invented stroke grammar, not real text.

### Accomplishments

- One C++ core behind a C ABI, 119 native tests, about 0.16 ms of core time and 2.3 ms of paint per
  frame at 1920×1080.
- Four costumes × four states × ten scenes on one chassis, all data-driven, with no per-costume copy
  of the spectrum or meter code.
- A demo rendered frame by frame from the real core.

### What we learned

Agents can carry a long, multi-hour build if the contracts and red lines live in files, not in
anyone's head. They cannot judge feel. Two of the biggest changes came from a human saying "this
doesn't feel like a music player", and no agent in the project could listen to the audio, so every
musical join still needed a human ear.

### What's next

A native Windows host on the same core, more layouts, a zh-CN interface, and gapless playback.

### Built with

C++17, Emscripten / WebAssembly, CMake, Ninja, JavaScript, Web Audio API, Canvas 2D, Node.js,
ffmpeg, GitHub Pages, Kiro Crew (Claude Opus 5.5, Sonnet 5.5, Haiku 5.5).

### Disclosures

- Some modules (envelopes, wing geometry, starting points for four scenes) are adapted from the
  author's own earlier MIT-licensed player, disclosed in the README Provenance section. Nothing from
  the game that project paid homage to is included.
- *Possession Protocol*, *Séance Frequency* and *Lantern Jig* are **AI-generated with MiniMax Music
  3**, used under the MiniMax-Music3 Community License and labelled `[AI]` in the player. The
  classical recordings are public domain or CC0. Sources are in `ASSETS.md`.

---

## 中文译文

### 一句话

一台会被音乐附身的播放器。

### 灵感

大多数"万圣节风"界面只是一层皮：暗色主题、一个南瓜、一款鬼字体。我们希望这身变装是"挣来的"。GRʷAVE 一开始是一台冷静的实验室仪器，一台探灵遥测仪，只有音乐把它推到那一步，它才穿上变装。"变装大赛"这个名字本身给了我们设计：**变装**是一次形变，**聚会**是各种与亡者相关的传统聚在一起，**大赛**是这些传统在同一个舞台上轮番登场。

### 它做什么

GRʷAVE Player 是一个能真正使用的浏览器本地音乐播放器：播放列表、选择或拖入自己的文件、跳转、音量、完整的键盘操作，画布上有曲目列表和整首波形，还有实测的速度、小节位置和响度。

它的面板是一台精密仪器：左右声道翼、带频率刻度的 43 段频谱、相关度和声像读数，以及中央的演出窗。它显示什么，由音乐决定。

- **四个激活状态。** `DORMANT` 是一台干净的仪器。`AWAKE` 让细小的刻痕爬进角落。`MANIFEST` 替换结构：频谱柱变成肋骨、花瓣、符纸或鬼火，电平表变成眼睛或罗盘。`POSSESSED` 是高潮：变装接管整块面板，撑满这首歌最响的段落，然后放手。每首歌按自己的响度定阈值，所以每首有起伏的歌都会走完一轮完整的生命周期。状态切换带回差和最短停留时间，不会闪烁。
- **四种文化变装**，每种只属于一个传统，所有符号都由代码绘制：C-01 巫时（西方万圣节与 EMF 探灵）、C-02 卡拉维拉（墨西哥亡灵节，欢乐而不血腥）、C-03 符箓（中式民俗志怪，自创笔画，不写真字）、C-04 百鬼（日本百鬼夜行）。大赛模式让它们轮流登场，每次切换都尽量落在乐句边界上。
- **十个画面**在演出窗里。每个都把一项面板上没有的音乐特征变成一个实物：43 根蜡烛围成的通灵圈，随强拍压下又窜起；每小节转一圈的雷达；给频谱突变盖章的测谎仪；一台灵异录音机；一道门，左右声道在混音变成单声道时合成一股。
- **数据不说谎。** 变装只改频谱柱的形状，从不改高度。数据层在任何状态下都保持完整对比度，闪烁频率遵守 WCAG 2.3.1。开启"减少动效"时，最高只到 `MANIFEST`。

### 怎么做的

C++17 核心负责全部分析和布局，用 Emscripten 编译成 WebAssembly。每一帧，网页宿主把正在播放的音频拷进核心的缓冲区；核心自己做 FFT、动态包络、节拍跟踪、激活度和画面布局，返回一份扁平的绘制列表，由一个小小的 Canvas 2D 绘制器画出来。分析器接在听众听到的同一条 Web Audio 链路上，所以同步是天然的。不用多线程，也不需要特殊的服务器响应头，任何静态托管都能运行。核心不碰 DOM、文件和时钟，所以全部可以在本机测试。

演示视频由同一个 WebAssembly 核心逐帧离线渲染，再叠上音乐，声画严格对齐。

### 如何使用 Kiro

整个项目在 **Kiro Crew** 里完成，起步时用过 Kiro IDE。Crew 更合适：一个主 Agent 负责规划、写契约和验收，后台子 Agent 并行开发。项目前后约四十次子 Agent 运行，最多五个同时进行。

- **Steering**（`.kiro/steering/`）：五份文件。`product.md`、`architecture.md`、`compliance.md` 总是加载；`cpp-core.md` 和 `visual-design.md` 只在改到对应文件时加载，避免长篇设计文字干扰音频开发。作者的每次转向（柔和面板到硬核遥测、网页到单一舞台、演出到播放器优先）都连同理由写进了 steering。
- **Spec**（`.kiro/specs/`）：每个阶段一个目录，包含需求、兼作并行契约的设计，以及写明负责人、模型和负责路径的任务。其中 `prior-study.md` 是对作者早先 MIT 播放器的源码研究，附带复用表，README 的 Provenance 一节就来自它。
- **Hook**（`.kiro/hooks/`）：`core-boundary-check` 在核心文件改动时运行，检查核心里有没有平台头文件、绘制指令改了有没有升版本号。`guard-kiro-tracked` 在 ignore 文件改动时运行，防止 `.kiro/` 被忽略。两者都调用 CI 部署前跑的同一个脚本。
- **按模型路由子 Agent**：Opus 负责审美和困难逻辑，Sonnet 负责有测试标准的工程，Haiku 负责环境和检索。失败的子 Agent 会带着上下文续跑；上下文特别长的，拆成几个新的小任务。
- **记忆**：Crew 的记忆在上下文压缩后仍保留了持久规则，比如模型分工、Windows 上的命令约定，也记下了作者的授权决定，不再重复询问。
- **MCP**：Crew 自带的 MCP 工具驱动了子 Agent 调度、记忆、文件交付和产物审阅。
- **测试**：没有使用基于属性的测试。每一次 DSP 改动都配一个用合成信号的原生单元测试（已知频率的正弦波、按已知时间衰减的静音、已知速度的鼓点）。之后由一个独立的 QA Agent 检查运行中的版本，找出了单元测试漏掉的问题。

完整说明见 [`docs/kiro-usage.md`](https://github.com/vihithr/grwave-player/blob/main/docs/kiro-usage.md)。

### 遇到的挑战

- **让它像播放器，而不是演出。** 早期版本是一段很好看的动画，只是碰巧在放音乐。我们重做了面板：曲目列表、时间、整首波形、频谱和声道翼在任何状态下都在屏幕上，每个会动的部分都回应一项实测特征：重拍、小节、乐句的抬升、声音的消散、左右声道的差别。
- **每首歌的状态都要对。** 固定阈值让一首安静的古典曲一直半醒不醒，让一首压得很死的 EDM 停在一个档位上。按每首歌自己的响度定阈值，再加一个针对平坦母带的 drop 检测，两个问题都解决了。
- **节拍时间。** 鼓点必须在听到它的那一帧出现。现在画面响应平均在鼓点后约 9 ms 达到一半。
- **文化尊重。** 每种变装只属于一个传统。亡灵节是庆祝，所以它的高潮是一阵花瓣；符箓用自创笔画，不写真字。

### 做到了什么

- 一个通过 C ABI 暴露的 C++ 核心，119 个原生测试，1920×1080 下每帧核心约 0.16 ms、绘制约 2.3 ms。
- 四种变装 × 四个状态 × 十个画面跑在同一个底座上，全部由数据驱动，没有为每种变装复制一份频谱或电平代码。
- 一段由真实核心逐帧渲染的演示视频。

### 学到了什么

只要契约和红线写在文件里，而不是记在谁的脑子里，Agent 就能扛起一次长达数小时的开发。但它判断不了"感觉"。最大的两次转向，都来自一个人说"这不像音乐播放器"；项目里也没有任何 Agent 能听音频，所以每一个音乐接缝仍然需要人的耳朵。

### 下一步

在同一个核心上做 Windows 原生版本，增加布局，加入中文界面，支持无缝播放。

### 使用的技术

C++17、Emscripten / WebAssembly、CMake、Ninja、JavaScript、Web Audio API、Canvas 2D、Node.js、ffmpeg、GitHub Pages、Kiro Crew（Claude Opus 5.5、Sonnet 5.5、Haiku 5.5）。

### 声明

- 部分模块（包络、声道翼几何、四个画面的起点）改编自作者自己早先的 MIT 许可播放器，已在 README 的 Provenance 一节披露。旧项目所致敬的那款游戏的任何内容都没有带进来。
- *Possession Protocol*、*Séance Frequency*、*Lantern Jig* 由 **AI 生成（MiniMax Music 3）**，按 MiniMax-Music3 社区许可协议使用，在播放器里标有 `[AI]`。古典曲是公版或 CC0 录音。来源见 `ASSETS.md`。
