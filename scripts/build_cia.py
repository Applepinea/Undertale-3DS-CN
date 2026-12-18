#!/usr/bin/env python3
"""
UNDERTALE 3DS Simplified Chinese + Dual-Screen Builder (Copyright-Free)

Takes an official PC UNDERTALE installation directory,
applies the dual-screen binary diff patch, injects Simplified Chinese
translations, open-source Fusion Pixel 12px fonts, and dynamically
localized battle buttons, then compiles via cinnamon-preprocessor
and packages an installable 3DS .cia (and optional Luma3DS LayeredFS).

Contains ZERO copyrighted UNDERTALE assets.
"""

import argparse
import io
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path
try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    print("ERROR: 缺少 Pillow，请先安装：pip install pillow", file=sys.stderr)
    sys.exit(1)

__version__ = "1.0.4"
# 3DS title version for makerom -ver: (major << 10) | (minor << 4) | micro
TITLE_VERSION = 1028

EXPECTED_PC_SHA256 = "b718f8223a5bb31979ffeed10be6140c857b882fc0d0462b89d6287ae38c81c7"
TITLE_ID = "00040000055D7400"

_HERE = Path(__file__).resolve().parent
ROOT = _HERE if (_HERE / "patches").is_dir() else _HERE.parent
BIN_DIR = ROOT / "bin"
FONTS_DIR = ROOT / "fonts"
PATCHES_DIR = ROOT / "patches"
RUNTIME_DIR = ROOT / "runtime"
TRANS_DIR = ROOT / "translations"

BDF_PATHS = [
    FONTS_DIR / "fusion-pixel-12px-proportional-zh_hans.bdf",
    FONTS_DIR / "fusion-pixel-12px-proportional-latin.bdf",
    FONTS_DIR / "fusion-pixel-12px-proportional-ja.bdf",
]

BDF10_PATHS = [
    FONTS_DIR / "papyrus-btl-handdrawn-10x10.bdf",
    FONTS_DIR / "fusion-pixel-10px-proportional-zh_hans.bdf",
    FONTS_DIR / "fusion-pixel-10px-proportional-latin.bdf",
]


def tool_path(name: str) -> Path:
    direct = BIN_DIR / name
    if direct.exists():
        if os.name != "nt" and not os.access(direct, os.X_OK):
            try:
                os.chmod(direct, direct.stat().st_mode | 0o755)
            except OSError:
                pass
        return direct
    if os.name == "nt":
        for cand in (BIN_DIR / (name + ".exe"), BIN_DIR / (name + ".EXE")):
            if cand.exists():
                return cand
    return direct


def require_tool(name: str) -> Path:
    p = tool_path(name)
    if not p.exists():
        print(f"ERROR: 缺少构建工具 {p.name}，请确认它位于 {BIN_DIR}", file=sys.stderr)
        sys.exit(1)
    return p


def sha256_file(path: Path) -> str:
    import hashlib
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while True:
            chunk = f.read(1024 * 1024)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def load_bdf_glyphs(paths, target_codes):
    glyphs = {}
    for path in paths:
        if not path.exists():
            continue
        with open(path, "r", encoding="utf-8", errors="ignore") as f:
            in_char = False
            enc = None
            bbx = None
            dwidth = 12
            in_bmp = False
            rows = []
            for line in f:
                s = line.strip()
                if s.startswith("STARTCHAR"):
                    in_char = True
                    enc = None
                    bbx = None
                    dwidth = 12
                    in_bmp = False
                    rows = []
                elif in_char:
                    if s.startswith("ENCODING "):
                        enc = int(s.split()[1])
                    elif s.startswith("DWIDTH "):
                        dwidth = int(s.split()[1])
                    elif s.startswith("BBX "):
                        parts = s.split()
                        bbx = (int(parts[1]), int(parts[2]), int(parts[3]), int(parts[4]))
                    elif s == "BITMAP":
                        in_bmp = True
                    elif s == "ENDCHAR":
                        if enc is not None and enc in target_codes and enc not in glyphs and bbx is not None:
                            bw, bh, bx, by = bbx
                            im = Image.new("L", (max(1, bw), max(1, bh)), 0)
                            px = im.load()
                            for y, hex_row in enumerate(rows[:bh]):
                                if not hex_row:
                                    continue
                                val = int(hex_row, 16)
                                total_bits = len(hex_row) * 4
                                for x in range(bw):
                                    if (val >> (total_bits - 1 - x)) & 1:
                                        px[x, y] = 255
                            glyphs[enc] = (dwidth, bw, bh, bx, by, im)
                        in_char = False
                    elif in_bmp:
                        rows.append(s)
    return glyphs


def make_custom_ba():
    """Custom 11x11 glyph for '吧' (U+5427) with a clear 2x3 open hole in '口'."""
    pattern = [
        ".....######",
        ".....#.#..#",
        "####.#.#..#",
        "#..#.#.#..#",
        "#..#.######",
        "#..#.#.....",
        "####.#.....",
        ".....#....#",
        ".....#....#",
        ".....#....#",
        "......#####",
    ]
    im = Image.new("L", (11, 11), 0)
    px = im.load()
    for y, row in enumerate(pattern):
        for x, ch in enumerate(row):
            if ch == "#":
                px[x, y] = 255
    return (12, 11, 11, 0, -1, im)


def read_chunks(data: bytes):
    pos = 8
    chunks = []
    cmap = {}
    while pos < len(data):
        m = data[pos:pos + 4].decode("ascii", "replace")
        sz = struct.unpack_from("<I", data, pos + 4)[0]
        chunks.append((m, pos + 8, sz))
        cmap[m] = (pos + 8, sz)
        pos += 8 + sz
    return chunks, cmap


def get_txtr_image(data: bytes, cmap: dict, txtr_idx: int) -> Image.Image:
    to, _ = cmap["TXTR"]
    tptrs = struct.unpack_from(f"<{struct.unpack_from('<I', data, to)[0]}I", data, to + 4)
    vals = struct.unpack_from("<3I", data, tptrs[txtr_idx])
    off = vals[2] if data[vals[2]:vals[2] + 4] == b"\x89PNG" else vals[1]
    end = data.find(b"IEND", off) + 8
    return Image.open(io.BytesIO(data[off:end])).convert("RGBA")


