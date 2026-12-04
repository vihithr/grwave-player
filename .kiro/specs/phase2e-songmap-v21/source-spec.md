# grwave-player 分阶段高潮识别（SongMap v2.1）改进方案与 Kiro 执行规格

> **适用对象**：`F:\GitProject\grwave-player`（Phase 2d SongMap 离线分析流水线与 Activation v2 运行时）
> **设计目标**：提供一个**最实用、零外部依赖、可直接部署在现有 C++17 / 单线程 WASM 架构中**的升级方案，供 Kiro 直接转化为 Spec / Tasks 并分阶段实现与验证。
> **核心技术路线**：**工程一致性止血（P0） → 感知声学与拍号增强（P1） → 全曲小节级 SSM 重复度（P1） → 连续发射得分 + 显式段长 HSMM/Viterbi 全局解码器（P2）**。

---

## 0. 方案选型理由与架构红线（Kiro 必须遵守）

### 为什么选“经典 MIR 特征增强 + 全曲小节 SSM 重复度 + Segmental HSMM 解码”？
1. **最契合部署约束**：纯 C++17 标准库实现，零深度学习权重与第三方库依赖，不引入 `pthreads` / `SharedArrayBuffer`，适配静态托管与单线程 WASM。
2. **内存与算力预算安全**：通过清理现有死特征腾出空间，新增前缀和与 DP 缓冲仅约 **60–80 KB**，整套 `SongMapWork` 仍控制在 **~3.5 MB** 以内；新增耗时对 5 分钟曲目 **< 10 ms**，完全可切片纳入现有 `SongMapBuilder::step(work_units)`。
3. **零破坏兼容**：**不修改 C ABI v5 签名**（`grwave_songmap_*`）与前端绘制协议，保持现有 7 种 `SectionLabel` 与 4 种 `ActivationState` 不变。
4. **直击全部核心痛点**：
   - 消除 `sections` 与 `regions` 脱节、重叠计费、短曲误杀高潮等代码缺陷；
   - 解决 `u-edm-a`、`danse-macabre-1925` 等高压缩母带响度平坦导致的漏检（引入全曲重复度 + 感知响度）；
   - 根治 `lantern-jig` Opus/MP3 编码差异导致的 11.6s 悬崖跳变（连续打分 + 全局最优序列解码替代 5 条硬阈值路由）；
   - 实现 `BUILD` 与 `CLIMAX` 双向互证（打破单向回溯因果，支持 Fake Drop 与长 Drop 不被 16 小节硬切）。

### Kiro 执行红线（源自 `.kiro/steering/`）
- **编译规范**：C++17，`-Wall -Wextra -Wpedantic`（MSVC `/W4`）零警告，`-fno-exceptions` 友好，无 RTTI。
- **内存规范**：无全局可变状态；所有缓冲在 `SongMapWork::init()` 一次性预分配，**严禁在 `feed()`、`step()` 或帧循环内做堆分配**。
- **分片与确定性**：`step(1)` 与 `step(8)`、任意 `feed()` 分块大小（1 / 777 / 16384）必须产出**逐 bit 一致**的 `SongMap`。
- **可调参数集中管理**：所有新增参数统一加入 `core/src/analysis/params.h` 中的 `SongMapParams`。
- **测试要求**：每一阶段变更必须在 `core/tests/` 增加原生合成信号单测（不依赖 Emscripten），并通过 `songmap_cli` 在 6 首自带音轨上做回归核验。

---

## 1. 现状核心问题总览（问题 → 模块 → 解决阶段）

| 编号 | 问题描述 | 涉及文件 | 解决阶段 |
|---|---|---|---|
| **B1** | `plan_states` 先合并 region 后扩展 `need_bars`，导致区域重叠、`total()` 重复计费、以及 `hold_bars_left` 中途跳变 | `songmap_sections.cpp:538-595` | Phase A (P0) |
| **B2** | 35% ceiling 删除最弱 region 时未同步降级对应 `sections[].label`，导致 UI `bars_to_climax` / `climax_index` 与实际 `POSSESSED` 脱节 | `songmap_sections.cpp:575-654`, `activation.cpp:215-234` | Phase A (P0) |
| **B3** | 短曲目（20–35s）中 `hold_min_bars=8` 超过 35% audible 时长，ceiling 会把唯一高潮整块删光 | `songmap_sections.cpp:546-581` | Phase A (P0) |
| **B4** | `plan_states` 计算 `sm/ss` 未按时长加权且未排除静音段，与 `label_sections` 统计口径不一致 | `songmap_sections.cpp:483-487` | Phase A (P0) |
| **B5** | 低采样率（8 kHz）下 `kh0_ == kh1_` 导致 `high` 恒为 0；长曲 `hop` 翻倍后 `b-2..b+3` 固定帧窗时间翻倍；存在 5 个只写不读死特征 | `songmap_frames.cpp`, `songmap_rhythm.cpp:178`, `songmap_bars.cpp` | Phase A (P0) |
| **B6** | `activation.cpp` 以 `delta > 0.5f` 判 Seek，浏览器切后台/主线程卡顿易误触发 Seek 跳变与错误闪光 | `activation.cpp:115,161` | Phase A (P0) |
| **A1** | `peaks` 仅检三点局部极大值，白噪声/踩镲毛刺峰多于和弦；纯鼓段 Chroma 单独 L2 归一化放大随机噪声污染 SSM | `songmap_frames.cpp:198-216`, `songmap_sections.cpp:85-88` | Phase B (P1) |
| **A2** | `[0.25, 0.5, 0.25]` 线性平滑在分段前执行，Drop 第一小节被前导静音拉低 25%，常推迟高潮入点 | `songmap_bars.cpp:187`, `songmap_sections.cpp:526` | Phase B (P1) |
| **A3** | 硬编码 4/4 拍导致 3/4 拍（如《骷髅之舞》）小节线与乐句对齐持续漂移 | `songmap_rhythm.cpp:211-237` | Phase B (P1) |
| **A4** | 仅算带状 SSM（`\|i-j\|<16`）丢弃全局重复结构，高压缩曲目（`u-edm-a`、`danse-macabre`）响度平坦时漏检高潮 | `songmap_sections.cpp:115-143` | Phase C (P1) |
| **A5** | 5 条硬阈值路由（35+ 参数）导致编解码悬崖跳变（`lantern-jig` 漂移 11.6s）；单向回溯 BUILD 浪费双向因果；16 小节硬切拆散长 Drop | `songmap_sections.cpp:237-431` | Phase D (P2) |

