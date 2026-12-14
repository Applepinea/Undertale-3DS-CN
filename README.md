# Undertale-3DS-CN

[中文](#中文) | [English](#english)

---

<a id="中文"></a>

基于 [Cinnamon](https://github.com/Project-Sunshine-Native/cinnamon-runner) 的《UNDERTALE》3DS 简体中文双屏版构建器（Preprocessor）。

本仓库**不包含任何《UNDERTALE》版权文件**（原版资源、贴图、音乐或原始 `data.win`）。运行构建器时，程序会读取你本地的正版 Steam `data.win`（v1.08）与 `mus/` 音乐目录，完成双屏差分、中文字库与战斗按钮合成、文本注入及资源打包，最终输出可安装的 `.cia` 文件或 Luma3DS LayeredFS 补丁。

### 快速开始

> **第一次使用？直接照下面五步做即可。** 只用 Windows 图形版的话，不需要装 Python，也不需要编译。

1. 从 [Releases](https://github.com/Applepinea/Undertale-3DS-CN/releases) 下载 `Undertale3DS_CN_Preprocessor_Win64.zip` 并解压（或自行按下方说明编译）。
2. 压缩包里已自带 `bin/` 工具链（`cinnamon-preprocessor.exe`、`3dstool.exe`、`makerom.exe`、`xdelta3.exe`）与 `config/`，无需额外准备；只有自行编译时才需要把它们放到 exe 同级目录。
3. 运行 `Undertale3DS_CN_Preprocessor.exe`。
4. 选择你的 Steam 正版 `UNDERTALE` 安装目录（包含 `data.win` 与 `mus/`），或单独选择 `data.win`。
5. 勾选输出格式（`UNDERTALE_CN.cia` 和/或 Luma3DS LayeredFS），点击 **开始构建 (Process)** 等待完成即可。

> 若仅传入 `data.win` 而未提供同级 `mus/` 目录，生成的游戏将只包含内置音效，没有背景音乐。

### 运行后没有声音？

3DS 版 cinnamon-runner 引擎在初始化音频时（`n3ds_audioCanAttemptNdspInit()`）会检查 SD 卡根目录下的 `sdmc:/3ds/dspfirm.cdc`。如果模拟器或实机中缺少这个 DSP 固件文件，引擎会直接关闭 NDSP 音频输出，导致全程静音。

**解决方法**：

- **Citra 模拟器**：将从实机导出的 `dspfirm.cdc` 放入模拟器用户目录的 `sdmc/3ds/dspfirm.cdc`，然后重启游戏即可恢复声音。
- **3DS 实机**：在自制系统（如 Luma3DS）下运行一次 `DSP1` 工具，导出 `dspfirm.cdc` 到内存卡的 `/3ds/` 目录即可。

### 主要特性

- **双屏适配**：通过二进制差分补丁将 PC v1.08 转换为 3DS 双屏布局。
- **动态字库与贴图合成**：保留原版 `data.win` 中的 ASCII 字形与按钮边框/图标，结合开源的缝合像素字体（Fusion Pixel 12px）在构建时动态生成 6 套字库图集与中文战斗/存档按钮（战斗、行动、物品、仁慈、交谈、存档）。
- **文本汉化与气泡排版修正**：注入全流程简体中文文本，调整了对话框行距与部分小气泡换行，避免文本溢出。
- **独立图形前端**：Windows 端提供原生 Win32 GUI 程序（参考 Undertale PSP 的 Butterscotch Preprocessor 交互方式），无需额外安装 Python 环境；Linux/macOS 可直接使用 Python CLI 脚本或编译 C++ CLI。

### 从源码编译

#### Windows (MinGW-w64)

```bash
cmake -S . -B build -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++
cmake --build build -j
```

编译产物为 `build/Undertale3DS_CN_Preprocessor.exe`（GUI）和 `build/ut3ds_cn_patcher`（如在 Linux 本机编译则生成 CLI 工具）。

仓库附带 GitHub Actions 工作流（`.github/workflows/build.yml`），在 `ubuntu-latest` 上安装 `mingw-w64` 交叉编译并校验产物，可用于确认 Windows 端始终可编译。

#### Python CLI（Linux / macOS / Windows）

**从 Release 下载的 `undertale_3ds_cn_builder_linux_x86_64.zip` 已自带全部工具**，解压后只需补 Python 依赖：

```bash
sudo apt install xdelta3        # xdelta3 不在发布包内，需系统安装
pip install pillow
python3 build_cia.py /path/to/UNDERTALE -o ./output --layeredfs
```

若从本仓库源码使用，则需自行把对应平台的 `cinnamon-preprocessor`、`3dstool`、`makerom`、`xdelta3` 放入 `bin/`：

```bash
python3 scripts/build_cia.py <Steam游戏目录或data.win路径> -o ./output --layeredfs
```

> **Windows 上也能直接用这个 Python 脚本**：`bin/` 里的 `.exe` 会被自动识别。注意 `mus/` 在 Windows 上若没有符号链接权限，脚本会自动改为复制目录，不会失败。

### 目录结构

```text
Undertale-3DS-CN/
├── src/                  # C++ 核心补丁逻辑、Win32 GUI 与 CLI 源码
├── scripts/              # Python 版命令行构建脚本 (build_cia.py)
├── third_party/stb/      # stb_image / stb_image_write 单头文件库
├── translations/         # 简体中文文本映射 (zh_hans.json)
├── fonts/                # Fusion Pixel 12px BDF 字体、字库字符集与许可证
├── patches/              # PC v1.08 -> 3DS 双屏版 xdelta 差分补丁
├── runtime/              # Cinnamon 3DS 运行时与通用图标/NCCH 头
├── config/               # game_profiles.cfg 与 ignore_3dstool.txt
├── .github/workflows/    # CI（MinGW-w64 交叉编译校验）
└── LICENSE               # GNU AGPL-3.0
```

### 汉化 / Chinese Localization

本项目使用的简体中文文本与基础中文字库，来自 **百度 Undertale 吧 · 贴吧汉化组**（现「好人汉化组」）的汉化成果，以及后续的 PSV / PC 移植版。**衷心感谢以下每一位译者：**

The Simplified Chinese text and base glyphs used by this project come from the **Undertale Tieba Localization Group** (百度 Undertale 吧 · 贴吧汉化组, now known as 「好人汉化组」) and the later PSV / PC ports. **Our sincere thanks to every contributor below:**

#### 贴吧汉化组 · PC 版原创翻译（2016/05/01 首发）

| 分工 | 成员 |
| --- | --- |
| 组长 / 主力程序 | 好人Ⅲ（DEMO）（@此人没有名字） |
| 初翻 | Selina_616earth、丸鸟、Wiike、稀神梅莉、Yig、Chara小三（@凉壳）、米粒（@Emily爱薄荷）、祈雨（@几近冰封_温柔）、洋酒（@来杯红茶吗）、JH |
| 校对 | 凤凰山芭蕉、米粒、丸鸟、稀神梅莉 |
| 润色 | stargazy（@转转神）— 主力、凤凰山芭蕉、好人Ⅲ（DEMO）、reminiscence、Wiike、洋酒 |
| 程序协力 | VShawn、SomVinden |
| 海外协助 | 미리칸 |
| 美工 | Goneking（@wzlsBai）、☆狂乱Z绮罗魂☆、JH |
| 测试 | Ashley、爱吃牛奶的猫、BlackJack、CoCo水君、草薙火铭、郭小胖胖、憨熊、火半们都惊呆了、教授小可爱、☆狂乱Z绮罗魂☆、King、凉壳、MrUrest、Q爪吉蒂、讨厌君、天双、雨矢、小疋猫 |

#### PSV / PC 移植与后续维护

| 分工 | 成员 |
| --- | --- |
| PSV / PC 版移植、简校、测试 | **依旧W如此** |
| 补充文本翻译 | **百影虱子** |
| 测试 & 支持 | **_小狸飞刀_**（AdventCirno） |
| NoNpDrm 版相关 | 凱kane159 |

> 本项目的简体中文文本经比对确认即为该组译名体系（安黛因、帕派瑞斯、艾菲斯、镁塔顿、杉斯、托丽尔等），标志性台词「你充满了决心」亦为该组译法。
>
> **游戏文本与字库版权归 Undertale吧_贴吧汉化组（现「好人汉化组」）与原作者 Toby Fox 所有，本项目不主张任何权利。**

### 许可 / License

本项目自身代码以 **GNU Affero General Public License v3.0（AGPL-3.0）** 发布，全文见 [LICENSE](LICENSE)。之所以选用 AGPL-3.0，是因为本项目派生自同样以 AGPL-3.0 授权的 Cinnamon 3DS 运行时与 Butterscotch 项目。

- **Cinnamon 运行时**（`runtime/`）：来自 [cinnamon-runner](https://github.com/Project-Sunshine-Native/cinnamon-runner)，AGPL-3.0。
- **第三方字体**：Fusion Pixel 12px 及其上游 Ark Pixel、Cubic 11、Galmuri，均为 SIL Open Font License 1.1，许可证原文见 `fonts/LICENSES/`。
- **双屏差分补丁**（`patches/pc_to_3ds_ds.xdelta`）：由 **[@casrielasriel](https://github.com/casrielasriel)** 制作，本仓库仅随本构建器一并分发，不对其重新授权。
- **构建期工具**：`cinnamon-preprocessor`、`3dstool`、`makerom`、`xdelta3` 为上游独立项目，按其各自许可分发，本仓库不重新授权。
- **《UNDERTALE》游戏资源与中文文本/字库**：版权分别归 Toby Fox 与 Undertale吧_贴吧汉化组（现「好人汉化组」）所有，本项目不主张任何权利，也不分发这些内容。

### 参考与致谢

本项目站在不少开源项目与社区成果之上。下面按「用在哪里」分类列出，并说明各自在构建流程中的位置。

#### 3DS 运行时与资源预处理

- **[Project-Sunshine-Native / cinnamon-runner](https://github.com/Project-Sunshine-Native/cinnamon-runner)**（AGPL-3.0）：Cinnamon 3DS 原生 GameMaker 运行时。本仓库 `runtime/code.bin` 即该运行时的可执行体，负责在 3DS 上解释执行经 `cinnamon-preprocessor` 处理过的 GameMaker 数据，并处理双屏输出与按键映射。
- **[cinnamon-preprocessor](https://github.com/Project-Sunshine-Native/cinnamon-preprocessor)**：GameMaker `data.win` 的 3DS 目标预处理器，`bin/` 中的 `cinnamon-preprocessor`（Windows 版 `cinnamon-preprocessor.exe`）即为该工具。构建时由它把打完补丁的 `data.win` 转成 3DS 运行时可读取的 romfs 资源；它对输入文件名有硬性要求，必须叫 `data.win`。
- **[cinnamon-xdeltas](https://github.com/Project-Sunshine-Native/cinnamon-xdeltas)**：Cinnamon 社区维护的差分补丁集合，是双屏适配这条技术路线的公开参考；
  本项目实际分发的 `patches/pc_to_3ds_ds.xdelta` 由 @casrielasriel 制作（见下节），并非直接取自该仓库。
- **[ButterscotchRunner / Butterscotch](https://github.com/ButterscotchRunner/Butterscotch)**（AGPL-3.0）：Cinnamon 的上游开源 GameMaker 运行时，3DS/Wii U 移植的公共基础。上面的 cinnamon-runner 在其之上做了平台适配。

#### 双屏差分补丁

- **[@casrielasriel](https://github.com/casrielasriel)**：双屏差分补丁 `patches/pc_to_3ds_ds.xdelta` 的作者。这个补丁把 PC 版 v1.08 的 `data.win` 改写为 3DS 双屏布局（上下屏分区、对话框与战斗界面重排），是本项目 3DS 双屏版的技术基础；本仓库仅随构建器一并分发，不对其重新授权。

#### 字体

- **[TakWolf / fusion-pixel-font](https://github.com/TakWolf/fusion-pixel-font)**（SIL OFL 1.1）：`fonts/` 下三份 BDF（`zh_hans`、`latin`、`ja`）来自该字体，上游字体 [Ark Pixel](https://github.com/TakWolf/ark-pixel-font)、[Cubic 11](https://github.com/ACh-K/Cubic-11)、[Galmuri](https://github.com/quiple/galmuri) 的 OFL 许可证原文收录在 `fonts/LICENSES/`。
- **`fonts/tieba/` 字库贴图包**：六张预渲染字库图集（`txtr_88_font_1.png` … `txtr_93_font_9.png`）及 `font_metadata.json`（逐字形坐标表）。构建时直接注入这些图集，不再运行时栅格化，以保证与参考版本逐字节一致。字库字形基于上述 SIL OFL 1.1 字体；本仓库仅分发字体字形数据，不含任何游戏美术或音频资产。

#### 打包工具链

- **[dnasdw / 3dstool](https://github.com/dnasdw/3dstool)**：3DS 的 ExeFS / RomFS / CXI 打包工具。构建的最后一步用它依次打包 `exefs.bin`、`romfs.bin`，再合成 CIA 容器内的 `.cxi`；合成 CXI 时必须带 `--not-encrypt`，否则成品无法在实机或 Citra 上运行。
- **[3DSGuy / Project_CTR (makerom)](https://github.com/3DSGuy/Project_CTR)**：CIA 打包工具。本项目用它把 `.cxi` 封成可安装的 `UNDERTALE_CN.cia`，调用时保留 `-ignoresign`（不签名，实机需通过 FBI 等方式安装）。
- **[jmacd / xdelta](https://github.com/jmacd/xdelta-gpl)**：二进制差分工具。构建第一步用 `xdelta3 -d -s <你的 data.win> patches/pc_to_3ds_ds.xdelta` 还原出 3DS 双屏版数据。

#### 其他

- **[nothings / stb](https://github.com/nothings/stb)**（公有领域 / MIT 双许可）：`third_party/stb/` 下的 `stb_image.h` 与 `stb_image_write.h`。`patcher_core.cpp` 用前者从 `data.win` 的 `TXTR` 段解码原版 PNG 贴图——原版字形图集与战斗/存档按钮的边框、图标都在其中（只编入 `STBI_ONLY_PNG`）——用后者把合成好的字库图集重新编码成 PNG 写回 `TXTR`。
- **Undertale PSP Port（`Butterscotch Preprocessor`）**：GUI 构建器的交互流程参考——「让用户自备正版文件、在本机完成预处理、工具本身不分发游戏资源」这一分发思路即由此而来。本项目 Windows 端 `src/win_gui.cpp` 的布局与操作顺序（选目录 → 勾选输出格式 → 开始构建 → 进度条）也参照了它。

#### 汉化

- **百度 Undertale 吧 · 贴吧汉化组（现「好人汉化组」）**：全部简体中文文本与基础中文字库，详见上方[汉化章节](#汉化--chinese-localization)。

---

<a id="english"></a>

A Simplified Chinese + Dual-Screen 3DS preprocessor/builder for *UNDERTALE*, powered by [Cinnamon](https://github.com/Project-Sunshine-Native/cinnamon-runner).

This repository contains **zero copyrighted *UNDERTALE* assets** (no original sprites, audio, or `data.win`). You supply your own legal Steam copy of *UNDERTALE* (v1.08), and the tool patches it locally into a 3DS-ready `.cia` package and/or Luma3DS LayeredFS mod.

### Quick Start

> **First time here? Just follow these five steps.** If you only need the Windows GUI, you do not need Python or a compiler.

1. Download `Undertale3DS_CN_Preprocessor_Win64.zip` from [Releases](https://github.com/Applepinea/Undertale-3DS-CN/releases) and unzip it.
2. The archive already ships the `bin/` toolchain (`cinnamon-preprocessor.exe`, `3dstool.exe`, `makerom.exe`, `xdelta3.exe`) and `config/`, so there is nothing extra to prepare. Only if you compiled from source do you need to place those next to the exe.
3. Launch `Undertale3DS_CN_Preprocessor.exe`.
4. Select your Steam *UNDERTALE* folder (containing `data.win` and `mus/`) or pick `data.win` directly.
5. Choose your output options (`UNDERTALE_CN.cia` and/or Luma3DS LayeredFS) and click **Start (Process)**.

> Note: If you only provide `data.win` without the `mus/` folder, the output will have sound effects but no background music.

### No sound after launching?

When the 3DS cinnamon-runner engine initializes audio (`n3ds_audioCanAttemptNdspInit()`), it checks for `sdmc:/3ds/dspfirm.cdc` on the SD card. If that DSP firmware file is missing — on an emulator or on real hardware — the engine disables NDSP audio output entirely, and the game stays silent.

**How to fix it**:

- **Citra**: copy a `dspfirm.cdc` dumped from real hardware into the emulator's user directory as `sdmc/3ds/dspfirm.cdc`, then restart the game.
- **Real 3DS**: on custom firmware such as Luma3DS, run the `DSP1` tool once to dump `dspfirm.cdc` into the `/3ds/` folder of your SD card.

### Features

- **Dual-Screen Patch**: Applies an `xdelta3` binary diff to convert Steam v1.08 `data.win` to the 3DS dual-screen layout.
- **Dynamic Font & Button Synthesis**: Preserves original ASCII glyphs and button borders/icons from your own `data.win`, combining them with the open-source Fusion Pixel 12px font at build time to generate 6 CJK font atlases and localized battle/save buttons.
- **Chinese Localization & Bubble Wrap Fixes**: Injects Simplified Chinese strings and adjusts dialogue line spacing and small speech-bubble wrapping.
- **Standalone Windows GUI**: Native Win32 GUI (`Undertale3DS_CN_Preprocessor.exe`) modeled after Undertale PSP's *Butterscotch Preprocessor*—no Python installation required on Windows. A Python CLI script is also included for Linux.

### Building from Source

#### Windows (MinGW-w64)

```bash
cmake -S . -B build -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++
cmake --build build -j
```

A GitHub Actions workflow (`.github/workflows/build.yml`) cross-compiles both targets on `ubuntu-latest` with `mingw-w64` and verifies the produced PE binaries on every push.

#### Python CLI (Linux / macOS / Windows)

**The `undertale_3ds_cn_builder_linux_x86_64.zip` release already bundles every tool** — unzip it and install only the Python side:

```bash
sudo apt install xdelta3        # xdelta3 is not bundled; install it system-wide
pip install pillow
python3 build_cia.py /path/to/UNDERTALE -o ./output --layeredfs
```

When working from this repository's source, place `cinnamon-preprocessor`, `3dstool`, `makerom` and `xdelta3` for your platform into `bin/` yourself:

```bash
python3 scripts/build_cia.py <path-to-undertale-dir-or-data.win> -o ./output --layeredfs
```

> **This Python script also runs on Windows**: `.exe` tools in `bin/` are detected automatically. If `mus/` cannot be symlinked (no Developer Mode / admin rights), the script copies the folder instead of failing.

### Chinese Localization

The Simplified Chinese text and base Chinese glyphs used by this project come from the **Undertale Tieba Localization Group** (百度 Undertale 吧 · 贴吧汉化组, now known as 「好人汉化组」) and the later PSV / PC ports. **Our sincere thanks to every contributor below.**

#### Tieba Localization Group — original PC translation (first released 2016/05/01)

| Role | Members |
| --- | --- |
| Lead / main programmer | 好人Ⅲ (DEMO) (@此人没有名字) |
| Initial translation | Selina_616earth, 丸鸟, Wiike, 稀神梅莉, Yig, Chara小三 (@凉壳), 米粒 (@Emily爱薄荷), 祈雨 (@几近冰封_温柔), 洋酒 (@来杯红茶吗), JH |
| Proofreading | 凤凰山芭蕉, 米粒, 丸鸟, 稀神梅莉 |
| Polishing | stargazy (@转转神) — lead, 凤凰山芭蕉, 好人Ⅲ (DEMO), reminiscence, Wiike, 洋酒 |
| Programming assistance | VShawn, SomVinden |
| Overseas assistance | 미리칸 |
| Art | Goneking (@wzlsBai), ☆狂乱Z绮罗魂☆, JH |
| Testing | Ashley, 爱吃牛奶的猫, BlackJack, CoCo水君, 草薙火铭, 郭小胖胖, 憨熊, 火半们都惊呆了, 教授小可爱, ☆狂乱Z绮罗魂☆, King, 凉壳, MrUrest, Q爪吉蒂, 讨厌君, 天双, 雨矢, 小疋猫 |

#### PSV / PC port and follow-up maintenance

| Role | Members |
| --- | --- |
| PSV / PC port, final proofreading, testing | **依旧W如此** |
| Additional translation | **百影虱子** |
| Testing & support | **_小狸飞刀_** (AdventCirno) |
| NoNpDrm build | 凱kane159 |

> A comparison confirms that this project's Simplified Chinese text uses that group's naming convention (安黛因, 帕派瑞斯, 艾菲斯, 镁塔顿, 杉斯, 托丽尔, …), and the signature line 「你充满了决心」 ("*You are filled with DETERMINATION*") is their rendering.
>
> **Copyright in the game text and glyphs belongs to Undertale吧_贴吧汉化组 (now 「好人汉化组」) and to the original author, Toby Fox. This project claims no rights over them.**

### License

The project's own code is released under the **GNU Affero General Public License v3.0 (AGPL-3.0)**; see [LICENSE](LICENSE). AGPL-3.0 is used because this project derives from the Cinnamon 3DS runtime and Butterscotch, both of which are AGPL-3.0.

- **Cinnamon runtime** (`runtime/`): from [cinnamon-runner](https://github.com/Project-Sunshine-Native/cinnamon-runner), AGPL-3.0.
- **Bundled fonts**: Fusion Pixel 12px and its upstreams Ark Pixel, Cubic 11 and Galmuri are SIL Open Font License 1.1; see `fonts/LICENSES/`.
- **Dual-screen patch** (`patches/pc_to_3ds_ds.xdelta`): made by **[@casrielasriel](https://github.com/casrielasriel)**; this repository redistributes it alongside the builder and does not relicense it.
- **Build-time tools**: `cinnamon-preprocessor`, `3dstool`, `makerom` and `xdelta3` are separate upstream projects distributed under their own terms; this repository does not relicense them.
- ***UNDERTALE* game assets and the Chinese text/glyphs**: copyright belongs to Toby Fox and to Undertale吧_贴吧汉化组 (now 「好人汉化组」) respectively. This project claims no rights over them and does not distribute them.

### Credits & Referenced Projects

This project builds on a number of open-source projects and community efforts. They are grouped below by where they are used in the build.

#### 3DS runtime and asset preprocessing

- **[Project-Sunshine-Native / cinnamon-runner](https://github.com/Project-Sunshine-Native/cinnamon-runner)** (AGPL-3.0) — the native GameMaker runtime for 3DS. `runtime/code.bin` is this runtime's executable; it interprets the preprocessed GameMaker data on the 3DS and handles dual-screen output and input mapping.
- **[cinnamon-preprocessor](https://github.com/Project-Sunshine-Native/cinnamon-preprocessor)** — the 3DS-targeted `data.win` preprocessor. The `cinnamon-preprocessor` binaries in `bin/` come from it; the build uses it to convert the patched `data.win` into romfs assets the runtime can read. It requires the input file to be named `data.win`.
- **[cinnamon-xdeltas](https://github.com/Project-Sunshine-Native/cinnamon-xdeltas)** — a community collection of delta patches, and the public reference for the dual-screen approach in general.
  The `patches/pc_to_3ds_ds.xdelta` actually shipped here is by @casrielasriel (see the next section), not taken directly from that repository.
- **[ButterscotchRunner / Butterscotch](https://github.com/ButterscotchRunner/Butterscotch)** (AGPL-3.0) — the upstream open-source GameMaker runtime that cinnamon-runner builds its 3DS/Wii U ports on.

#### Dual-screen patch

- **[@casrielasriel](https://github.com/casrielasriel)** — author of `patches/pc_to_3ds_ds.xdelta`, which rewrites the Steam v1.08 `data.win` into the 3DS dual-screen layout (screen split, dialogue and battle UI reflow). It is the technical basis of this 3DS build; this repository redistributes it alongside the builder and does not relicense it.

#### Fonts

- **[TakWolf / fusion-pixel-font](https://github.com/TakWolf/fusion-pixel-font)** (SIL OFL 1.1) — the three BDF files in `fonts/` (`zh_hans`, `latin`, `ja`) come from it. Upstream fonts: [Ark Pixel](https://github.com/TakWolf/ark-pixel-font), [Cubic 11](https://github.com/ACh-K/Cubic-11), [Galmuri](https://github.com/quiple/galmuri); their OFL texts are bundled in `fonts/LICENSES/`.
- **`fonts/tieba/` atlas pack** — six pre-rendered atlas PNGs (`txtr_88_font_1.png` … `txtr_93_font_9.png`) plus `font_metadata.json` (per-glyph coordinates). The builder injects these directly instead of rasterizing at build time, so the output is byte-for-byte identical to the reference build. The glyphs are based on the SIL OFL 1.1 font above; this repository ships only font data, no game art or audio.

#### Packaging toolchain

- **[dnasdw / 3dstool](https://github.com/dnasdw/3dstool)** — ExeFS / RomFS / CXI packer. The build uses it to pack `exefs.bin` and `romfs.bin`, then to assemble the `.cxi` inside the CIA container; `--not-encrypt` is required or the result will not boot on hardware or Citra.
- **[3DSGuy / Project_CTR (makerom)](https://github.com/3DSGuy/Project_CTR)** — CIA packer. Used to wrap the `.cxi` into the installable `UNDERTALE_CN.cia`; `-ignoresign` is kept (unsigned, install via FBI or similar on hardware).
- **[jmacd / xdelta](https://github.com/jmacd/xdelta-gpl)** — binary diff tool. Step one of the build runs `xdelta3 -d -s <your data.win> patches/pc_to_3ds_ds.xdelta` to produce the 3DS dual-screen data.

#### Other

- **[nothings / stb](https://github.com/nothings/stb)** (public domain / MIT) — `stb_image.h` and `stb_image_write.h` in `third_party/stb/`. `patcher_core.cpp` uses the former to decode the original PNG textures out of the `TXTR` chunk of `data.win` (the original glyph atlases and the battle/save button borders and icons all live there; only `STBI_ONLY_PNG` is compiled in), and the latter to re-encode the synthesized font atlases as PNG back into `TXTR`.
- **Undertale PSP Port (`Butterscotch Preprocessor`)** — reference for the GUI flow: "user supplies their own legal files, preprocessing happens locally, the tool ships no game assets" comes from this project. The Windows UI in `src/win_gui.cpp` (pick folder → tick outputs → Start → progress) follows it too.

#### Localization

- **百度 Undertale 吧 · 贴吧汉化组 (now 「好人汉化组」)** — all Simplified Chinese text and base Chinese glyphs; see the [Chinese Localization](#chinese-localization) section above.

### Disclaimer

*UNDERTALE* is a trademark of Toby Fox. This project is an independent, non-commercial localization and build tool; you must own a legitimate copy of the game to use it.
