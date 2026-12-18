# Undertale-3DS-CN

[中文](#中文) | [English](#english)

---

<a id="中文"></a>

基于 [Cinnamon](https://github.com/Project-Sunshine-Native/cinnamon-runner) 的《UNDERTALE》3DS 简体中文双屏版构建器（Preprocessor）。

当前版本：**v1.0.4**（[更新日志](#更新日志)）

本仓库**不包含任何《UNDERTALE》版权文件**（原版资源、贴图、音乐或原始 `data.win`）。运行构建器时，程序会读取你本地的正版 Steam `data.win`（v1.08）与背景音乐文件（根目录 `.ogg` 或 `mus/` 目录），完成双屏差分、中文字库与战斗按钮合成、文本注入及资源打包，最终输出可安装的 `.cia` 文件或 Luma3DS LayeredFS 补丁。

### 主要特性

- **双屏适配**：通过二进制差分补丁将 PC v1.08 转换为 3DS 双屏布局。
- **动态字库与贴图合成**：保留原版 `data.win` 中的 ASCII 字形与按钮边框/图标，结合开源的缝合像素字体（Fusion Pixel 12px / 10px）在构建时动态生成 7 套字库图集与中文战斗/存档按钮（战斗、行动、物品、仁慈、交谈、存档）。
- **文本汉化与气泡排版修正**：注入全流程简体中文文本，调整了对话框行距与部分小气泡换行，避免文本溢出。
- **独立图形前端**：Windows 端提供原生 Win32 GUI 程序（参考 Undertale PSP 的 Butterscotch Preprocessor 交互方式），无需额外安装 Python 环境；Linux/macOS 可直接使用 Python CLI 脚本或编译 C++ CLI。

### 使用方法（Windows 图形版）

1. 从 Releases 下载打包好的压缩包并解压（或自行按下方说明编译）。
2. 确保 `bin/` 目录下已放入 Windows 版工具：`cinnamon-preprocessor.exe`、`3dstool.exe`、`makerom.exe`、`xdelta3.exe`（以及 `config/` 下的配置文件）。
3. 运行 `Undertale3DS_CN_Preprocessor.exe`。
4. 选择你的 Steam 正版 `UNDERTALE` 安装目录（目录中需包含 `data.win`，程序会自动扫描根目录及 `mus/` 下的背景音乐）。
5. 勾选输出格式（`UNDERTALE_CN.cia` 和/或 Luma3DS LayeredFS），点击 **开始构建 (Process)** 等待完成即可。


### 从源码编译

#### Windows (MinGW-w64)

```bash
cmake -S . -B build -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++
cmake --build build -j
```

编译产物为 `build/Undertale3DS_CN_Preprocessor.exe`（GUI）和 `build/ut3ds_cn_patcher`（如在 Linux 本机编译则生成 CLI 工具）。

#### Python CLI（Linux）

需安装 Python 3、`pillow` 与 `xdelta3`，并将对应平台的 `cinnamon-preprocessor`、`3dstool`、`makerom` 放入 `bin/`：

```bash
python3 scripts/build_cia.py <Steam游戏目录> -o ./output --layeredfs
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
└── config/               # game_profiles.cfg 与 ignore_3dstool.txt
```

### 更新日志

<a id="更新日志"></a>

**v1.0.4**

- 修复帕派瑞斯战斗气泡中文过小且发灰模糊的问题：利用中文版未使用的日文字体槽 `FONT[16]`（`fnt_ja_papyrus_btl`），以开源 Fusion Pixel 10px proportional 点阵字库按 2 倍像素放大重建（20×20 字格，缩放 1.0，在 640×480 战斗坐标缩小一半显示后正好对应 10 屏幕像素 1:1），不再影响地图上帕派瑞斯的 `fnt_papyrus`（`FONT[9]`）。
- `SCR_TEXTTYPE` 中帕派瑞斯战斗气泡打字机编号 **22** 和 **83** 的字体从 `9` 改为 `16`，行距 `vspacing` 从 `20` 改为 `22`，字距 `spacing` 保持 `11`。
- `runtime/v10_assets.bin` 的 `FONT` 覆盖改为仅套用原 6 套字体（`[1, 2, 4, 5, 8, 9]`），保证 `FONT[16]` 与原 6 套字体记录及 `TPAG 2271`（“希望”贴图）全部共存且逐字节一致；`FONT[16]` 纹理页置于 `95`，不与战斗按钮图集（`94`）冲突。
- Python（`scripts/build_cia.py`）与 C++（`src/patcher_core.cpp`）双构建器完全同步，输出 `data.win` SHA-256 逐字节一致。
- 新增 `fusion-pixel-10px-proportional-zh_hans.bdf` 与 `fusion-pixel-10px-proportional-latin.bdf`（OFL-1.1）。
- CIA 标题版本号写为 1.0.4（`TITLE_VERSION = 1028`）。

**v1.0.3**

- 新增 510 条此前漏译的文本（狗神庙、房间物件互动等），重写狗神庙捐款箱周边的 26 条描述，词条总数 14,514 条。
- 补上新文本用到、字库里原本没有的 31 个字形（如“樱”“桃”“虎”“《”“》”），六张字库图集与 `font_charsets.json` 同步更新。
- v1.0.1、v1.0.2 的所有翻译修复（商店与迷失灵魂卡死、`%%` 结尾、不换行空格、“遗迹”统一等）保持不变。
- CIA 标题版本号写为 1.0.3。

**v1.0.2**

- 修复 MTT 度假村旁布莱蒂和凯蒂的商店选“离开”后卡死：13 条店员台词的结尾符与英文不一致（`/%%` 应为 `/*`），会提前销毁文本框。
- 修复最终战中拯救托丽尔和艾斯戈尔的迷失灵魂后卡死：原因同上（第 23763 条）。第 24673、26864 条一并改回与英文一致。
- 第 11288、28486、30537、30538 条结尾多了 `%%`，会提前结束对话、跳过后面的台词，已改回。
- 补上战斗物品栏中“热狗”“魅力汉堡”“传说英雄”三个短名（原显示英文）。
- 小花战中灵魂回血时的“希望”贴图重新绘制，原贴图底部被裁掉。
- “嘻嘻嘻。”（第 12964 条）去掉多余的 `\TF`，该句在小花战、真和平结局等处共用，切换字体会导致叠字。
- 修正 44 条被错配成其他台词译文的短句（如托丽尔结局对话里的“Do you not?”曾显示为“你知道哪边是左边，对吗？”），以及遗迹里纳普斯特布鲁克“zzz”被填成“强行推开它吗？”选项的问题。
- 青蛙关于触控笔的台词原为 PC/主机版内容（F4 全屏、边框），按 3DS 版原文重译。
- CIA 标题版本号写为 1.0.2。

**v1.0.1**

- 删除 263 条翻译中的不换行空格（U+00A0）。它在 3DS 文本框里会占一个字宽，导致仁慈菜单、对话续行、选项列错位；现按英文原文的空格与列位置对齐。
- 第 8959 条的“…”在字库中缺字，改为“...”。
- 地名 RUINS 统一译为“遗迹”（原有 11 处为“废墟”，含存档框地名）。
- 设置菜单标签去掉字间空格，与同屏其他标签一致；状态页“武器 / 防具 / 金钱 / 还需”冒号前的多余空格已去掉。
- CIA 标题版本号写为 1.0.1；Windows 程序与 Python 构建器显示版本号（`--version`）。

**v1.0.0**

- 首个公开版本。

### 参考与致谢

本项目在开发与资源构建过程中参考并使用了以下开源项目与社区成果：

- **[Project-Sunshine-Native / cinnamon-runner](https://github.com/Project-Sunshine-Native/cinnamon-runner)** & **[cinnamon-preprocessor](https://github.com/Project-Sunshine-Native/cinnamon-preprocessor)** & **[cinnamon-xdeltas](https://github.com/Project-Sunshine-Native/cinnamon-xdeltas)**：3DS/Wii U 原生 GameMaker 运行时、资源预处理器与双屏补丁基础。
- **[ButterscotchRunner / Butterscotch](https://github.com/ButterscotchRunner/Butterscotch)**：Cinnamon 的上游开源 GameMaker 运行时。
- **Undertale PSP Port (`Butterscotch Preprocessor`)**：GUI 构建器交互流程与“用户自备正版文件进行本地预处理”分发思路的参考。
- **[TakWolf / fusion-pixel-font](https://github.com/TakWolf/fusion-pixel-font)**：12px 像素中文字体（SIL OFL 1.1），及其上游字体项目 Ark Pixel、Cubic 11、Galmuri。
- **[dnasdw / 3dstool](https://github.com/dnasdw/3dstool)**：ExeFS / RomFS / CXI 打包工具。
- **[3DSGuy / Project_CTR (makerom)](https://github.com/3DSGuy/Project_CTR)**：CIA 打包工具。
- **[jmacd / xdelta](https://github.com/jmacd/xdelta-gpl)**：二进制差分补丁工具。
- **[nothings / stb](https://github.com/nothings/stb)**：`stb_image.h` 与 `stb_image_write.h`。
- **《UNDERTALE》中文社区汉化补丁**：中文译文校对与专有名词参考。

---

<a id="english"></a>

A Simplified Chinese + Dual-Screen 3DS preprocessor/builder for *UNDERTALE*, powered by [Cinnamon](https://github.com/Project-Sunshine-Native/cinnamon-runner).

Current version: **v1.0.4** ([changelog](#changelog))

This repository contains **zero copyrighted *UNDERTALE* assets** (no original sprites, audio, or `data.win`). You supply your own legal Steam copy of *UNDERTALE* (v1.08), and the tool patches it locally into a 3DS-ready `.cia` package and/or Luma3DS LayeredFS mod.

### Features

- **Dual-Screen Patch**: Applies an `xdelta3` binary diff to convert Steam v1.08 `data.win` to the 3DS dual-screen layout.
- **Dynamic Font & Button Synthesis**: Preserves original ASCII glyphs and button borders/icons from your own `data.win`, combining them with the open-source Fusion Pixel 12px font at build time to generate 6 CJK font atlases and localized battle/save buttons.
- **Chinese Localization & Bubble Wrap Fixes**: Injects Simplified Chinese strings and adjusts dialogue line spacing and small speech-bubble wrapping.
- **Standalone Windows GUI**: Native Win32 GUI (`Undertale3DS_CN_Preprocessor.exe`) modeled after Undertale PSP's *Butterscotch Preprocessor*—no Python installation required on Windows. A Python CLI script is also included for Linux.

### Usage (Windows GUI)

1. Download a release archive (or compile from source and place `cinnamon-preprocessor.exe`, `3dstool.exe`, `makerom.exe`, and `xdelta3.exe` into `bin/`).
2. Launch `Undertale3DS_CN_Preprocessor.exe`.
3. Select your Steam *UNDERTALE* folder (containing `data.win`; background music `.ogg` files in either the root folder or `mus/` are detected automatically).
4. Choose your output options (`UNDERTALE_CN.cia` and/or Luma3DS LayeredFS) and click **Start (Process)**.


### Building from Source

#### Windows (MinGW-w64)

```bash
cmake -S . -B build -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++
cmake --build build -j
```

#### Python CLI (Linux)

Requires Python 3, `pillow`, `xdelta3`, and Linux binaries of `cinnamon-preprocessor`, `3dstool`, and `makerom` in `bin/`:

```bash
python3 scripts/build_cia.py <path-to-undertale-dir-or-data.win> -o ./output --layeredfs
```

### Changelog

<a id="changelog"></a>

**v1.0.3**

- Added 510 previously untranslated lines (the Dog Shrine, room object interactions and more) and rewrote 26 Dog Shrine donation-box lines; 14,514 entries in total.
- Added 31 glyphs the new text needs that the font atlases lacked (e.g. 樱, 桃, 虎, 《, 》); the six atlases and `font_charsets.json` are updated together.
- All v1.0.1 and v1.0.2 translation fixes (shop and Lost Soul softlocks, `%%` terminators, no-break spaces, 遗迹, etc.) are kept.
- CIA title version set to 1.0.3.

**v1.0.2**

- Fixed a softlock when leaving Bratty & Catty's shop: 13 shopkeeper lines ended with `/%%` instead of `/*`, destroying the text box too early.
- Fixed a softlock after saving the Toriel/Asgore Lost Souls in the final battle (entry 23763, same cause). Entries 24673 and 26864 now match the English terminators too.
- Entries 11288, 28486, 30537 and 30538 had an extra `%%` that ended the conversation early and skipped the following lines.
- Added the missing battle short names for Hot Dog, GlamBurg and Leg.Hero.
- Redrew the "希望" (HOPE) sprite used in the Photoshop Flowey fight; the old one was cut off at the bottom.
- Removed a stray `\TF` from "Hee hee hee." (entry 12964), which is shared by the Flowey fight and the True Pacifist ending.
- Fixed 44 short lines that had been given the translation of an unrelated longer line ending in the same words, and Napstablook's "zzz" in the Ruins showing the "Move it with force?" prompt.
- The frogs' stylus lines were translated from the PC/console text (F4 fullscreen, borders); retranslated from the 3DS text.
- CIA title version set to 1.0.2.

**v1.0.1**

- Removed U+00A0 from 263 translation entries. It takes a full cell in the 3DS text box and misaligned the Mercy menu, dialogue continuation lines and choice columns; spacing now follows the English layout.
- Entry 8959: replaced the missing `…` glyph with `...`.
- RUINS is now consistently 遗迹 (11 entries, including save-room names, used 废墟).
- Settings menu labels no longer use inter-character spaces; removed the extra space before the colon on the STAT page.
- CIA title version set to 1.0.1; the Windows GUI and Python builder report the version (`--version`).

**v1.0.0**

- First public release.

### Credits & Referenced Projects

- **[Project-Sunshine-Native / cinnamon-runner](https://github.com/Project-Sunshine-Native/cinnamon-runner)**, **[cinnamon-preprocessor](https://github.com/Project-Sunshine-Native/cinnamon-preprocessor)** & **[cinnamon-xdeltas](https://github.com/Project-Sunshine-Native/cinnamon-xdeltas)** — 3DS GameMaker runner, asset preprocessor, and dual-screen patch base.
- **[ButterscotchRunner / Butterscotch](https://github.com/ButterscotchRunner/Butterscotch)** — Upstream open-source GameMaker runner.
- **Undertale PSP Port (`Butterscotch Preprocessor`)** — UX inspiration for the local user-supplied preprocessing workflow.
- **[TakWolf / fusion-pixel-font](https://github.com/TakWolf/fusion-pixel-font)** — Open-source 12px pixel font (SIL OFL 1.1) and its upstream projects (Ark Pixel, Cubic 11, Galmuri).
- **[dnasdw / 3dstool](https://github.com/dnasdw/3dstool)**, **[3DSGuy / Project_CTR (makerom)](https://github.com/3DSGuy/Project_CTR)**, **[jmacd / xdelta](https://github.com/jmacd/xdelta-gpl)**, **[nothings / stb](https://github.com/nothings/stb)**.
- **Chinese *UNDERTALE* fan translation community** — Terminology and translation references.

### Disclaimer

*UNDERTALE* is a trademark of Toby Fox. This project is an independent, non-commercial localization and build tool; you must own a legitimate copy of the game to use it.