---

## 2. 分阶段详细技术方案

### Phase A（P0）：工程缺陷修复与语义一致化

> **目标**：零算法风险，先修齐所有确定性 Bug，清理死特征腾出内存。

#### A.1 修复 `plan_states()` 区域扩展、合并与短曲上限（`core/src/analysis/songmap_sections.cpp`）
1. **调整顺序**：对每个 `kSecClimax` 算出初始 `[a0, b0)` 后，**立刻**应用最短保持扩展：
   - 定义短曲安全的有效最短保持时间：
     ```cpp
     const double max_single_s = std::max(3.0, p.ceiling * 0.85 * aud);
     const double eff_hold_min_s = std::min(static_cast<double>(p.hold_min_s), max_single_s);
     ```
   - `need_bars(a0)` 满足时长 `>= eff_hold_min_s` 且在曲长充足（`aud >= 45.0`）时满足 `>= p.hold_min_bars`；短曲（`aud < 45.0`）按 `std::min(p.hold_min_bars, std::max(2, (int)std::floor(max_single_s / avg_bar_s)))` 限幅。
2. **先扩展，再合并去重**：
   - 将所有扩展后的 `[ra[r], rb[r])` 按 `ra` 排序后执行合并：只要 `ra[r] <= prev_rb + p.merge_gap_bars`（含重叠与邻接），就合并为同一 region，取 `rb = max(prev_rb, rb[r])`，分数取时长加权或最大值。
   - 保证进入 `total()` 计算前，所有 region **严格互不重叠且间隔 `> merge_gap_bars`**。
3. **Ceiling 裁剪保底与 `sections` 同步**：
   - 当 `total() > cap` 且 `nr == 1` 时，允许将其末尾裁剪至 `cap`（至少保留 2 小节或 3 秒），**不再把唯一的高潮直接删除为 0**。
   - 裁剪完成后，反刷 `Secs& s`（改为非 `const` 引用传入 `plan_states`）：
     - 若某 `s.lab[k] == kSecClimax` 与最终任意 `map.regions[r]` **无交集**，将其降级为 `kSecLift`。
     - 若 `plan_states` 改变了高潮入点 `a0 > s.a[k]`，保留 `sections` 结构但调整 `SongMap::next_climax_bar(bar)`（见 `core/src/analysis/songmap.h`）优先查询 `regions[r].bar0`；同步更新 `activation.cpp` 中 `climax_index` / `climax_count` 统计来源为 `map.n_regions` 与 `map.regions[i].bar0 <= bar`，确保 UI 倒计时、计数与 `POSSESSED` 状态 **100% 对齐**。
4. **统一统计口径**：
   - `plan_states()` 中计算 `MANIFEST` 阈值用的 `sm / ss` 改用 `label_sections()` 同一套 **audible 时长加权**均值与标准差（通过 `LabelOut` 传出 `mu_s, sd_s`，避免重复计算与口径漂移）。

#### A.2 前端边界修复与死特征清理
1. **低采样率高频带保护**（`core/src/analysis/songmap_frames.cpp`）：
   ```cpp
   const double hi_lo_hz = std::min(4000.0, 0.35 * an_rate_);
   const double hi_hi_hz = std::min(10000.0, 0.48 * an_rate_);
   kh0_ = std::max(1, bin_of(hi_lo_hz, an_rate_));
   kh1_ = std::min(ny, std::max(kh0_ + 1, bin_of(hi_hi_hz, an_rate_)));
   ```
2. **长曲 `hop` 翻倍下的时间窗口自适应**（`core/src/analysis/songmap_rhythm.cpp:178`）：
   - 将 `b - 2` .. `b + 3` 替换为基于 `w.fps` 的 `±50 ms` 半宽：
     ```cpp
     const int half_w = std::max(1, static_cast<int>(std::nearbyint(0.05 * w.fps)));
     for (int k = std::max(0, b - half_w); k <= std::min(n - 1, b + half_w); ++k) a += w.fr.lflux[k];
     ```
