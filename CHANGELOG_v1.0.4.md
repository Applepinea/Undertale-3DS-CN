# Changelog v1.0.4

基于 v1.0.3（`b86f29d`），修复帕派瑞斯战斗气泡中文过小、发糊的问题，并采用手绘 10×10 像素字库保留帕派瑞斯原本的歪斜手绘观感；不改变地图对话与其他角色气泡。

## 改动内容

1. **新增手绘 10×10 帕派瑞斯战斗气泡字库与 Fusion Pixel 10px 回退字库**
   - 新增 `fonts/papyrus-btl-handdrawn-10x10.bdf`（39,425 字节，共 291 个字形：281 汉字 + 10 标点 `*-.“”。！，：？`），覆盖帕派瑞斯战斗气泡全部台词，优先加载并收紧省略号 `.` 的字距（`DWIDTH 3`）。
   - 从 Fusion Pixel Font 官方 Release（`2026.11.10`，OFL-1.1）引入作为 `FONT[16]` 其余字符的回退字库：
     - `fonts/fusion-pixel-10px-proportional-zh_hans.bdf`
     - `fonts/fusion-pixel-10px-proportional-latin.bdf`
   - 补充 `fonts/LICENSES/boutique-bitmap-9x9/OFL.txt`。
   - 对 `FONT[9]` 字符表（2,788 字符）做覆盖检查：缺字 5 个（`U+007F`、`轶 U+8F76`、`铒 U+94D2`、`锏 U+950F`、`靓 U+9753`），均不在帕派瑞斯战斗气泡台词中；已从 `FONT[16]` 字符集中剔除，确保 Python 与 C++ 构建结果不依赖系统回退字体。

2. **重建 `FONT[16]`（`fnt_ja_papyrus_btl`）**
   - 按 2 倍最邻近放大入图集（`scale=2`，`line_h=24`，`baseline=20`，`use_orig_ascii=False`，`sx=1.0`，`sy=1.0`），对应 640×480 战斗坐标缩小一半显示后的 10 屏幕像素 1:1 清晰点阵。
   - `FONT[16]` 图集置于独立纹理页 `95`（`en_txtr_cnt + 7`），保留 `88..93` 为原 6 套字库、`94` 为战斗按钮图集（含 `TPAG 2271`“希望”贴图），避免与 `runtime/v10_assets.bin` 索引冲突。

3. **安全套用 `v10_assets.bin` 字体覆盖**
   - 不再以整块长度判断跳过覆盖，而是直接从 `v10_assets.bin` 提取 `FONT[1, 2, 4, 5, 8, 9]` 的字形记录与度量参数写入新 `FONT` 区块，所有指向 `FONT` 之后的指针按新 `delta_font` 重算。

4. **修改 `SCR_TEXTTYPE` 帕派瑞斯战斗气泡分支**
   - 严格匹配打字机编号（22 / 83）、原 `vspacing=20`、原 `spacing=11`、原 `myfont=9` 与结束标记 `135`；若匹配数 ≠ 2 直接报错退出。
   - 修改 `myfont: 9 -> 16`、`vspacing: 20 -> 22`，保持 `spacing=11`。

5. **双构建器同步与版本更新**
   - `scripts/build_cia.py` 与 `src/patcher_core.cpp` 完整同步，同一输入 `data.win` 下输出 `data.win`（82,478,870 字节）SHA-256 完全一致：`cbf685e8c05b45036e7a63a0b48bb6a11e3ae35f541e8825fa108a1a97ea7a18`。
   - 版本号更新为 `1.0.4`（`TITLE_VERSION = 1028`）：`src/version.hpp`、`scripts/build_cia.py`、`src/app.manifest`。
