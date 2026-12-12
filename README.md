# Undertale-3DS-CN

[中文](#中文) | [English](#english)

---

<a id="中文"></a>

基于 [Cinnamon](https://github.com/Project-Sunshine-Native/cinnamon-runner) 的《UNDERTALE》3DS 简体中文双屏版构建器（Preprocessor）。

本仓库**不包含任何《UNDERTALE》版权文件**（原版资源、贴图、音乐或原始 `data.win`）。运行构建器时，程序会读取你本地的正版 Steam `data.win`（v1.08）与 `mus/` 音乐目录，完成双屏差分、中文字库与战斗按钮合成、文本注入及资源打包，最终输出可安装的 `.cia` 文件或 Luma3DS LayeredFS 补丁。

### 主要特性

- **双屏适配**：通过二进制差分补丁将 PC v1.08 转换为 3DS 双屏布局。
- **动态字库与贴图合成**：保留原版 `data.win` 中的 ASCII 字形与按钮边框/图标，结合开源的缝合像素字体（Fusion Pixel 12px）在构建时动态生成 6 套字库图集与中文战斗/存档按钮（战斗、行动、物品、仁慈、交谈、存档）。
- **文本汉化与气泡排版修正**：注入全流程简体中文文本，调整了对话框行距与部分小气泡换行，避免文本溢出。
- **独立图形前端**：Windows 端提供原生 Win32 GUI 程序（参考 Undertale PSP 的 Butterscotch Preprocessor 交互方式），无需额外安装 Python 环境；Linux/macOS 可直接使用 Python CLI 脚本或编译 C++ CLI。

### 使用方法（Windows 图形版）

1. 从 Releases 下载打包好的压缩包并解压（或自行按下方说明编译）。
2. 确保 `bin/` 目录下已放入 Windows 版工具：`cinnamon-preprocessor.exe`、`3dstool.exe`、`makerom.exe`、`xdelta3.exe`（以及 `config/` 下的配置文件）。
3. 运行 `Undertale3DS_CN_Preprocessor.exe`。
4. 选择你的 Steam 正版 `UNDERTALE` 安装目录（包含 `data.win` 与 `mus/`），或单独选择 `data.win`。
5. 勾选输出格式（`UNDERTALE_CN.cia` 和/或 Luma3DS LayeredFS），点击 **开始构建 (Process)** 等待完成即可。

> 若仅传入 `data.win` 而未提供同级 `mus/` 目录，生成的游戏将只包含内置音效，没有背景音乐。

### 从源码编译

#### Windows (MinGW-w64)

```bash
cmake -S . -B build -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++
cmake --build build -j
```

编译产物为 `build/Undertale3DS_CN_Preprocessor.exe`（GUI）和 `build/ut3ds_cn_patcher`（如在 Linux 本机编译则生成 CLI 工具）。

仓库附带 GitHub Actions 工作流（`.github/workflows/build.yml`），在 `ubuntu-latest` 上安装 `mingw-w64` 交叉编译并校验产物，可用于确认 Windows 端始终可编译。

#### Python CLI（Linux）

需安装 Python 3、`pillow` 与 `xdelta3`，并将对应平台的 `cinnamon-preprocessor`、`3dstool`、`makerom` 放入 `bin/`：

```bash
python3 scripts/build_cia.py <Steam游戏目录或data.win路径> -o ./output --layeredfs
```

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

本项目在开发与资源构建过程中参考并使用了以下开源项目与社区成果：

- **[Project-Sunshine-Native / cinnamon-runner](https://github.com/Project-Sunshine-Native/cinnamon-runner)** & **[cinnamon-preprocessor](https://github.com/Project-Sunshine-Native/cinnamon-preprocessor)** & **[cinnamon-xdeltas](https://github.com/Project-Sunshine-Native/cinnamon-xdeltas)**：3DS/Wii U 原生 GameMaker 运行时、资源预处理器与双屏补丁基础。
- **[ButterscotchRunner / Butterscotch](https://github.com/ButterscotchRunner/Butterscotch)**：Cinnamon 的上游开源 GameMaker 运行时。
- **[@casrielasriel](https://github.com/casrielasriel)**：双屏差分补丁 `patches/pc_to_3ds_ds.xdelta` 的作者，本项目 3DS 双屏版的基础。
- **Undertale PSP Port (`Butterscotch Preprocessor`)**：GUI 构建器交互流程与“用户自备正版文件进行本地预处理”分发思路的参考。
- **[TakWolf / fusion-pixel-font](https://github.com/TakWolf/fusion-pixel-font)**：12px 像素中文字体（SIL OFL 1.1），及其上游字体项目 Ark Pixel、Cubic 11、Galmuri。
- **[dnasdw / 3dstool](https://github.com/dnasdw/3dstool)**：ExeFS / RomFS / CXI 打包工具。
- **[3DSGuy / Project_CTR (makerom)](https://github.com/3DSGuy/Project_CTR)**：CIA 打包工具。
- **[jmacd / xdelta](https://github.com/jmacd/xdelta-gpl)**：二进制差分补丁工具。
- **[nothings / stb](https://github.com/nothings/stb)**：`stb_image.h` 与 `stb_image_write.h`。
- **百度 Undertale 吧 · 贴吧汉化组（现「好人汉化组」）**：全部简体中文文本与基础中文字库，详见上方[汉化章节](#汉化--chinese-localization)。

---

<a id="english"></a>

A Simplified Chinese + Dual-Screen 3DS preprocessor/builder for *UNDERTALE*, powered by [Cinnamon](https://github.com/Project-Sunshine-Native/cinnamon-runner).

This repository contains **zero copyrighted *UNDERTALE* assets** (no original sprites, audio, or `data.win`). You supply your own legal Steam copy of *UNDERTALE* (v1.08), and the tool patches it locally into a 3DS-ready `.cia` package and/or Luma3DS LayeredFS mod.

### Features

- **Dual-Screen Patch**: Applies an `xdelta3` binary diff to convert Steam v1.08 `data.win` to the 3DS dual-screen layout.
- **Dynamic Font & Button Synthesis**: Preserves original ASCII glyphs and button borders/icons from your own `data.win`, combining them with the open-source Fusion Pixel 12px font at build time to generate 6 CJK font atlases and localized battle/save buttons.
- **Chinese Localization & Bubble Wrap Fixes**: Injects Simplified Chinese strings and adjusts dialogue line spacing and small speech-bubble wrapping.
- **Standalone Windows GUI**: Native Win32 GUI (`Undertale3DS_CN_Preprocessor.exe`) modeled after Undertale PSP's *Butterscotch Preprocessor*—no Python installation required on Windows. A Python CLI script is also included for Linux.

### Usage (Windows GUI)

1. Download a release archive (or compile from source and place `cinnamon-preprocessor.exe`, `3dstool.exe`, `makerom.exe`, and `xdelta3.exe` into `bin/`).
2. Launch `Undertale3DS_CN_Preprocessor.exe`.
3. Select your Steam *UNDERTALE* folder (containing `data.win` and `mus/`) or pick `data.win` directly.
4. Choose your output options (`UNDERTALE_CN.cia` and/or Luma3DS LayeredFS) and click **Start (Process)**.

> Note: If you only provide `data.win` without the `mus/` folder, the output will have sound effects but no background music.

### Building from Source

#### Windows (MinGW-w64)

```bash
cmake -S . -B build -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++
cmake --build build -j
```

A GitHub Actions workflow (`.github/workflows/build.yml`) cross-compiles both targets on `ubuntu-latest` with `mingw-w64` and verifies the produced PE binaries on every push.

#### Python CLI (Linux)

Requires Python 3, `pillow`, `xdelta3`, and Linux binaries of `cinnamon-preprocessor`, `3dstool`, and `makerom` in `bin/`:

```bash
python3 scripts/build_cia.py <path-to-undertale-dir-or-data.win> -o ./output --layeredfs
```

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

- **[Project-Sunshine-Native / cinnamon-runner](https://github.com/Project-Sunshine-Native/cinnamon-runner)**, **[cinnamon-preprocessor](https://github.com/Project-Sunshine-Native/cinnamon-preprocessor)** & **[cinnamon-xdeltas](https://github.com/Project-Sunshine-Native/cinnamon-xdeltas)** — 3DS GameMaker runner, asset preprocessor, and dual-screen patch base.
- **[ButterscotchRunner / Butterscotch](https://github.com/ButterscotchRunner/Butterscotch)** — Upstream open-source GameMaker runner.
- **[@casrielasriel](https://github.com/casrielasriel)** — Author of the dual-screen patch `patches/pc_to_3ds_ds.xdelta`, the basis of this 3DS dual-screen build.
- **Undertale PSP Port (`Butterscotch Preprocessor`)** — UX inspiration for the local user-supplied preprocessing workflow.
- **[TakWolf / fusion-pixel-font](https://github.com/TakWolf/fusion-pixel-font)** — Open-source 12px pixel font (SIL OFL 1.1) and its upstream projects (Ark Pixel, Cubic 11, Galmuri).
- **[dnasdw / 3dstool](https://github.com/dnasdw/3dstool)**, **[3DSGuy / Project_CTR (makerom)](https://github.com/3DSGuy/Project_CTR)**, **[jmacd / xdelta](https://github.com/jmacd/xdelta-gpl)**, **[nothings / stb](https://github.com/nothings/stb)**.
- **百度 Undertale 吧 · 贴吧汉化组 (now 「好人汉化组」)** — All Simplified Chinese text and base Chinese glyphs; see the [Chinese Localization](#chinese-localization) section above.

### Disclaimer

*UNDERTALE* is a trademark of Toby Fox. This project is an independent, non-commercial localization and build tool; you must own a legitimate copy of the game to use it.