3. **清理死特征**（`songmap_internal.h`, `songmap.cpp`, `songmap_frames.cpp`, `songmap_bars.cpp`）：
   - 移除 `FrameStore::height`（释放 128 KB）以及 `BarStore::height`, `pc_active`, `entropy`, `flux`（若测试工具无引用）。
4. **运行时 Seek 抗卡顿容错**（`core/src/dynamics/activation.cpp:115`）：
   - 将 `seek` 判定调整为 `const bool seek = !takeover && (delta > 1.0f || delta < -0.1f);`；当 `0.5f < delta <= 1.0f`（主线程偶发卡顿）时正常走 `bar != pm_bar_` 推进状态，不触发错误 `snap` 或误闪光。

---

### Phase B（P1）：感知声学特征去噪、边界保留平滑与 3/4 拍号自适应

> **目标**：显著提升前端特征信噪比，消除宽带噪声伪峰、纯鼓 Chroma 噪声、Drop 第 1 小节平滑稀释与 3/4 拍漂移。

#### B.1 频域简化 K-weighting 感知响度（ITU-R BS.1770 近似）
- **原理**：原始时域 `pow` 对超低频隆隆声过于敏感、对人声与 2–6 kHz 管弦乐渐强不敏感。直接利用已有 STFT 幅度谱乘以 K-weighting 功率频响权重，**零额外 FFT、零时域相位延迟**。
- **实现**（`core/src/analysis/songmap_frames.cpp`）：
  - 在 `FrameStage::init()` 预计算 `std::vector<float> kw_(kBins)`：
    对每个频点 $f_k = k \cdot \text{bin\_hz}$ 计算两级滤波器幅频响应平方：
    1. 高通预滤波（$f_0 \approx 38\text{ Hz}, Q \approx 0.5$）：$|H_{\text{hp}}(f)|^2 = \frac{f^4}{(f^2 - f_0^2)^2 + (f f_0 / Q)^2}$；
    2. 高频搁架增强（模拟人耳头相关效应，约 $1.5\text{ kHz}$ 以上提升 $+4\text{ dB}$）：
       $$|H_{\text{shelf}}(f)|^2 = \frac{1 + (g \cdot f / f_s)^2}{1 + (f / f_s)^2}, \quad f_s = 1681.97\text{ Hz},\; g = 10^{4.0/20.0} \approx 1.5849$$
    3. `kw_[k] = static_cast<float>(hp2 * shelf2)`，并归一化使 $1\text{ kHz}$ 处增益为 1.0。
  - 在 `spectrum_features()` 中计算 `pow_k = sum_{k=kl0_..kh1_} kw_[k] * mag[k]^2`，存入 `fr_->pow_k[f]`（复用清理 `height` 腾出的 128 KB 槽位）。
  - 在 `bar_features_step()` 中：静音判定 `silent[i]` 仍使用未加权时域 `db(pw) < silence_db`；`b.loud[i]` 改用 `db(pw_k)`（感知响度）。

#### B.2 谱平坦度（SFM）与调性门控（`tonality`）
- **实现**（`core/src/analysis/songmap_frames.cpp`）：
  - 在 `kpk0_ .. kpk1_`（100 Hz – 4 kHz）遍历时同步累计：
    - `sum_mag += mag[k]`，`sum_log += std::log(mag[k] + 1e-7f)`；
    - 算术均值 `am = sum_mag / M`，几何均值 `gm = std::exp(sum_log / M)`；
    - `sfm = gm / (am + 1e-7f)`，`tonality = clamp(1.0f - sfm, 0.0f, 1.0f)`；
  - **修复 `peaks`（真正度量谐波/复调密度而非白噪声）**：
    - 仅当局部极大值 `c` 满足 `c > t10` **且突出度** `c > 1.8f * 0.5f * (mag[k-2] + mag[k+2])`（需保证索引安全 `k >= 2 && k + 2 < kBins`）时计数；
    - 最终记录 `fr_->peaks[f] = static_cast<float>(count) * tonality`。
  - **小节级 `bars.tonality[i]` 与 Chroma 门控**（`songmap_bars.cpp`, `songmap_sections.cpp`）：
    - 在 `bar_features_step()` 中计算每小节的能量加权平均 `b.tonality[i]`；
    - 在 `prepare_features()` 中，对归一化后的 12 维 Chroma 乘以门控系数：
      ```cpp
      const double gate = std::min(1.0, std::max(0.15, (b.tonality[i] - 0.15) / 0.35));
      for (int c = 0; c < kChroma; ++c) v[c] = gate * (b.chroma_n[i][c] / nrm);
      ```
    - 效果：纯鼓点 / 噪声 Break 段的随机 Chroma 不再被放大到单位长度污染 SSM。