def encode_png_deterministic(img: Image.Image) -> bytes:
    """Deterministic RGBA PNG encoder shared with the C++ core.

    Uses PNG Up filter (type 2) and a fixed-Huffman DEFLATE stream with
    8-step hash-chain LZ77 + distance-1 RLE fast path. Python and C++ emit
    the exact same bit stream so both builders produce byte-identical PNGs.
    """
    import bisect
    import zlib
    w, h = img.size
    raw = img.convert("RGBA").tobytes()
    stride = w * 4
    data = bytearray()
    zero_row = b"\x00" * stride
    prev_row = zero_row
    for y in range(h):
        row = raw[y * stride:(y + 1) * stride]
        data.append(2)
        if row == prev_row:
            data.extend(zero_row)
        else:
            data.extend((row[k] - prev_row[k]) & 0xFF for k in range(stride))
        prev_row = row

    def revbits(v, n):
        r = 0
        for _ in range(n):
            r = (r << 1) | (v & 1)
            v >>= 1
        return r

    LIT_CODES = []
    for sym in range(288):
        if sym <= 143:
            code, bits = 0x30 + sym, 8
        elif sym <= 255:
            code, bits = 0x190 + (sym - 144), 9
        elif sym <= 279:
            code, bits = sym - 256, 7
        else:
            code, bits = 0xC0 + (sym - 280), 8
        LIT_CODES.append((revbits(code, bits), bits))
    DIST_CODES = [(revbits(k, 5), 5) for k in range(30)]

    LEN_BASE = [3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258]
    LEN_EXTRA = [0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0]
    DIST_BASE = [1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
                 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577]
    DIST_EXTRA = [0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
                  7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13]

    LEN_LUT = [0] * 259
    for idx, base in enumerate(LEN_BASE):
        nxt = LEN_BASE[idx + 1] if idx + 1 < len(LEN_BASE) else 259
        for l in range(base, nxt):
            LEN_LUT[l] = idx

    buf = bytearray()
    cur = 0
    nbits = 0

    def write(val, nb):
        nonlocal cur, nbits
        cur |= (val << nbits)
        nbits += nb
        while nbits >= 8:
            buf.append(cur & 0xFF)
            cur >>= 8
            nbits -= 8

    write(1, 1)   # BFINAL
    write(1, 2)   # BTYPE=01 fixed Huffman

    n = len(data)
    head = [-1] * 65536
    prev_link = [-1] * 32768
    i = 0
    while i < n:
        b = data[i]
        if i + 3 < n and data[i + 1] == b and data[i + 2] == b and data[i + 3] == b:
            c, nb = LIT_CODES[b]
            write(c, nb)
            i += 1
            while i + 2 < n and data[i] == b and data[i + 1] == b and data[i + 2] == b:
                l = 3
                limit = min(258, n - i)
                while l < limit and data[i + l] == b:
                    l += 1
                lidx = LEN_LUT[l]
                c, nb = LIT_CODES[257 + lidx]
                write(c, nb)
                if LEN_EXTRA[lidx]:
                    write(l - LEN_BASE[lidx], LEN_EXTRA[lidx])
                write(0, 5)
                i += l
            continue
        if i + 2 < n:
            hval = ((b << 10) ^ (data[i + 1] << 5) ^ data[i + 2]) & 0xFFFF
            p = head[hval]
            prev_link[i & 32767] = p
            head[hval] = i
            best_len = 2
            best_dist = 0
            limit = min(258, n - i)
            steps = 0
            while p >= 0 and (i - p) < 32768 and steps < 8:
                if data[p] == b and data[p + 1] == data[i + 1] and data[p + 2] == data[i + 2]:
                    mlen = 3
                    while mlen < limit and data[p + mlen] == data[i + mlen]:
                        mlen += 1
                    if mlen > best_len:
                        best_len = mlen
                        best_dist = i - p
                        if best_len == limit:
                            break
                p = prev_link[p & 32767]
                steps += 1
            if best_len >= 3:
                lidx = LEN_LUT[best_len]
                c, nb = LIT_CODES[257 + lidx]
                write(c, nb)
                if LEN_EXTRA[lidx]:
                    write(best_len - LEN_BASE[lidx], LEN_EXTRA[lidx])
                didx = bisect.bisect_right(DIST_BASE, best_dist) - 1
                dc, dnb = DIST_CODES[didx]
                write(dc, dnb)
                if DIST_EXTRA[didx]:
                    write(best_dist - DIST_BASE[didx], DIST_EXTRA[didx])
                i += best_len
                continue
        c, nb = LIT_CODES[b]
        write(c, nb)
        i += 1

    c, nb = LIT_CODES[256]
    write(c, nb)
    if nbits:
        buf.append(cur & 0xFF)
    deflate = bytes(buf)

    ad = zlib.adler32(data) & 0xFFFFFFFF
    zstream = b"\x78\x01" + deflate + ad.to_bytes(4, "big")

    def chunk(tag, payload):
        return (len(payload).to_bytes(4, "big") + tag + payload +
                zlib.crc32(tag + payload).to_bytes(4, "big"))

    ihdr = (w.to_bytes(4, "big") + h.to_bytes(4, "big") +
            bytes([8, 6, 0, 0, 0]))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) +
            chunk(b"IDAT", zstream) + chunk(b"IEND", b""))