#### B.3 边界保留平滑（修复 Drop 第 1 小节稀释）
- **修改**（`core/src/analysis/songmap_bars.cpp:186-187`）：
  - 将固定 `[0.25, 0.5, 0.25]` 线性滤波改为**跳变门控双边平滑**：
    ```cpp
    for (int i = 0; i < n; ++i) {
        double w0 = 0.5, sum = 0.5 * b.I[i];
        if (i > 0) {
            const double d = std::fabs(b.I[i] - b.I[i - 1]);
            const double wl = 0.25 * std::exp(-(d * d) / (2.0 * 0.45 * 0.45));
            sum += wl * b.I[i - 1];
            w0 += wl;
        }
        if (i + 1 < n) {
            const double d = std::fabs(b.I[i] - b.I[i + 1]);
            const double wr = 0.25 * std::exp(-(d * d) / (2.0 * 0.45 * 0.45));
            sum += wr * b.I[i + 1];
            w0 += wr;
        }
        b.Is[i] = static_cast<float>(sum / w0);
    }
    ```
  - 当相邻两小节差异小（同一乐段内部）时，退化为接近 `[0.25, 0.5, 0.25]` 的平滑抑噪；当遇到 Drop 阶跃（`d >= 1.0`）时，跨边界权重自动衰减到 `< 0.02`，**完整保留 Drop 第 1 小节的陡峭前沿**！

#### B.4 拍号自适应（3/4 vs 4/4）
- **修改**（`core/src/analysis/songmap_rhythm.cpp:209-250`）：
  - 已知每拍的复合重音分 `w.dp_c[i]`（低频通量 + 和声变化 Z-score）；
  - 分别对 $M \in \{4, 3\}$ 计算各相位均值 $\mu(M, \text{ph})$，记最优相位均值 $\mu_{\max}(M)$ 与其余相位均值 $\mu_{\text{rest}}(M)$，定义拍号显著度：
    $$\Delta(M) = \mu_{\max}(M) - \mu_{\text{rest}}(M)$$
  - 决策规则（保守偏向 4/4 防止误判流行/EDM）：
    ```cpp
    int meter = 4, phase = phase4;
    if (w.conf >= p.lock_conf && delta3 > 1.25 * std::max(delta4, 0.0) && delta3 > 0.35) {
        meter = 3;
        phase = phase3;
    }
    ```
  - 将 `w.beats_per_bar = meter` 存入 `SongMapWork`，后续每 `meter` 拍取一小节，`bar_s = meter * w.lag / fps`。

---

### Phase C（P1）：全曲小节级 SSM 跨段重复度（Recurrence Score）

> **目标**：以不到 **16 KB 内存、~3 ms 耗时**，补齐经典 MIR 副歌检测最核心的“跨段重复结构（Recurrence）”信号，解决高压缩母带无响度差时的漏检。

#### C.1 流式分片计算（无需常驻 $N \times N$ 矩阵）
- 在 `SongMapWork` 新增固定大小数组：`std::vector<double> seg_rep;`（大小 `kSongMapMaxBars`，8 KB），并在 `BarStore` 新增 `float rep[kSongMapMaxBars]` 与 `kZRep` Z-score。
- 在 `finalize_sections()` 中（`prepare_features` 之后、分段之前），新增一个分片阶段 `w.cursor == 25`（或扩展阶段编号 1=nov8, 2=nov4, 3=rep, 4=decode），每次处理 `kRepSlice = 16` 个小节：
  1. 预计算小节特征向量的两组表示：
     - 全特征向量 `V[i]`（19 维：调性门控 Chroma + 7 维 Timbre，已单位化）；
     - 独立单位化 Chroma 向量 `C[i]`（12 维，用于支持转调副歌检测，可选）。
  2. 对当前小节 $i \in [b_0, b_1)$，定义窗口长 $W = 4$ 小节（不足边界则截断），遍历所有非邻近小节 $j$（满足 $|i - j| \ge 8$ 且 $j + W \le N$）：
     - 计算 4 小节对角线路径相似度（Goto 2003 Time-Lag 对角平滑思想）：
       $$P_4(i, j) = \frac{1}{W}\sum_{d=0}^{W-1} \langle \mathbf{v}_{i+d}, \mathbf{v}_{j+d} \rangle$$
     - 若需支持末段升半音/全音转调副歌（可选轻量扩展）：仅对 Chroma 额外检查循环移位 $\delta \in \{+1, +2\}$，取 `max(sim_0, 0.92 * sim_+1, 0.92 * sim_+2)`。
     - 累积软阈值跨段复现分（平滑无跳变）：
       $$\text{rep\_raw}[i] += \text{softplus}\!\left(\frac{P_4(i, j) - \tau_{\text{rep}}}{0.08}\right) \cdot 0.08, \quad \tau_{\text{rep}} = 0.55$$
  3. 归一化：$\text{rep}[i] = \frac{\text{rep\_raw}[i]}{\max(1.0, (N - 16) / 8.0)}$，再取 $\log(1 + 3 \cdot \text{rep}[i])$ 压缩长尾，计算全曲 `bars.rep[i]`（归一化到 `[0, 1]`）及其鲁棒 Z-score `z_rep[i]`（物理下限 `floor_rep = 0.12`）。

#### C.2 复杂度与预算验证
- 对典型 4 分钟曲目（$N = 140$ 小节）：计算量 $140 \times 140 \times 19 \approx 3.7 \times 10^5$ 次乘加，WASM 耗时 **~1.5 ms**（切分成 9 个 quantum，每次 < 0.2 ms）。
- 对极端长曲（$N = 1024$ 小节）：若 $N > 512$，按步长 `stride = 2` 扫描 $j$（隔一小节配对），计算量封顶在 $1024 \times 512 \times 19 \approx 10^7$ 次乘加（~20 ms，分片后单帧无感知）。
- 额外内存：仅 `seg_rep`（8 KB），**零 $O(N^2)$ 内存分配**。

---

### Phase D（P2）：连续发射得分 + Segmental HSMM/Viterbi 全局解码器

> **目标**：彻底替换 `songmap_sections.cpp` 中 5 条硬阈值路由与单向 BUILD 回溯，用单一、平滑、可解释的全局动态规划完成**分段 + 宏观标注 + Build/Climax 双向耦合**。

#### D.1 宏观状态空间与合法段长
定义 4 个宏观音乐状态 $s \in \{0, 1, 2, 3\}$：

| 状态 ID | 名称 | 对应音乐含义 | 合法段长 $L$（小节） | 后处理映射到的 `SectionLabel` |
|---|---|---|---|---|
| `0` | `kStLow` | 安静前奏、尾奏、低频抽离间奏 | `[4, 24]` | 首部→`INTRO`；尾部≤30s→`OUTRO`；中部→`BREAK` |
| `1` | `kStBody` | 常规主歌、平缓过渡、次高段落（基准态） | `[4, 24]` | 高分→`LIFT`；其余→`VERSE` |
| `2` | `kStBuild` | 能量/亮度/滚奏/加速持续爬坡的铺垫段 | `[4, 16]` | `BUILD` |
| `3` | `kStClimax` | 副歌 / Drop / 渐强顶峰 | `[4, 32]` | `CLIMAX`（彻底解除 16 小节硬切限制） |

> 注：首尾边界允许短至 `2` 小节（处理 2 小节短 Intro/Outro）。

#### D.2 $O(1)$ 区间特征查询（前缀和预计算）
在进入 DP 前，对 $i = 0 \dots N-1$ 预计算 8 条前缀和数组（均复用 `SongMapWork` 预分配缓冲，总计 ~64 KB）：
1. `ps_I`, `ps_Is`：原始与边界保留平滑强度；
2. `ps_loud`：感知响度 dB；
3. `ps_lowshare`：`z[kZLowshare]`；
4. `ps_rep`：跨段重复度 `bars.rep[i]` 与 `z_rep[i]`；
5. `ps_r`, `ps_ir`：Build 综合爬坡曲线 $r_i$ 及加权和 $i \cdot r_i$（其中 $r_i = 0.35 I_i + 0.20 z_{\text{cent},i} + 0.20 z_{\text{high},i} + 0.15 z_{\text{ons},i} + 0.10 z_{\text{tension},i} + 0.15 \text{acc}_i$）；
6. `ps_sil`：静音小节计数。

有了 `ps_r` 和 `ps_ir`，任意区间 $[a, b)$（长 $L = b - a$）的均值 $\bar{r}$ 和**最小二乘斜率**可在 **$O(1)$** 内精确算出：
$$\text{slope}(r, a, b) = \frac{12}{L(L^2 - 1)} \left[ \left(\sum_{i=a}^{b-1} i \cdot r_i\right) - \frac{a + b - 1}{2}\left(\sum_{i=a}^{b-1} r_i\right) \right]$$

#### D.3 连续平滑发射得分 $E(a, b, s)$（零硬阈值）
记辅助平滑函数：$\sigma(x) = \frac{1}{1 + e^{-x}}$，$\text{clip}_{01}(x) = \min(1, \max(0, x))$。
先计算全曲 audible 小节的分布特征：中位数 $m_I$、鲁棒尺度 $\sigma_I = \max(1.4826 \cdot \text{MAD}(I), 0.15)$、全曲动态跨度因子 $\alpha_{\text{dyn}} = \sigma\!\left(\frac{\sigma_I - 0.30}{0.08}\right) \in (0, 1)$（高动态曲目接近 1，压缩平直母带接近 0）。

对候选段 $[a, b)$（长 $L = b - a$，时长 $d = t_b - t_a$ 秒，静音占比 $f_{\text{sil}}$），计算标准化的区间均值 $\bar{I} = \text{mean}(I_s, a, b)$、$\bar{I}_{\text{raw}} = \text{mean}(I, a, b)$、相对水平 $z_{\text{bar}} = (\bar{I} - m_I) / \sigma_I$、平均重复度 $\bar{R} = \text{mean}(\text{rep}, a, b)$、低频占比 $\bar{L}_{\text{sh}} = \text{mean}(z_{\text{lowshare}}, a, b)$：

1. **段内均质性奖励**（鼓励切分在同质段落内部）：
   $$H(a, b) = -w_{\text{var}} \cdot \text{Var}(I_s, a, b)$$
   （区间方差同样可通过 `ps_Is2` 前缀和 $O(1)$ 算出）。