def build_font_sheet(
    fi: int,
    codes: list,
    bdf_map: dict,
    orig_ascii_glyphs: dict,
    orig_sheet_img: Image.Image | None,
    orig_tpag: tuple | None,
    fallback_font_path: str | None,
):
    """Generates a Chinese+ASCII RGBA PNG and GMS1.4 glyph records for FONT[fi]."""
    scale = 1
    if fi == 1:
        scale = 2
        sheet_w, sheet_h = 4096, 1024
        line_h, baseline = 28, 24
        use_orig_ascii = True
    elif fi == 5:
        scale = 4
        sheet_w, sheet_h = 1024, 1024
        line_h, baseline = 56, 48
        use_orig_ascii = True
    elif fi == 4:
        scale = 1
        sheet_w, sheet_h = 4096, 256
        line_h, baseline = 16, 12
        use_orig_ascii = False
    elif fi == 2:
        scale = 1
        sheet_w, sheet_h = 4096, 256
        line_h, baseline = 14, 12
        use_orig_ascii = True
    elif fi == 8:
        scale = 1
        sheet_w, sheet_h = 4096, 512
        line_h, baseline = 16, 12
        use_orig_ascii = True
    elif fi == 16:  # fnt_ja_papyrus_btl (Papyrus battle bubble, 10px x2)
        scale = 2
        sheet_w, sheet_h = 4096, 512
        line_h, baseline = 24, 20
        use_orig_ascii = False
    else:  # fi == 9 (Papyrus)
        scale = 1
        sheet_w, sheet_h = 4096, 512
        line_h, baseline = 20, 15
        use_orig_ascii = True

    fallback_font = None
    if fallback_font_path and os.path.exists(fallback_font_path):
        try:
            fallback_font = ImageFont.truetype(fallback_font_path, 11 * scale, index=0)
        except Exception:
            fallback_font = None

    atlas = Image.new("RGBA", (sheet_w, sheet_h), (0, 0, 0, 0))
    px_x, px_y = 2, 2
    glyph_records = []

    # Keep the original ASCII glyphs at their original atlas coordinates and
    # only pack newly added CJK glyphs into the remaining free space.
    placed_ascii = set()
    ascii_bottom = 0
    if use_orig_ascii and orig_sheet_img is not None and orig_tpag is not None:
        for ch in sorted(orig_ascii_glyphs):
            if ch > 0x7F or ch not in codes:
                continue
            ox, oy, ow, oh, oshift, ooff = orig_ascii_glyphs[ch]
            if ow <= 0 or oh <= 0:
                continue
            if ox + ow > sheet_w or oy + oh > sheet_h:
                continue
            sx, sy = orig_tpag[0], orig_tpag[1]
            bmp = orig_sheet_img.crop((sx + ox, sy + oy, sx + ox + ow, sy + oy + oh))
            atlas.paste(bmp, (ox, oy))
            glyph_records.append((ch, ox, oy, ow, oh, oshift, ooff))
            placed_ascii.add(ch)
            ascii_bottom = max(ascii_bottom, oy + oh)
    if placed_ascii:
        px_x = 2
        px_y = ascii_bottom + 2

    for ch in codes:
        if ch in placed_ascii:
            continue
        g_img = None
        shift = 12 * scale
        off_x = 0

        if use_orig_ascii and ch <= 0x7F and ch in orig_ascii_glyphs and orig_sheet_img is not None:
            ox, oy, ow, oh, oshift, ooff = orig_ascii_glyphs[ch]
            if ow > 0 and oh > 0 and orig_tpag is not None:
                sx, sy = orig_tpag[0], orig_tpag[1]
                g_img = orig_sheet_img.crop((sx + ox, sy + oy, sx + ox + ow, sy + oy + oh))
            else:
                g_img = Image.new("RGBA", (max(1, ow), line_h), (0, 0, 0, 0))
            shift = oshift
            off_x = ooff
            gw, gh = g_img.size
        elif ch == 0x20:
            gw, gh = 4 * scale, line_h
            shift = 6 * scale if fi != 4 else 5
            g_img = Image.new("RGBA", (gw, gh), (0, 0, 0, 0))
        elif ch in bdf_map:
            dw, bw, bh, bx, by, l_im = bdf_map[ch]
            if bw == 0 or bh == 0:
                bw, bh = max(1, bw), max(1, bh)
            if scale > 1:
                l_im = l_im.resize((bw * scale, bh * scale), Image.Resampling.NEAREST)
            cell_w = max(1, bw * scale)
            cell_h = line_h
            alpha = Image.new("L", (cell_w, cell_h), 0)
            y_dst = max(0, min(cell_h - bh * scale, baseline - (by + bh) * scale))
            alpha.paste(l_im, (0, y_dst))
            g_img = Image.new("RGBA", (cell_w, cell_h), (255, 255, 255, 255))
            g_img.putalpha(alpha)
            gw, gh = cell_w, cell_h
            shift = (dw * scale) if ch > 0x7F else max(gw + 1, dw * scale)
            off_x = bx * scale
        elif fallback_font is not None:
            tmp = Image.new("L", (64, 64), 0)
            dr = ImageDraw.Draw(tmp)
            dr.fontmode = "1"
            dr.text((4, 40), chr(ch), fill=255, font=fallback_font, anchor="ls")
            pb = tmp.getbbox()
            if pb:
                sub = tmp.crop(pb)
                pw, ph = sub.size
                cell_w, cell_h = min(pw, 14 * scale), line_h
                alpha = Image.new("L", (cell_w, cell_h), 0)
                alpha.paste(sub.crop((0, 0, cell_w, min(ph, cell_h))), (0, max(0, (cell_h - ph) // 2)))
                g_img = Image.new("RGBA", (cell_w, cell_h), (255, 255, 255, 255))
                g_img.putalpha(alpha)
                gw, gh = cell_w, cell_h
                shift = gw + scale
            else:
                gw, gh = 4 * scale, line_h
                g_img = Image.new("RGBA", (gw, gh), (0, 0, 0, 0))
                shift = 6 * scale
        else:
            gw, gh = 4 * scale, line_h
            g_img = Image.new("RGBA", (gw, gh), (0, 0, 0, 0))
            shift = 6 * scale

        if px_x + gw + 2 > sheet_w:
            px_x = 2
            px_y += line_h + 2
        if px_y + gh + 2 > sheet_h:
            # Expand sheet vertically if needed
            new_h = sheet_h * 2
            bigger = Image.new("RGBA", (sheet_w, new_h), (0, 0, 0, 0))
            bigger.paste(atlas, (0, 0))
            atlas = bigger
            sheet_h = new_h

        atlas.paste(g_img, (px_x, px_y))
        glyph_records.append((ch, px_x, px_y, gw, gh, shift, off_x))
        px_x += gw + 2

    png_bytes = encode_png_deterministic(atlas)
    return sheet_w, sheet_h, png_bytes, glyph_records


def render_cn_button(orig_im: Image.Image, label: str, bdf_map: dict, is_large: bool) -> Image.Image:
    """Replaces the English label on the right half of a battle button with Chinese pixel text,
    preserving the original border and left icon from the user's own data.win."""
    im = orig_im.copy().convert("RGBA")
    w, h = im.size
    px = im.load()

    # Sample bright foreground color from the top border (y=0)
    fg = (255, 127, 39, 255)
    for x in range(w):
        r, g, b, a = px[x, 0]
        if a > 128 and (r + g + b) > 100:
            fg = (r, g, b, 255)
            break

    # Detect background fill inside border (black or transparent)
    bg = px[1, 1] if px[1, 1][3] > 128 and (px[1, 1][0] + px[1, 1][1] + px[1, 1][2]) < 40 else (0, 0, 0, 255)

    scale = 2 if is_large else 1
    clear_x0 = 15 * scale
    clear_x1 = w - 2 * scale
    clear_y0 = 3 * scale
    clear_y1 = h - 3 * scale
    for y in range(clear_y0, clear_y1):
        for x in range(clear_x0, clear_x1):
            px[x, y] = bg

    # Render label glyphs centered inside [clear_x0..clear_x1, clear_y0..clear_y1]
    glyphs = []
    for ch_str in label:
        code = ord(ch_str)
        if code in bdf_map:
            dw, bw, bh, bx, by, l_im = bdf_map[code]
            if bw == 0 or bh == 0:
                bw, bh = max(1, bw), max(1, bh)
            if scale > 1:
                l_im = l_im.resize((bw * scale, bh * scale), Image.Resampling.NEAREST)
            glyphs.append((bw * scale, bh * scale, l_im))

    total_w = sum(g[0] for g in glyphs) + max(0, len(glyphs) - 1) * (2 * scale)
    cur_x = clear_x0 + max(0, ((clear_x1 - clear_x0) - total_w) // 2)
    for gw, gh, l_im in glyphs:
        y0 = clear_y0 + max(0, ((clear_y1 - clear_y0) - gh) // 2)
        lpx = l_im.load()
        for dy in range(gh):
            for dx in range(gw):
                if lpx[dx, dy] > 128 and 0 <= cur_x + dx < w and 0 <= y0 + dy < h:
                    px[cur_x + dx, y0 + dy] = fg
        cur_x += gw + 2 * scale

    return im


def patch_data_win(ds_data_path: Path, out_data_path: Path):
    with open(ds_data_path, "rb") as f:
        d_en = bytearray(f.read())

    _, cmap_en = read_chunks(d_en)
    with open(TRANS_DIR / "zh_hans.json", "r", encoding="utf-8") as f:
        trans_map = json.load(f)
    with open(FONTS_DIR / "font_charsets.json", "r", encoding="utf-8") as f:
        charsets = json.load(f)

    # Load all required codepoints from BDF
    all_codes = set()
    for info in charsets.values():
        all_codes.update(info["codes"])
    for lbl in ("战斗", "行动", "物品", "仁慈", "交谈", "存档"):
        for c in lbl:
            all_codes.add(ord(c))

    bdf_map = load_bdf_glyphs(BDF_PATHS, all_codes)
    bdf_map[0x5427] = make_custom_ba()
    bdf10_codes = set(charsets.get("16", {}).get("codes", []))
    bdf10_map = load_bdf_glyphs(BDF10_PATHS, bdf10_codes) if bdf10_codes else {}
    for k in bdf10_codes:
        if k not in bdf10_map and k in bdf_map:
            bdf10_map[k] = bdf_map[k]

    fallback_candidates = [
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",
        "C:/Windows/Fonts/msyh.ttc",
        "C:/Windows/Fonts/simsun.ttc",
    ]
    fallback_font_path = next((c for c in fallback_candidates if os.path.exists(c)), "")

    # Build 6 original CN fonts + FONT[16] (fnt_ja_papyrus_btl for Papyrus battle bubbles)
    en_font_indices = [1, 2, 4, 5, 8, 9, 16]
    f_off, f_sz = cmap_en["FONT"]
    f_cnt = struct.unpack_from("<I", d_en, f_off)[0]
    en_font_ptrs = list(struct.unpack_from(f"<{f_cnt}I", d_en, f_off + 4))

    txtr_cache = {}
    font_outputs = []  # list of (w, h, png_bytes, glyph_records, sx, sy)
    for fi in en_font_indices:
        fp = en_font_ptrs[fi]
        en_u = struct.unpack_from("<12I", d_en, fp)
        orig_gcnt = en_u[11]
        orig_gptrs = struct.unpack_from(f"<{orig_gcnt}I", d_en, fp + 48)
        orig_ascii = {}
        for gp in orig_gptrs:
            ch, x, y, w, h, shift, off = struct.unpack_from("<HHHHHhh", d_en, gp)
            if ch <= 0x7F:
                orig_ascii[ch] = (x, y, w, h, shift, off)

        tpag_ptr = en_u[7]
        tp = struct.unpack_from("<11H", d_en, tpag_ptr)
        stid = tp[10]
        if stid not in txtr_cache:
            txtr_cache[stid] = get_txtr_image(d_en, cmap_en, stid)

        cinfo = charsets[str(fi)]
        codes_set = {c for c in cinfo["codes"] if c != 0}
        codes_set.add(0x20)
        codes_set.add(0x21)
        if fi == 5:
            codes_set.discard(0x00C0)
        fixed_codes = sorted(codes_set)
        use_bdf = bdf10_map if fi == 16 else bdf_map
        sw, sh, png_bytes, grecords = build_font_sheet(
            fi, fixed_codes, use_bdf, orig_ascii, txtr_cache[stid], tp, fallback_font_path
        )
        sx_val = struct.unpack("<I", struct.pack("<f", 1.75 if fi == 4 else cinfo["sx"]))[0]
        sy_val = struct.unpack("<I", struct.pack("<f", 1.75 if fi == 4 else cinfo["sy"]))[0]
        font_outputs.append((sw, sh, png_bytes, grecords, sx_val, sy_val))

    # Build dynamically localized battle button sprites onto a 512x512 atlas
    bt_labels = {
        "spr_fightbt": ("战斗", False),
        "spr_fightbt_hollow": ("战斗", False),
        "spr_fightbt_center": ("战斗", True),
        "spr_actbt_center": ("行动", False),
        "spr_actbt_center_hole": ("行动", False),
        "spr_talkbt": ("交谈", True),
        "spr_talkbt_hollow": ("交谈", True),
        "spr_itembt": ("物品", False),
        "spr_itembt_hollow": ("物品", False),
        "spr_sparebt": ("仁慈", False),
        "spr_sparebt_bandage": ("仁慈", True),
        "spr_mercybutton_normal": ("仁慈", False),
        "spr_savebt": ("存档", False),
    }

    txtr_off, txtr_sz = cmap_en["TXTR"]
    en_txtr_cnt = struct.unpack_from("<I", d_en, txtr_off)[0]

    so, _ = cmap_en["SPRT"]
    sc = struct.unpack_from("<I", d_en, so)[0]
    sp = struct.unpack_from(f"<{sc}I", d_en, so + 4)

    bt_atlas = Image.new("RGBA", (512, 512), (0, 0, 0, 0))
    bt_txtr_id = en_txtr_cnt + 6
    bx, by, row_h = 2, 2, 0
    bt_updated = 0

    for p in sp:
        np = struct.unpack_from("<I", d_en, p)[0]
        ln = struct.unpack_from("<I", d_en, np - 4)[0]
        nm = d_en[np:np + ln].decode("utf-8", "replace")
        if nm not in bt_labels:
            continue
        label, is_large = bt_labels[nm]
        for off in range(44, 80, 4):
            cnt = struct.unpack_from("<I", d_en, p + off)[0]
            if 1 <= cnt <= 20:
                ptrs = struct.unpack_from(f"<{cnt}I", d_en, p + off + 4)
                if all(cmap_en["TPAG"][0] <= tp < cmap_en["TPAG"][0] + cmap_en["TPAG"][1] for tp in ptrs):
                    for etp in ptrs:
                        sx, sy, sw, sh, _, _, _, _, _, _, stid = struct.unpack_from("<11H", d_en, etp)
                        if stid not in txtr_cache:
                            txtr_cache[stid] = get_txtr_image(d_en, cmap_en, stid)
                        orig_crop = txtr_cache[stid].crop((sx, sy, sx + sw, sy + sh))
                        cn_crop = render_cn_button(orig_crop, label, bdf_map, is_large)
                        if bx + sw + 2 > 512:
                            bx = 2
                            by += row_h + 2
                            row_h = 0
                        bt_atlas.paste(cn_crop, (bx, by))
                        struct.pack_into("<11H", d_en, etp, bx, by, sw, sh, 0, 0, sw, sh, sw, sh, bt_txtr_id)
                        bx += sw + 2
                        row_h = max(row_h, sh)
                        bt_updated += 1
                    break

    bt_png = encode_png_deterministic(bt_atlas)
    # Keep indices 0..5 = FONT[1,2,4,5,8,9], index 6 = battle buttons (matching v10_assets.bin),
    # index 7 = FONT[16] (fnt_ja_papyrus_btl).
    extra_pngs = (
        [(sw, sh, pb) for sw, sh, pb, _, _, _ in font_outputs[:6]]
        + [(512, 512, bt_png)]
        + [(sw, sh, pb) for sw, sh, pb, _, _, _ in font_outputs[6:]]
    )
    print(f"Generated {len(font_outputs)} font sheets + {bt_updated} localized battle button frames")

    v10_font_override = None
    v10_tpag_overrides = []
    v10_assets_path = RUNTIME_DIR / "v10_assets.bin"
    if v10_assets_path.is_file():
        with open(v10_assets_path, "rb") as vf:
            vdata = vf.read()
        if vdata[:4] == b"UTV1":
            vpos = 4
            flen = struct.unpack_from("<I", vdata, vpos)[0]; vpos += 4
            v10_font_override = vdata[vpos:vpos + flen]; vpos += flen
            tcnt = struct.unpack_from("<I", vdata, vpos)[0]; vpos += 4
            for _ in range(tcnt):
                tidx = struct.unpack_from("<I", vdata, vpos)[0]; vpos += 4
                v10_tpag_overrides.append((tidx, vdata[vpos:vpos + 22])); vpos += 22
            xcnt = struct.unpack_from("<I", vdata, vpos)[0]; vpos += 4
            for _ in range(xcnt):
                xidx, xlen = struct.unpack_from("<II", vdata, vpos); vpos += 8
                xpng = vdata[vpos:vpos + xlen]; vpos += xlen
                rel_idx = xidx - en_txtr_cnt
                if 0 <= rel_idx < len(extra_pngs):
                    ew, eh, _ = extra_pngs[rel_idx]
                    extra_pngs[rel_idx] = (ew, eh, xpng)

    # Update FONT TPAGs in-place (FONT[16] uses extra_pngs[7], skipping battle button slot 6)
    font_txtr_slots = [0, 1, 2, 3, 4, 5, 7]
    for k, fi in enumerate(en_font_indices):
        slot = font_txtr_slots[k]
        tp_off = struct.unpack_from("<I", d_en, en_font_ptrs[fi] + 28)[0]
        w, h, _ = extra_pngs[slot]
        struct.pack_into("<11H", d_en, tp_off, 0, 0, w, h, 0, 0, w, h, w, h, en_txtr_cnt + slot)

    if v10_tpag_overrides:
        tp_off_c, _ = cmap_en["TPAG"]
        tp_cnt = struct.unpack_from("<I", d_en, tp_off_c)[0]
        for tidx, tbytes in v10_tpag_overrides:
            if 0 <= tidx < tp_cnt:
                tptr = struct.unpack_from("<I", d_en, tp_off_c + 4 + tidx * 4)[0]
                d_en[tptr:tptr + 22] = tbytes

    # Extract FONT[1,2,4,5,8,9] metrics & glyph records from v10_assets.bin so FONT[16]
    # can be appended with its own valid delta_font without losing v10 glyph fixes.
    v10_font_records = {}
    if v10_font_override is not None and len(v10_font_override) >= f_sz:
        v_fcnt = struct.unpack_from("<I", v10_font_override, 0)[0]
        if v_fcnt == f_cnt:
            for fi in (1, 2, 4, 5, 8, 9):
                v_fp = struct.unpack_from("<I", v10_font_override, 4 + fi * 4)[0]
                rel = v_fp - f_off
                if 0 <= rel and rel + 48 <= len(v10_font_override):
                    vu = struct.unpack_from("<12I", v10_font_override, rel)
                    vgcnt = vu[11]
                    v_recs = []
                    for gi in range(vgcnt):
                        v_gp = struct.unpack_from("<I", v10_font_override, rel + 48 + gi * 4)[0]
                        grel = v_gp - f_off
                        ch, gx, gy, gw, gh, shift, off_x, _ = struct.unpack_from("<HHHHHhhH", v10_font_override, grel)
                        v_recs.append((ch, gx, gy, gw, gh, shift, off_x))
                    v10_font_records[fi] = (vu, v_recs)
            print(f"FONT override applied for [1, 2, 4, 5, 8, 9] (v10_len={len(v10_font_override)})")

    # Build extra_font_blob
    extra_font_blob = bytearray()
    font_pad_start = (4 - (f_sz % 4)) % 4
    extra_font_blob.extend(b"\x00" * font_pad_start)
    extra_font_base = f_off + f_sz

    for k, fi in enumerate(en_font_indices):
        en_fp = en_font_ptrs[fi]
        en_u = struct.unpack_from("<12I", d_en, en_fp)
        if fi in v10_font_records:
            vu, grecords = v10_font_records[fi]
            em_val = vu[2]
            u3_val, u4_val, u5_val, u6_val = vu[3], vu[4], vu[5], vu[6]
            sx_val, sy_val = vu[8], vu[9]
            u10_val = vu[10]
        else:
            _, _, _, grecords, sx_val, sy_val = font_outputs[k]
            em_val = charsets[str(fi)]["em"]
            u3_val, u4_val, u5_val, u6_val = en_u[3], en_u[4], en_u[5], 0xFF5E
            u10_val = en_u[10]
        glyph_cnt = len(grecords)

        new_fp = extra_font_base + len(extra_font_blob)
        struct.pack_into("<I", d_en, f_off + 4 + fi * 4, new_fp)

        hdr = [
            en_u[0], en_u[1],
            em_val, u3_val, u4_val,
            u5_val,
            u6_val,
            en_u[7],
            sx_val, sy_val,
            u10_val,
            glyph_cnt,
        ]
        extra_font_blob.extend(struct.pack("<12I", *hdr))
        glyph_ptrs_pos = len(extra_font_blob)
        extra_font_blob.extend(b"\x00" * (glyph_cnt * 4))
        for gi, (ch, gx, gy, gw, gh, shift, off_x) in enumerate(grecords):
            g_off = extra_font_base + len(extra_font_blob)
            struct.pack_into("<I", extra_font_blob, glyph_ptrs_pos + gi * 4, g_off)
            extra_font_blob.extend(struct.pack("<HHHHHhhH", ch, gx, gy, gw, gh, shift, off_x, 0))

    while (f_off + f_sz + len(extra_font_blob)) % 16 != 0:
        extra_font_blob.append(0)
    delta_font = len(extra_font_blob)

    # Shift pointers >= shift_threshold across GEN8..FUNC
    strg_off, strg_sz = cmap_en["STRG"]
    shift_threshold = f_off + f_sz
    ptrs_to_shift = set()

    def mark_if_ge(off):
        if struct.unpack_from("<I", d_en, off)[0] >= shift_threshold:
            ptrs_to_shift.add(off)

    def mark_ptr_list(list_off):
        cnt = struct.unpack_from("<I", d_en, list_off)[0]
        res = []
        for i in range(cnt):
            po = list_off + 4 + i * 4
            v = struct.unpack_from("<I", d_en, po)[0]
            if v >= shift_threshold:
                ptrs_to_shift.add(po)
            res.append(v)
        return res

    gen8_off, _ = cmap_en["GEN8"]
    for d_o in (4, 8, 40, 100):
        mark_if_ge(gen8_off + d_o)

    optn_off, optn_sz = cmap_en["OPTN"]
    strg_cnt_orig = struct.unpack_from("<I", d_en, strg_off)[0]
    valid_strg_orig = set(p + 4 for p in struct.unpack_from(f"<{strg_cnt_orig}I", d_en, strg_off + 4))
    for o in range(optn_off, optn_off + optn_sz, 4):
        if struct.unpack_from("<I", d_en, o)[0] in valid_strg_orig:
            ptrs_to_shift.add(o)

    lang_off, lang_sz = cmap_en["LANG"]
    for o in range(lang_off, lang_off + lang_sz, 4):
        if struct.unpack_from("<I", d_en, o)[0] in valid_strg_orig:
            ptrs_to_shift.add(o)

    for p in mark_ptr_list(cmap_en["SOND"][0]):
        if p:
            mark_if_ge(p); mark_if_ge(p + 12); mark_if_ge(p + 16)
    for p in mark_ptr_list(cmap_en["AGRP"][0]):
        if p:
            mark_if_ge(p)
    for p in mark_ptr_list(cmap_en["SPRT"][0]):
        if not p:
            continue
        mark_if_ge(p)
        chk = struct.unpack_from("<i", d_en, p + 56)[0]
        pos_s = p + 60
        if chk == -1:
            sver, _ = struct.unpack_from("<2I", d_en, pos_s)
            pos_s += 16
            if sver >= 2:
                pos_s += 4
            if sver >= 3:
                pos_s += 4
            chk = struct.unpack_from("<I", d_en, pos_s)[0]
            pos_s += 4
        for j in range(chk):
            mark_if_ge(pos_s + j * 4)
    for p in mark_ptr_list(cmap_en["BGND"][0]):
        if p:
            mark_if_ge(p); mark_if_ge(p + 16)
    for p in mark_ptr_list(cmap_en["PATH"][0]):
        if p:
            mark_if_ge(p)
    for p in mark_ptr_list(cmap_en["SCPT"][0]):
        if p:
            mark_if_ge(p)
    for p in struct.unpack_from(f"<{f_cnt}I", d_en, f_off + 4):
        if p and p < f_off + f_sz:
            mark_if_ge(p); mark_if_ge(p + 4); mark_if_ge(p + 28)

    for p in mark_ptr_list(cmap_en["OBJT"][0]):
        if not p:
            continue
        mark_if_ge(p)
        vcnt = struct.unpack_from("<I", d_en, p + 64)[0]
        ev_off = p + 64 + 4 + 12 + vcnt * 8
        for sp_ev in mark_ptr_list(ev_off):
            for ap_ev in mark_ptr_list(sp_ev):
                for actp in mark_ptr_list(ap_ev + 4):
                    mark_if_ge(actp + 28)

    for p in mark_ptr_list(cmap_en["ROOM"][0]):
        if not p:
            continue
        mark_if_ge(p); mark_if_ge(p + 4)
        for sub_off in (p + 40, p + 44, p + 48, p + 52, p + 88):
            mark_if_ge(sub_off)
            lp = struct.unpack_from("<I", d_en, sub_off)[0]
            if lp:
                ptrs = mark_ptr_list(lp)
                if sub_off == p + 88:
                    for lay_p in ptrs:
                        mark_if_ge(lay_p)
                        ltype = struct.unpack_from("<I", d_en, lay_p + 8)[0]
                        if ltype == 3:
                            mark_if_ge(lay_p + 36)
                            mark_if_ge(lay_p + 40)
                            tp1 = struct.unpack_from("<I", d_en, lay_p + 36)[0]
                            if tp1:
                                mark_ptr_list(tp1)
                            sp1 = struct.unpack_from("<I", d_en, lay_p + 40)[0]
                            if sp1:
                                for sinst in mark_ptr_list(sp1):
                                    mark_if_ge(sinst)

    mark_ptr_list(cmap_en["TPAG"][0])
    tgin_off, _ = cmap_en["TGIN"]
    for p in mark_ptr_list(tgin_off + 4):
        mark_if_ge(p)
        for j in range(5):
            mark_if_ge(p + 4 + j * 4)

    for p in mark_ptr_list(cmap_en["CODE"][0]):
        if p:
            mark_if_ge(p)

    vari_off, vari_sz = cmap_en["VARI"]
    for i in range((vari_sz - 12) // 20):
        mark_if_ge(vari_off + 12 + i * 20)
        if struct.unpack_from("<I", d_en, vari_off + 12 + i * 20 + 12)[0] > 0:
            mark_if_ge(vari_off + 12 + i * 20 + 16)

    func_off, _ = cmap_en["FUNC"]
    fcnt = struct.unpack_from("<I", d_en, func_off)[0]
    for i in range(fcnt):
        mark_if_ge(func_off + 4 + i * 12)
        if struct.unpack_from("<I", d_en, func_off + 4 + i * 12 + 4)[0] > 0:
            mark_if_ge(func_off + 4 + i * 12 + 8)
    l_pos = func_off + 4 + fcnt * 12
    lcnt = struct.unpack_from("<I", d_en, l_pos)[0]
    l_pos += 4
    for i in range(lcnt):
        sub_cnt = struct.unpack_from("<I", d_en, l_pos)[0]
        mark_if_ge(l_pos + 4)
        l_pos += 8
        for j in range(sub_cnt):
            mark_if_ge(l_pos + 4)
            l_pos += 8

    print(f"Shifting {len(ptrs_to_shift)} pointers in GEN8..FUNC by +{delta_font}")
    for off in ptrs_to_shift:
        v = struct.unpack_from("<I", d_en, off)[0]
        struct.pack_into("<I", d_en, off, v + delta_font)

    pos_ef = font_pad_start
    for k, fi in enumerate(en_font_indices):
        for fdelta in (0, 4, 28):
            v = struct.unpack_from("<I", extra_font_blob, pos_ef + fdelta)[0]
            if v >= shift_threshold:
                struct.pack_into("<I", extra_font_blob, pos_ef + fdelta, v + delta_font)
        gcnt = struct.unpack_from("<I", extra_font_blob, pos_ef + 44)[0]
        pos_ef += 48 + gcnt * 4 + gcnt * 16

    struct.pack_into("<I", d_en, f_off - 4, f_sz + delta_font)

    # Shift internal STRG pointer table by +delta_font and append translated strings
    new_strg_off = strg_off + delta_font
    orig_strg_bytes = bytearray(d_en[strg_off:strg_off + strg_sz])
    for i in range(strg_cnt_orig):
        p = struct.unpack_from("<I", orig_strg_bytes, 4 + i * 4)[0]
        struct.pack_into("<I", orig_strg_bytes, 4 + i * 4, p + delta_font)

    for idx_str, cn_text in trans_map.items():
        idx = int(idx_str)
        b = cn_text.encode("utf-8")
        new_ptr = new_strg_off + len(orig_strg_bytes)
        orig_strg_bytes.extend(struct.pack("<I", len(b)))
        orig_strg_bytes.extend(b)
        orig_strg_bytes.append(0)
        while len(orig_strg_bytes) % 4 != 0:
            orig_strg_bytes.append(0)
        struct.pack_into("<I", orig_strg_bytes, 4 + idx * 4, new_ptr)

    new_strg_sz = len(orig_strg_bytes)
    delta_strg = new_strg_sz - strg_sz

    # Build new TXTR chunk
    audo_off, audo_sz = cmap_en["AUDO"]
    orig_txtr_ptrs = struct.unpack_from(f"<{en_txtr_cnt}I", d_en, txtr_off + 4)
    orig_entries = [struct.unpack_from("<3I", d_en, p) for p in orig_txtr_ptrs]
    min_img_off = min(e[2] for e in orig_entries)
    orig_png_blob = d_en[min_img_off:txtr_off + txtr_sz]

    new_txtr_cnt = en_txtr_cnt + len(extra_pngs)
    header_size = 4 + new_txtr_cnt * 4 + new_txtr_cnt * 12
    while header_size % 16 != 0:
        header_size += 1

    new_txtr_off = new_strg_off + new_strg_sz + 8
    new_min_img_off = new_txtr_off + header_size
    img_shift = new_min_img_off - min_img_off

    new_txtr_buf = bytearray(header_size)
    struct.pack_into("<I", new_txtr_buf, 0, new_txtr_cnt)
    entries_base = 4 + new_txtr_cnt * 4
    for i in range(en_txtr_cnt):
        e_off = entries_base + i * 12
        struct.pack_into("<I", new_txtr_buf, 4 + i * 4, new_txtr_off + e_off)
        s, m, ioff = orig_entries[i]
        struct.pack_into("<3I", new_txtr_buf, e_off, s, m, ioff + img_shift)

    new_txtr_buf.extend(orig_png_blob)
    while len(new_txtr_buf) % 4 != 0:
        new_txtr_buf.append(0)

    for k, (_, _, png_bytes) in enumerate(extra_pngs):
        idx = en_txtr_cnt + k
        e_off = entries_base + idx * 12
        struct.pack_into("<I", new_txtr_buf, 4 + idx * 4, new_txtr_off + e_off)
        ioff = new_txtr_off + len(new_txtr_buf)
        struct.pack_into("<3I", new_txtr_buf, e_off, 0, 0, ioff)
        new_txtr_buf.extend(png_bytes)
        while len(new_txtr_buf) % 4 != 0:
            new_txtr_buf.append(0)

    new_txtr_sz = len(new_txtr_buf)
    new_audo_off = new_txtr_off + new_txtr_sz + 8
    delta_audo = new_audo_off - audo_off

    new_audo_buf = bytearray(d_en[audo_off:audo_off + audo_sz])
    audo_cnt = struct.unpack_from("<I", new_audo_buf, 0)[0]
    for i in range(audo_cnt):
        ap = struct.unpack_from("<I", new_audo_buf, 4 + i * 4)[0]
        struct.pack_into("<I", new_audo_buf, 4 + i * 4, ap + delta_audo)

    out = bytearray()
    out.extend(d_en[:f_off + f_sz])
    out.extend(extra_font_blob)
    out.extend(d_en[f_off + f_sz:strg_off - 8])
    out.extend(b"STRG"); out.extend(struct.pack("<I", new_strg_sz)); out.extend(orig_strg_bytes)
    out.extend(b"TXTR"); out.extend(struct.pack("<I", new_txtr_sz)); out.extend(new_txtr_buf)
    out.extend(b"AUDO"); out.extend(struct.pack("<I", audo_sz)); out.extend(new_audo_buf)
    print(f"FONT chunk final size: {f_sz + delta_font} (orig={f_sz}, delta={delta_font})")
    struct.pack_into("<I", out, 4, len(out) - 8)

    # Patch SCR_TEXTTYPE fnt_plain spacing & vspacing
    pos = 8
    code_off = 0
    while pos < len(out):
        tag = out[pos:pos + 4]
        sz = struct.unpack_from("<I", out, pos + 4)[0]
        if tag == b"CODE":
            code_off = pos + 8
            break
        pos += 8 + sz

    c_cnt = struct.unpack_from("<I", out, code_off)[0]
    c_ptrs = struct.unpack_from(f"<{c_cnt}I", out, code_off + 4)
    for cp in c_ptrs:
        cu = struct.unpack_from("<5I", out, cp)
        cln = struct.unpack_from("<I", out, cu[0] - 4)[0]
        cname = out[cu[0]:cu[0] + cln].decode("utf-8", "replace")
        if cname == "gml_Script_SCR_TEXTTYPE":
            rel = struct.unpack_from("<i", out, cp + 12)[0]
            bc = cp + 12 + rel
            end = bc + cu[1]
            patched = 0
            for p in range(bc + 100, end - 16, 4):
                i0 = struct.unpack_from("<I", out, p)[0]
                i8 = struct.unpack_from("<I", out, p + 8)[0]
                if ((i0 >> 24) == 0x84 and (i0 & 0xFFFF) == 4 and
                        (i8 >> 24) == 0x84 and (i8 & 0xFFFF) == 135):
                    back = []
                    for q in range(p - 104, p, 4):
                        iq = struct.unpack_from("<I", out, q)[0]
                        if (iq >> 24) == 0x84:
                            back.append((q, struct.unpack_from("<h", out, q)[0]))
                    if len(back) >= 3:
                        vsp_off, vsp = back[1]
                        sp_off, sp_v = back[2]
                        if vsp in (18, 20) and sp_v in (8, 9, 10, 11):
                            struct.pack_into("<h", out, vsp_off, 22)
                            struct.pack_into("<h", out, sp_off, 10)
                            patched += 1
            print(f"Patched SCR_TEXTTYPE blocks: {patched}")

            # Patch Papyrus battle bubble typewriters 22 and 83: myfont 9 -> 16, vspacing 20 -> 22, keep spacing 11
            pap_patched = []
            for p in range(bc, end - 0x70, 4):
                i0 = struct.unpack_from("<I", out, p)[0]
                if (i0 >> 24) != 0x84:
                    continue
                tw = struct.unpack_from("<h", out, p)[0]
                if tw not in (22, 83):
                    continue
                iv = struct.unpack_from("<I", out, p + 0x0C)[0]
                isp = struct.unpack_from("<I", out, p + 0x14)[0]
                ifnt = struct.unpack_from("<I", out, p + 0x64)[0]
                iend = struct.unpack_from("<I", out, p + 0x6C)[0]
                if ((iv >> 24) == 0x84 and struct.unpack_from("<h", out, p + 0x0C)[0] == 20 and
                        (isp >> 24) == 0x84 and struct.unpack_from("<h", out, p + 0x14)[0] == 11 and
                        (ifnt >> 24) == 0x84 and struct.unpack_from("<h", out, p + 0x64)[0] == 9 and
                        (iend >> 24) == 0x84 and struct.unpack_from("<h", out, p + 0x6C)[0] == 135):
                    struct.pack_into("<h", out, p + 0x0C, 22)
                    struct.pack_into("<h", out, p + 0x64, 16)
                    pap_patched.append((tw, p, p + 0x0C, p + 0x14, p + 0x64))
                    print(f"Patched Papyrus battle bubble tw={tw} at 0x{p:x} (vsp=0x{p+0x0c:x}: 20->22, sp=0x{p+0x14:x}: 11, font=0x{p+0x64:x}: 9->16)")
            if len(pap_patched) != 2 or {x[0] for x in pap_patched} != {22, 83}:
                raise RuntimeError(f"Expected exactly 2 Papyrus battle bubble blocks (22, 83), got: {pap_patched}")
            break

    with open(out_data_path, "wb") as f:
        f.write(out)
    print(f"Wrote localized 3DS data.win: {out_data_path} ({len(out)} bytes)")


def main():
    parser = argparse.ArgumentParser(
        description=f"Build a Simplified Chinese + Dual-Screen 3DS CIA from official PC UNDERTALE files. (v{__version__})"
    )
    parser.add_argument("--version", action="version", version=f"%(prog)s {__version__}")
    parser.add_argument("input", help="Path to official PC UNDERTALE game folder (containing data.win)")
    parser.add_argument("-o", "--output", default="./output", help="Output directory (default: ./output)")
    parser.add_argument("--layeredfs", action="store_true", help="Also generate Luma3DS LayeredFS folder")
    parser.add_argument("--no-cia", action="store_true", help="Skip CIA build (only output romfs / LayeredFS)")
    args = parser.parse_args()

    xdelta_bin = shutil.which("xdelta3")
    if not xdelta_bin:
        print("ERROR: xdelta3 not found in PATH. Install xdelta3 first.", file=sys.stderr)
        sys.exit(1)

    in_path = Path(args.input).resolve()
    if not in_path.is_dir():
        print(f"ERROR: 请提供正版 UNDERTALE 游戏目录（不支持单独传入文件）: {in_path}", file=sys.stderr)
        sys.exit(1)
    pc_dir = in_path
    pc_data = in_path / "data.win"

    if not pc_data.exists():
        print(f"ERROR: data.win not found at {pc_data}", file=sys.stderr)
        sys.exit(1)

    digest = sha256_file(pc_data)
    if digest != EXPECTED_PC_SHA256:
        print(f"WARNING: data.win SHA256 ({digest}) differs from Steam v1.08 ({EXPECTED_PC_SHA256}).")

    out_dir = Path(args.output).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = Path(tmp)
        ds_data = tmp_dir / "3ds_ds.data.win"
        cn_data_dir = tmp_dir / "cn_in"
        cn_data_dir.mkdir()
        cn_data = cn_data_dir / "data.win"

        print("[1/4] Applying 3DS dual-screen patch (xdelta3)...")
        subprocess.run(
            [xdelta_bin, "-d", "-f", "-s", str(pc_data), str(PATCHES_DIR / "pc_to_3ds_ds.xdelta"), str(ds_data)],
            check=True,
        )

        print("[2/4] Injecting Simplified Chinese text, Fusion Pixel fonts & battle buttons...")
        patch_data_win(ds_data, cn_data)

        # Collect PC music (.ogg/.wav) from both pc_dir/mus/ and pc_dir root (Steam layout)
        music_sources = []
        if (pc_dir / "mus").is_dir():
            for f in sorted((pc_dir / "mus").iterdir()):
                if f.is_file() and f.suffix.lower() in (".ogg", ".wav"):
                    music_sources.append(f)
        for f in sorted(pc_dir.iterdir()):
            if f.is_file() and f.suffix.lower() in (".ogg", ".wav"):
                music_sources.append(f)
        has_mus = bool(music_sources)
        if has_mus:
            mus_dst = cn_data_dir / "mus"
            mus_dst.mkdir(parents=True, exist_ok=True)
            for mf in music_sources:
                shutil.copy2(mf, mus_dst / mf.name)

        print("[3/4] Compiling 3DS assets via cinnamon-preprocessor...")
        romfs_dir = tmp_dir / "romfs"
        preproc_cmd = [str(require_tool("cinnamon-preprocessor")), str(cn_data_dir if has_mus else cn_data), "--target", "3ds", "-o", str(romfs_dir)]
        if has_mus:
            preproc_cmd.append("--music-adpcm")
        subprocess.run(preproc_cmd, check=True)

        # Copy 3DS runtime graphics and remove unused PC leftover files
        (romfs_dir / "gfx").mkdir(exist_ok=True)
        shutil.copy2(RUNTIME_DIR / "debugTinyFont.t3x", romfs_dir / "gfx" / "debugTinyFont.t3x")
        shutil.copy2(RUNTIME_DIR / "loadingDog.t3x", romfs_dir / "gfx" / "loadingDog.t3x")
        for unused_name in ("credits.txt", "options.ini", "splash.png"):
            unused_p = romfs_dir / unused_name
            if unused_p.exists():
                unused_p.unlink()

        if args.layeredfs or args.no_cia:
            lfs_romfs = out_dir / "luma" / "titles" / TITLE_ID / "romfs"
            if lfs_romfs.exists():
                shutil.rmtree(lfs_romfs)
            lfs_romfs.parent.mkdir(parents=True, exist_ok=True)
            shutil.copytree(romfs_dir, lfs_romfs)
            print(f"LayeredFS output: {out_dir / 'luma'}")

        if not args.no_cia:
            print("[4/4] Packaging UNDERTALE_CN.cia via 3dstool & makerom...")
            exefs_dir = tmp_dir / "exefs"
            exefs_dir.mkdir()
            shutil.copy2(RUNTIME_DIR / "code.bin", exefs_dir / "code.bin")
            shutil.copy2(RUNTIME_DIR / "icon.icn", exefs_dir / "icon.icn")
            shutil.copy2(RUNTIME_DIR / "banner.bnr", exefs_dir / "banner.bnr")

            exefs_bin = tmp_dir / "exefs.bin"
            romfs_bin = tmp_dir / "romfs.bin"
            cxi_bin = tmp_dir / "undertale_cn.cxi"
            cia_out = out_dir / "UNDERTALE_CN.cia"

            subprocess.run([str(require_tool("3dstool")), "-cvtf", "exefs", str(exefs_bin), "--header", str(RUNTIME_DIR / "exefs_hdr.bin"), "--exefs-dir", str(exefs_dir)], check=True)
            subprocess.run([str(require_tool("3dstool")), "-cvtf", "romfs", str(romfs_bin), "--romfs-dir", str(romfs_dir)], check=True)
            subprocess.run([
                str(require_tool("3dstool")), "-cvtf", "cxi", str(cxi_bin),
                "--header", str(RUNTIME_DIR / "ncch.bin"),
                "--exh", str(RUNTIME_DIR / "exh.bin"),
                "--logo", str(RUNTIME_DIR / "logo.bin"),
                "--exefs", str(exefs_bin),
                "--romfs", str(romfs_bin),
                "--not-encrypt",
            ], check=True)
            subprocess.run([str(require_tool("makerom")), "-ignoresign", "-f", "cia", "-o", str(cia_out), "-i", f"{cxi_bin}:0:0", "-ver", str(TITLE_VERSION)], check=True)
            print(f"SUCCESS: {cia_out} ({cia_out.stat().st_size // (1024*1024)} MiB)")


if __name__ == "__main__":
    main()