2. **`kStBody`（基准参考态）**：
   $$E_{\text{body}}(a, b) = L \cdot \Big( 0.25 - 0.35 \cdot |\bar{I}| - 0.8 \cdot f_{\text{sil}} \Big) + H(a, b)$$
3. **`kStLow`（安静 / Break / Intro / Outro）**：
   $$E_{\text{low}}(a, b) = L \cdot \Big( 0.85 \cdot \sigma\!\left(\frac{-0.35 - \bar{I}}{0.25}\right) + 0.35 \cdot \sigma\!\left(\frac{-0.5 - \bar{L}_{\text{sh}}}{0.30}\right) + 0.6 \cdot f_{\text{sil}} - 0.25 \Big) + H(a, b)$$
4. **`kStBuild`（铺垫爬坡）**：
   - 计算全段斜率 $k_{\text{all}} = \text{slope}(r, a, b)$、前半段斜率 $k_{\text{first}} = \text{slope}(r, a, a + L/2)$（$L \ge 8$ 时要求前半段不为明显下降）、净抬升 $\Delta r = \frac{r_{b-1}+r_{b-2}}{2} - \frac{r_a + r_{a+1}}{2}$；
   - 抽离型 Build 信号（低频抽走且高频/质心/密度上升）：$u_{\text{drop}} = \sigma\!\left(\frac{-0.6 - \bar{L}_{\text{sh}}}{0.30}\right) \cdot \sigma\!\left(\frac{k_{\text{all}} - 0.025}{0.015}\right)$；
   - 常规爬坡信号：$u_{\text{ramp}} = \sigma\!\left(\frac{k_{\text{all}} - 0.038}{0.015}\right) \cdot \sigma\!\left(\frac{\Delta r - 0.35}{0.15}\right) \cdot \sigma\!\left(\frac{k_{\text{first}} - 0.01}{0.02}\right)$；
   - 发射分：
     $$E_{\text{build}}(a, b) = L \cdot \Big( 1.20 \cdot \max(u_{\text{ramp}}, u_{\text{drop}}) - 0.55 - 1.5 \cdot f_{\text{sil}} \Big)$$
5. **`kStClimax`（高潮 / 副歌 / Drop）**：
   - **动态自适应融合得分**（核心改进：动态大的曲子看能量离群度，压缩母带自动提高重复度与感知响度/低频权重）：
     $$q_{\text{energy}} = \sigma\!\left(\frac{z_{\text{bar}} - 0.85}{0.30}\right) \cdot \sigma\!\left(\frac{\bar{I}_{\text{raw}} - 0.25}{0.20}\right)$$
     $$q_{\text{rep}} = \sigma\!\left(\frac{\bar{R} - 0.45}{0.15}\right) \cdot \sigma\!\left(\frac{z_{\text{bar}} - 0.15}{0.30}\right) \cdot \sigma\!\left(\frac{\Delta\text{loud}_{\text{dB}} - 0.6}{0.8}\right)$$
     （其中 $\Delta\text{loud}_{\text{dB}} = \text{mean}(\text{loud}, a, b) - \text{median}(\text{loud})$）；
   - 平直曲抑制（完全无动态且无重复结构变化时压制高潮）：
     $$g_{\text{flat}} = \sigma\!\left(\frac{\max(\sigma_I, 0.5 \cdot \sigma_R) - 0.18}{0.04}\right)$$
   - 综合高潮得分：
     $$q_{\text{climax}} = g_{\text{flat}} \cdot \Big( \alpha_{\text{dyn}} \cdot q_{\text{energy}} + (1 - \alpha_{\text{dyn}}) \cdot \max(q_{\text{energy}}, 0.90 \cdot q_{\text{rep}}) \Big)$$
   - 发射分（含持续时长软门槛 $d \ge 6\text{ s}$ 及负偏置 $-\beta_{\text{climax}}$ 控假阳性）：
     $$E_{\text{climax}}(a, b) = L \cdot \Big( 1.65 \cdot q_{\text{climax}} - 0.72 - 2.0 \cdot f_{\text{sil}} \Big) - 2.0 \cdot \sigma\!\left(\frac{5.5 - d}{0.8}\right) + H(a, b)$$
   - 注意：不再硬性禁止 $a = 0$，而是给 $a = 0$ 施加一个温和先验惩罚（如 $-1.2$），只有真正“开篇即强副歌”的曲目才会克服该惩罚成为首段高潮。

#### D.4 转移矩阵 $T(s' \to s)$ 与边界对齐奖励 $B_{\text{align}}(b)$
1. **状态转移矩阵 $T(s' \to s)$**（编码双向音乐语法）：

| $s' \downarrow \;\backslash\; s \rightarrow$ | `kStLow` | `kStBody` | `kStBuild` | `kStClimax` |
|---|---|---|---|---|
| **START** | `+0.6` | `0.0` | `-0.4` | `-1.2` |
| **`kStLow`** | `-1.0` | `+0.2` | `+0.4` | **`+0.9`** *(Drop after Break)* |
| **`kStBody`** | `+0.1` | `-0.8` | `+0.3` | `+0.2` |
| **`kStBuild`** | `-0.2` *(允许 Fake Drop)* | `-1.6` *(抑制无果 Build)* | `-2.0` *(禁止连续切分)* | **`+1.8`** *(Build → Drop 强互证)* |
| **`kStClimax`** | `+0.4` *(Drop 后回落)* | `+0.3` | `-0.5` | `-2.5` *(已支持32小节，禁止硬切)* |

2. **边界对齐奖励 $B_{\text{align}}(b)$**（用于锚定真实段落切点，无需额外二次吸附）：
   - 结合已有 Foote 新颖度曲线 `nov[b]`（此处改用原始未平滑 `I` 计算 `step[b]`）与乐句网格 `ph`：
     $$B_{\text{align}}(b) = 1.4 \cdot \text{nov}[b] + 0.45 \cdot \mathbb{I}[(b - \text{ph}) \bmod 4 = 0] - 0.35$$
   - 减去常数 `0.35` 作为段落切分复杂度惩罚（BIC/MDL 思想），自动避免过碎切分。

3. **段长先验 $D(s, L)$**：
   - 对 4/8/16/32 的标准乐句倍数给予小幅正奖励（`+0.25`），无需强制 16 小节硬截断。

#### D.5 求解与回溯（单 quantum 内完成）
- DP 递推：
  $$\text{DP}[t][s] = \max_{L \in [L_{\min}(s), L_{\max}(s)]} \Big( E(t-L, t, s) + D(s, L) + B_{\text{align}}(t-L) + \max_{s'} (\text{DP}[t-L][s'] + T(s' \to s)) \Big)$$
- 从 $\arg\max_s \text{DP}[N][s]$ 回溯即得全局最优段落切分 `[(a_k, b_k, s_k)]`。
- **后处理细化标签**：
  - `kStLow`：位于曲首（`k == 0` 或紧邻首段且低于后段）→ `kSecIntro`；位于曲尾（最后 1–2 段、后无 `BUILD/CLIMAX`、且时长 `<= outro_max_s`）→ `kSecOutro`；其余 → `kSecBreak`；
  - `kStBody`：`S_k >= p.manifest_s` → `kSecLift`，其余 → `kSecVerse`；
  - `kStBuild` → `kSecBuild`；
  - `kStClimax` → `kSecClimax`；
  - 随后进入 Phase A 修复后的 `plan_states()` 生成 `bar_state`、`bar_anticip` 和 `regions`（应用 35% 安全上限与降级同步）。

---

## 3. 代码修改清单（文件级映射）

| 文件 | 修改摘要 |
|---|---|
| `core/src/analysis/params.h` | 在 `SongMapParams` 新增可调参数：K-weighting 开关、调性门控阈值、`rep_thr`/`rep_lag_min`、HSMM 转移与偏置权重；保留旧字段或平滑替代 |
| `core/src/analysis/songmap_internal.h` | `FrameStore` 用 `pow_k` / `tonality` 替换 `height`；`BarStore` 移除死特征，新增 `tonality`、`rep`、`kZRep`；`SongMapWork` 新增 `beats_per_bar`、`seg_rep` 及 HSMM 前缀和/DP 预分配缓冲 |
| `core/src/analysis/songmap.cpp` | `SongMapWork::init()` 中预分配新缓冲（确保总内存 ≤ 3.6 MB） |
| `core/src/analysis/songmap_frames.cpp` | 新增频域 `kw_` 表与 `pow_k`；计算 SFM 与 `tonality`；用邻域突出度+调性改进 `peaks`；修复 8 kHz 低采样率 `kh0_/kh1_` 越界 |
| `core/src/analysis/songmap_rhythm.cpp` | `bars_from_beats_step()` 支持 3/4 vs 4/4 自适应；low-band accent 窗口改为按 `w.fps` 计算 ±50ms |
| `core/src/analysis/songmap_bars.cpp` | 用 `pow_k` 算感知响度 `loud`；聚合 `tonality`；将 `Is` 改为跳变门控边界保留平滑 |
| `core/src/analysis/songmap_sections.cpp` | (1) `prepare_features` 加入调性门控；(2) 分片计算全曲小节重复度 `recurrence_slice`；(3) 用 Segmental HSMM/DP 替代 `segment_bars` + 5 路由 `label_sections` + 回溯 BUILD；(4) 修复 `plan_states` 扩展/合并顺序、短曲上限、统计口径与 `sections` 同步降级 |
| `core/src/analysis/songmap.h` | `SongMap::next_climax_bar(bar)` 改为优先查询 `regions[r].bar0`（无 region 时返回 -1） |
| `core/src/dynamics/activation.cpp` | `climax_index` / `climax_count` 与 `regions` 对齐；Seek 阈值抗主线程卡顿调整 |
| `core/tests/test_songmap_sections.cpp` | 补充覆盖所有新特性与回归场景的原生合成测试（详见第 4 节） |

---

## 4. Kiro 分步实施任务与量化验收标准

建议 Kiro 按 **4 个独立可验收的里程碑** 顺序提交，每步确保 `ctest` / 原生单测与 `songmap_cli` 全部通过后再进下一步：

### Milestone 1（Phase A — P0 止血）
- **任务**：完成 A.1 + A.2 全部代码修复。
- **验收测试（新增原生单测）**：
  1. `songmap_short_track_climax_preserved`：26 秒、100 BPM 含明显 Drop 的合成曲目，必须保留 1 个有效 region，且 `share <= 0.35`。
  2. `songmap_regions_sections_sync`：多高潮触发 ceiling 裁剪时，任意 `regions[i].bar1 < regions[i+1].bar0`（无重叠、无紧邻零间距），且 `climax_count == n_regions`，所有 `kSecClimax` 均对应有效 region。
  3. `songmap_low_sr_8khz`：8 kHz 输入不崩溃，`high` 特征非全零。
  4. 现有 `test_songmap*`、`test_activation_v2` 全部绿灯。

### Milestone 2（Phase B — P1 声学与拍号增强）
- **任务**：完成 B.1（频域 K-weighting）+ B.2（SFM 调性门控与 `peaks` 去噪）+ B.3（边界保留平滑）+ B.4（3/4 vs 4/4 自适应）。
- **验收测试（新增原生单测）**：
  1. `songmap_peaks_rejects_white_noise`：白噪声段与 6 声部和弦段对比，和弦段 `peaks` 严格高于白噪声段。
  2. `songmap_waltz_3_4_meter`：120 BPM 3/4 拍（强-弱-弱，每 3 拍换和弦）合成曲目，`beats_per_bar == 3` 且小节边界误差 `< 0.1s`。
  3. `songmap_drop_bar0_not_diluted`：安静 Break 后紧接猛烈 Drop，`Is[drop_bar]` 与 `I[drop_bar]` 差值 `< 0.15`，`regions[0].bar0` 精确命中 Drop 第 1 小节（误差 0 小节）。

### Milestone 3（Phase C — P1 全曲小节 SSM 重复度）
- **任务**：实现分片 `recurrence_slice`（支持 `step(1)` 确定性），计算 `bars.rep` 与 `z_rep`。
- **验收测试（新增原生单测）**：
  1. `songmap_recurrence_compressed_chorus`：构造全曲 RMS 恒定（砖墙压缩、响度差 `< 0.5 dB`），但存在重复 A-B-A-B 结构的合成曲目，B 段 `bars.rep` 显著高于独奏桥段 C。
  2. `songmap_chunk_and_step_invariance`：验证 chunk=1/777/16384 与 `step(1)`/`step(8)` 产出完全一致。

### Milestone 4（Phase D — P2 Segmental HSMM 全局解码器与全量回归）
- **任务**：上线 4 状态 Segmental HSMM 解码器替换旧 5 路由与硬切分段，跑通合成测试与真实音轨回归。
- **验收标准（量化 KPI）**：
  1. **合成信号全通**：
     - 原有 `riser_drop`、`flat_sig`（0 高潮、0 状态跳变）、`two_climaxes`、`one_peak`、`crescendo`、`accelerando` 全部通过；
     - 新增 `long_drop_24_bars`：24 小节完整 Drop 识别为 **1 个连续 `CLIMAX` 段**（不再被 16 小节硬切拆成两段）；
     - 新增 `fake_drop`：明显 Build 后回落为安静 Break，正确标出 `BUILD -> BREAK` 而非误报 `CLIMAX`；
     - 新增 `compressed_edm_drop`：砖墙压缩（主歌与 Drop 同响度）但有 Break/Build + 重复副歌，成功检出 `CLIMAX`。
  2. **编码稳定性（母带一致性）**：
     - 模拟 `lantern-jig` 边界扰动（在原信号叠加 -35 dB 编码量化噪声或 0.98–1.02 增益微调），高潮入点漂移 `<= 1 小节`（彻底消除 11.6s 路由翻车）。
  3. **6 首自带真实音轨 `songmap_cli` 回归**：
     - `mm3-possession-protocol`、`mm3-seance-frequency`、`mm3-lantern-jig`、`pd-chopin-funeral-march`、`pd-hall-mountain-king` 保持或优于原高潮定位精度；
     - `pd-danse-macabre-stokowski-1925`：成功检测出 3/4 拍或合理主旋律高潮（不再因 4/4 硬切和动态压缩漏检）；
     - 全部曲目 `share <= 0.35`，无单帧堆分配，WASM 端单次 `step(6)` 切片主线程耗时 `< 6 ms`，整曲分析 `< 1.5 s`。

---

## 5. 给 Kiro 的启动提示词参考（可直接复制使用）

```text
请阅读桌面文档 C:\Users\vihi\Desktop\grwave-songmap-v2.1-improvement-spec.md，
结合本项目 .kiro/steering/ 下的架构与 C++ Core 规范，为 Phase 2d SongMap v2.1 改进创建新的 spec（如 .kiro/specs/phase2e-songmap-v21/）。
请严格按 Milestone 1 -> 2 -> 3 -> 4 分阶段推进：
1. 先完成 Milestone 1（P0 工程一致性修复）并补齐对应原生单元测试；
2. 每完成一个 Milestone 运行原生测试套件与 songmap_cli 在 6 首自带音轨上输出对比表，确认无回归后再进入下一 Milestone；
3. 严禁修改 C ABI v5 签名，严禁在 feed/step/frame 循环中引入堆分配，保持 chunk-size 与 step-size 逐 bit 确定性。
```
