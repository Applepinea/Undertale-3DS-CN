#include "patcher_core.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

inline uint16_t rd_u16(const std::vector<uint8_t>& b, size_t off) {
    return uint16_t(b[off]) | (uint16_t(b[off + 1]) << 8);
}

inline uint32_t rd_u32(const std::vector<uint8_t>& b, size_t off) {
    return uint32_t(b[off]) | (uint32_t(b[off + 1]) << 8) |
           (uint32_t(b[off + 2]) << 16) | (uint32_t(b[off + 3]) << 24);
}

inline int32_t rd_i32(const std::vector<uint8_t>& b, size_t off) {
    return static_cast<int32_t>(rd_u32(b, off));
}

inline void wr_u16(std::vector<uint8_t>& b, size_t off, uint16_t v) {
    b[off] = uint8_t(v & 0xFF);
    b[off + 1] = uint8_t((v >> 8) & 0xFF);
}

inline void wr_u32(std::vector<uint8_t>& b, size_t off, uint32_t v) {
    b[off] = uint8_t(v & 0xFF);
    b[off + 1] = uint8_t((v >> 8) & 0xFF);
    b[off + 2] = uint8_t((v >> 16) & 0xFF);
    b[off + 3] = uint8_t((v >> 24) & 0xFF);
}

inline void push_u16(std::vector<uint8_t>& b, uint16_t v) {
    b.push_back(uint8_t(v & 0xFF));
    b.push_back(uint8_t((v >> 8) & 0xFF));
}

inline void push_i16(std::vector<uint8_t>& b, int16_t v) {
    push_u16(b, static_cast<uint16_t>(v));
}

inline void push_u32(std::vector<uint8_t>& b, uint32_t v) {
    b.push_back(uint8_t(v & 0xFF));
    b.push_back(uint8_t((v >> 8) & 0xFF));
    b.push_back(uint8_t((v >> 16) & 0xFF));
    b.push_back(uint8_t((v >> 24) & 0xFF));
}

inline uint32_t float_to_u32(float f) {
    uint32_t u = 0;
    std::memcpy(&u, &f, 4);
    return u;
}

bool read_file_bytes(const std::string& path, std::vector<uint8_t>& out, std::string& err) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) {
        err = "无法打开文件: " + path;
        return false;
    }
    auto sz = ifs.tellg();
    ifs.seekg(0, std::ios::beg);
    out.resize(static_cast<size_t>(sz));
    if (sz > 0 && !ifs.read(reinterpret_cast<char*>(out.data()), sz)) {
        err = "读取文件失败: " + path;
        return false;
    }
    return true;
}

bool write_file_bytes(const std::string& path, const std::vector<uint8_t>& data, std::string& err) {
    std::ofstream ofs(path, std::ios::binary);
    if (!ofs) {
        err = "无法写入文件: " + path;
        return false;
    }
    if (!data.empty() && !ofs.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()))) {
        err = "写入文件失败: " + path;
        return false;
    }
    return true;
}

// --- Minimal JSON helpers ---
struct JsonCursor {
    const std::string& s;
    size_t pos = 0;

    void skip_ws() {
        while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n')) {
            ++pos;
        }
    }

    bool expect(char c) {
        skip_ws();
        if (pos < s.size() && s[pos] == c) {
            ++pos;
            return true;
        }
        return false;
    }

    static void append_utf8(std::string& out, uint32_t cp) {
        if (cp <= 0x7F) {
            out.push_back(char(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(char(0xC0 | (cp >> 6)));
            out.push_back(char(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(char(0xE0 | (cp >> 12)));
            out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(char(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(char(0xF0 | (cp >> 18)));
            out.push_back(char(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(char(0x80 | (cp & 0x3F)));
        }
    }

    bool parse_hex4(uint32_t& val) {
        if (pos + 4 > s.size()) return false;
        val = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s[pos++];
            val <<= 4;
            if (c >= '0' && c <= '9') val |= (c - '0');
            else if (c >= 'a' && c <= 'f') val |= (c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') val |= (c - 'A' + 10);
            else return false;
        }
        return true;
    }

    bool parse_string(std::string& out) {
        skip_ws();
        if (pos >= s.size() || s[pos] != '"') return false;
        ++pos;
        out.clear();
        while (pos < s.size()) {
            char c = s[pos++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos >= s.size()) return false;
                char e = s[pos++];
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        uint32_t u1 = 0;
                        if (!parse_hex4(u1)) return false;
                        if (u1 >= 0xD800 && u1 <= 0xDBFF && pos + 2 <= s.size() && s[pos] == '\\' && s[pos + 1] == 'u') {
                            pos += 2;
                            uint32_t u2 = 0;
                            if (!parse_hex4(u2)) return false;
                            uint32_t cp = 0x10000 + (((u1 - 0xD800) << 10) | (u2 - 0xDC00));
                            append_utf8(out, cp);
                        } else {
                            append_utf8(out, u1);
                        }
                        break;
                    }
                    default: out.push_back(e); break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parse_number(double& out) {
        skip_ws();
        size_t start = pos;
        if (pos < s.size() && (s[pos] == '-' || s[pos] == '+')) ++pos;
        while (pos < s.size() && (std::isdigit(static_cast<unsigned char>(s[pos])) || s[pos] == '.' || s[pos] == 'e' || s[pos] == 'E' || s[pos] == '-' || s[pos] == '+')) {
            ++pos;
        }
        if (pos == start) return false;
        try {
            out = std::stod(s.substr(start, pos - start));
            return true;
        } catch (...) {
            return false;
        }
    }
};

bool load_translations(const std::string& path, std::vector<std::pair<uint32_t, std::string>>& out, std::string& err) {
    std::vector<uint8_t> raw;
    if (!read_file_bytes(path, raw, err)) return false;
    std::string text(reinterpret_cast<const char*>(raw.data()), raw.size());
    JsonCursor cur{text, 0};
    if (!cur.expect('{')) {
        err = "zh_hans.json 格式错误";
        return false;
    }
    cur.skip_ws();
    if (cur.pos < text.size() && text[cur.pos] == '}') {
        ++cur.pos;
        return true;
    }
    while (true) {
        std::string key, val;
        if (!cur.parse_string(key) || !cur.expect(':') || !cur.parse_string(val)) {
            err = "解析 zh_hans.json 失败";
            return false;
        }
        out.emplace_back(static_cast<uint32_t>(std::stoul(key)), std::move(val));
        cur.skip_ws();
        if (cur.pos < text.size() && text[cur.pos] == ',') {
            ++cur.pos;
            continue;
        }
        if (cur.expect('}')) break;
        err = "zh_hans.json 语法错误";
        return false;
    }
    return true;
}

struct GlyphRecord {
    uint32_t ch;
    uint16_t x, y, w, h, shift;
    int16_t off_x;
};

struct FontSheetOut {
    int w = 0;
    int h = 0;
    std::vector<uint8_t> png_bytes;
    std::vector<GlyphRecord> records;
    uint32_t sx_val = 0;
    uint32_t sy_val = 0;
};

struct FontPackGlyph {
    uint32_t ch = 0;
    uint16_t x = 0, y = 0, w = 0, h = 0, shift = 0;
    int16_t off_x = 0;
};

struct FontPackEntry {
    int index = 0;
    std::string png_name;
    int width = 0;
    int height = 0;
    uint32_t em_size = 0;
    uint32_t bold = 0;
    uint32_t italic = 0;
    uint32_t range_start = 0;
    uint32_t range_end = 0;
    uint32_t sx_val = 0;
    uint32_t sy_val = 0;
    std::vector<uint8_t> png_bytes;
    std::vector<FontPackGlyph> glyphs;
};

bool load_font_pack(const std::string& metadata_path,
                    const std::string& fonts_dir,
                    std::vector<FontPackEntry>& out,
                    std::string& err) {
    std::vector<uint8_t> raw;
    if (!read_file_bytes(metadata_path, raw, err)) return false;
    std::string text(reinterpret_cast<const char*>(raw.data()), raw.size());
    JsonCursor cur{text, 0};
    if (!cur.expect('{')) {
        err = "font_metadata.json 格式错误";
        return false;
    }
    cur.skip_ws();
    if (cur.pos < text.size() && text[cur.pos] == '}') {
        ++cur.pos;
        return true;
    }
    const char* current_field = "";
    auto read_u32 = [&](uint32_t& dst) {
        cur.skip_ws();
        size_t begin = cur.pos;
        if (cur.pos < text.size() && !std::isdigit(static_cast<unsigned char>(text[cur.pos]))) {
            err = std::string("解析 font_metadata.json 数字字段失败: ") + current_field + " at " + std::to_string(cur.pos) + " [" + text.substr(cur.pos, 40) + "]";
            return false;
        }
        while (cur.pos < text.size() && std::isdigit(static_cast<unsigned char>(text[cur.pos]))) {
            ++cur.pos;
        }
        if (cur.pos == begin) {
            err = std::string("解析 font_metadata.json 数字字段失败: ") + current_field;
            return false;
        }
        dst = static_cast<uint32_t>(std::stoul(text.substr(begin, cur.pos - begin)));
        return true;
    };
    auto read_float_bits = [&](uint32_t& dst) {
        double v = 0;
        if (!cur.parse_number(v)) {
            err = "解析 font_metadata.json 浮点字段失败";
            return false;
        }
        dst = float_to_u32(static_cast<float>(v));
        return true;
    };
    auto read_i16 = [&](int16_t& dst) {
        double v = 0;
        if (!cur.parse_number(v)) {
            err = "解析 font_metadata.json glyph 字段失败";
            return false;
        }
        dst = static_cast<int16_t>(static_cast<int>(v));
        return true;
    };
    while (true) {
        std::string key;
        if (!cur.parse_string(key) || !cur.expect(':')) {
            err = "解析 font_metadata.json 字体项失败";
            return false;
        }
        FontPackEntry entry;
        entry.index = std::stoi(key);
        if (!cur.expect('{')) {
            err = "font_metadata.json 字体项不是对象";
            return false;
        }
        while (true) {
            std::string field;
            if (!cur.parse_string(field) || !cur.expect(':')) {
                err = "解析 font_metadata.json 字段失败";
                return false;
            }
            current_field = field.c_str();
            if (field == "png") {
                if (!cur.parse_string(entry.png_name)) return false;
            } else if (field == "width") {
                uint32_t v = 0;
                if (!read_u32(v)) return false;
                entry.width = static_cast<int>(v);
            } else if (field == "height") {
                uint32_t v = 0;
                if (!read_u32(v)) return false;
                entry.height = static_cast<int>(v);
            } else if (field == "em_size") {
                if (!read_u32(entry.em_size)) return false;
            } else if (field == "bold") {
                if (!read_u32(entry.bold)) return false;
            } else if (field == "italic") {
                if (!read_u32(entry.italic)) return false;
            } else if (field == "range_start") {
                if (!read_u32(entry.range_start)) return false;
            } else if (field == "range_end") {
                if (!read_u32(entry.range_end)) return false;
            } else if (field == "scale_x") {
                if (!read_float_bits(entry.sx_val)) return false;
            } else if (field == "scale_y") {
                if (!read_float_bits(entry.sy_val)) return false;
            } else if (field == "glyphs") {
                if (!cur.expect('[')) return false;
                cur.skip_ws();
                if (cur.pos < text.size() && text[cur.pos] == ']') {
                    ++cur.pos;
                } else {
                    while (true) {
                        if (!cur.expect('[')) {
                            err = "font_metadata.json glyph 不是数组";
                            return false;
                        }
                        FontPackGlyph g;
                        uint32_t v = 0;
                        // Glyph records are comma-separated; consume each comma
                        // before reading the next field. off_x may be negative.
                        auto need_comma = [&]() -> bool {
                            cur.skip_ws();
                            if (cur.pos < text.size() && text[cur.pos] == ',') { ++cur.pos; return true; }
                            return false;
                        };
                        if (!read_u32(v)) return false; g.ch = v;
                        if (!need_comma()) return false;
                        if (!read_u32(v)) return false; g.x = static_cast<uint16_t>(v);
                        if (!need_comma()) return false;
                        if (!read_u32(v)) return false; g.y = static_cast<uint16_t>(v);
                        if (!need_comma()) return false;
                        if (!read_u32(v)) return false; g.w = static_cast<uint16_t>(v);
                        if (!need_comma()) return false;
                        if (!read_u32(v)) return false; g.h = static_cast<uint16_t>(v);
                        if (!need_comma()) return false;
                        if (!read_u32(v)) return false; g.shift = static_cast<uint16_t>(v);
                        if (!need_comma()) return false;
                        if (!read_i16(g.off_x)) return false;
                        if (!cur.expect(']')) return false;
                        entry.glyphs.push_back(g);
                        cur.skip_ws();
                        if (cur.pos < text.size() && text[cur.pos] == ',') {
                            ++cur.pos;
                            continue;
                        }
                        if (!cur.expect(']')) return false;
                        break;
                    }
                }
            } else if (field == "txtr_index" || field == "sha256" || field == "size" || field == "glyph_count") {
                if (field == "txtr_index" || field == "size" || field == "glyph_count") {
                    uint32_t ignored = 0;
                    if (!read_u32(ignored)) return false;
                } else {
                    std::string ignored;
                    if (!cur.parse_string(ignored)) return false;
                }
            } else {
                err = "未知 font_metadata 字段: " + field;
                return false;
            }
            cur.skip_ws();
            if (cur.pos < text.size() && text[cur.pos] == ',') {
                ++cur.pos;
                continue;
            }
            if (!cur.expect('}')) return false;
            break;
        }
        std::string png_path = fonts_dir + "/" + entry.png_name;
        if (!read_file_bytes(png_path, entry.png_bytes, err)) return false;
        out.push_back(std::move(entry));
        cur.skip_ws();
        if (cur.pos < text.size() && text[cur.pos] == ',') {
            ++cur.pos;
            continue;
        }
        if (cur.expect('}')) break;
        err = "font_metadata.json 语法错误";
        return false;
    }
    return true;
}

struct TpagRect {
    uint16_t sx, sy, sw, sh, tx, ty, tw, th, bw, bh, stid;
};

TpagRect read_tpag(const std::vector<uint8_t>& d, size_t off) {
    TpagRect r{};
    r.sx = rd_u16(d, off + 0);
    r.sy = rd_u16(d, off + 2);
    r.sw = rd_u16(d, off + 4);
    r.sh = rd_u16(d, off + 6);
    r.tx = rd_u16(d, off + 8);
    r.ty = rd_u16(d, off + 10);
    r.tw = rd_u16(d, off + 12);
    r.th = rd_u16(d, off + 14);
    r.bw = rd_u16(d, off + 16);
    r.bh = rd_u16(d, off + 18);
    r.stid = rd_u16(d, off + 20);
    return r;
}

void write_tpag(std::vector<uint8_t>& d, size_t off, const TpagRect& r) {
    wr_u16(d, off + 0, r.sx);
    wr_u16(d, off + 2, r.sy);
    wr_u16(d, off + 4, r.sw);
    wr_u16(d, off + 6, r.sh);
    wr_u16(d, off + 8, r.tx);
    wr_u16(d, off + 10, r.ty);
    wr_u16(d, off + 12, r.tw);
    wr_u16(d, off + 14, r.th);
    wr_u16(d, off + 16, r.bw);
    wr_u16(d, off + 18, r.bh);
    wr_u16(d, off + 20, r.stid);
}

} // namespace

bool patch_3ds_data_win(const PatchPaths& paths,
                       const LogCallback& log_cb,
                       std::string& err_msg) {
    auto log = [&](const std::string& m) {
        if (log_cb) log_cb(m);
    };

    std::vector<uint8_t> d_en;
    if (!read_file_bytes(paths.ds_data_win, d_en, err_msg)) return false;

    if (d_en.size() < 16 || std::memcmp(d_en.data(), "FORM", 4) != 0) {
        err_msg = "无效的 data.win (缺少 FORM 头)";
        return false;
    }

    struct ChunkSpan { uint32_t off; uint32_t sz; };
    std::unordered_map<std::string, ChunkSpan> cmap;
    size_t pos = 8;
    while (pos + 8 <= d_en.size()) {
        std::string tag(reinterpret_cast<const char*>(d_en.data() + pos), 4);
        uint32_t sz = rd_u32(d_en, pos + 4);
        cmap[tag] = ChunkSpan{uint32_t(pos + 8), sz};
        pos += 8 + sz;
    }

    const char* req_chunks[] = {"GEN8","OPTN","LANG","SOND","AGRP","SPRT","BGND","PATH","SCPT","FONT","OBJT","ROOM","TPAG","TGIN","CODE","VARI","FUNC","STRG","TXTR","AUDO"};
    for (const char* rc : req_chunks) {
        if (!cmap.count(rc)) {
            err_msg = std::string("data.win 缺少区块: ") + rc;
            return false;
        }
    }

    std::vector<std::pair<uint32_t, std::string>> trans_map;
    if (!load_translations(paths.zh_hans_json, trans_map, err_msg)) return false;

    // The reference v10 build ships pre-rendered font atlases; consume them verbatim.
    std::vector<FontPackEntry> font_pack;
    if (!load_font_pack(paths.font_metadata_json, paths.fonts_dir, font_pack, err_msg)) return false;
    std::map<int, const FontPackEntry*> pack_by_index;
    for (const auto& e : font_pack) pack_by_index[e.index] = &e;

    log("加载参考版字库贴图 (fonts/tieba)...");
    const int en_font_indices[6] = {1, 2, 4, 5, 8, 9};
    uint32_t f_off = cmap["FONT"].off;
    uint32_t f_sz = cmap["FONT"].sz;
    uint32_t f_cnt = rd_u32(d_en, f_off);
    std::vector<uint32_t> en_font_ptrs(f_cnt);
    for (uint32_t i = 0; i < f_cnt; ++i) {
        en_font_ptrs[i] = rd_u32(d_en, f_off + 4 + i * 4);
    }

    uint32_t txtr_off = cmap["TXTR"].off;
    uint32_t txtr_sz = cmap["TXTR"].sz;
    uint32_t en_txtr_cnt = rd_u32(d_en, txtr_off);

    std::vector<FontSheetOut> font_outputs;
    font_outputs.reserve(6);
    for (int fi : en_font_indices) {
        auto it = pack_by_index.find(fi);
        if (it == pack_by_index.end()) {
            err_msg = "font_metadata.json 缺少字体 " + std::to_string(fi);
            return false;
        }
        const FontPackEntry& e = *it->second;
        FontSheetOut fo;
        fo.w = e.width;
        fo.h = e.height;
        fo.png_bytes = e.png_bytes;
        fo.sx_val = e.sx_val;
        fo.sy_val = e.sy_val;
        fo.records.reserve(e.glyphs.size());
        for (const auto& g : e.glyphs) {
            fo.records.push_back(GlyphRecord{
                g.ch,
                static_cast<uint16_t>(g.x),
                static_cast<uint16_t>(g.y),
                static_cast<uint16_t>(g.w),
                static_cast<uint16_t>(g.h),
                static_cast<uint16_t>(g.shift),
                g.off_x,
            });
        }
        font_outputs.push_back(std::move(fo));
    }

    // v10 has exactly six added TXTR entries (88..93); no battle-button atlas.
    std::vector<std::vector<uint8_t>> extra_pngs;
    extra_pngs.reserve(6);
    for (const auto& fo : font_outputs) extra_pngs.push_back(fo.png_bytes);
    log("使用 " + std::to_string(extra_pngs.size()) + " 张参考版字库贴图。");

    // Update FONT TPAGs in-place
    for (int k = 0; k < 6; ++k) {
        int fi = en_font_indices[k];
        uint32_t tp_off = rd_u32(d_en, en_font_ptrs[fi] + 28);
        uint16_t w = static_cast<uint16_t>(font_outputs[k].w);
        uint16_t h = static_cast<uint16_t>(font_outputs[k].h);
        TpagRect nr{0, 0, w, h, 0, 0, w, h, w, h, static_cast<uint16_t>(en_txtr_cnt + k)};
        write_tpag(d_en, tp_off, nr);
    }

    uint32_t tpag_off = cmap["TPAG"].off;
    uint32_t tpag_sz = cmap["TPAG"].sz;
    (void)tpag_sz;

    // Build extra_font_blob
    std::vector<uint8_t> extra_font_blob;
    uint32_t font_pad_start = (4 - (f_sz % 4)) % 4;
    extra_font_blob.resize(font_pad_start, 0);
    uint32_t extra_font_base = f_off + f_sz;

    for (int k = 0; k < 6; ++k) {
        int fi = en_font_indices[k];
        uint32_t en_fp = en_font_ptrs[fi];
        const auto& fo = font_outputs[k];
        const auto& pack = *pack_by_index.at(fi);
        uint32_t glyph_cnt = static_cast<uint32_t>(fo.records.size());

        uint32_t new_fp = extra_font_base + static_cast<uint32_t>(extra_font_blob.size());
        wr_u32(d_en, f_off + 4 + fi * 4, new_fp);

        // Reference v10 FONT header: original field0/1, em/bold/italic/range,
        // original field7 (TPAG pointer), float scale bits, 0, glyph count.
        push_u32(extra_font_blob, rd_u32(d_en, en_fp + 0));
        push_u32(extra_font_blob, rd_u32(d_en, en_fp + 4));
        push_u32(extra_font_blob, pack.em_size);
        push_u32(extra_font_blob, pack.bold);
        push_u32(extra_font_blob, pack.italic);
        push_u32(extra_font_blob, pack.range_start);
        push_u32(extra_font_blob, pack.range_end);
        push_u32(extra_font_blob, rd_u32(d_en, en_fp + 28));
        push_u32(extra_font_blob, fo.sx_val);
        push_u32(extra_font_blob, fo.sy_val);
        push_u32(extra_font_blob, 0);
        push_u32(extra_font_blob, glyph_cnt);

        size_t glyph_ptrs_pos = extra_font_blob.size();
        extra_font_blob.resize(glyph_ptrs_pos + glyph_cnt * 4, 0);
        for (uint32_t gi = 0; gi < glyph_cnt; ++gi) {
            const auto& r = fo.records[gi];
            uint32_t g_off = extra_font_base + static_cast<uint32_t>(extra_font_blob.size());
            wr_u32(extra_font_blob, glyph_ptrs_pos + gi * 4, g_off);
            push_u16(extra_font_blob, static_cast<uint16_t>(r.ch));
            push_u16(extra_font_blob, r.x);
            push_u16(extra_font_blob, r.y);
            push_u16(extra_font_blob, r.w);
            push_u16(extra_font_blob, r.h);
            push_u16(extra_font_blob, r.shift);
            push_i16(extra_font_blob, r.off_x);
            push_u16(extra_font_blob, 0);
        }
    }

    while ((f_off + f_sz + extra_font_blob.size()) % 16 != 0) {
        extra_font_blob.push_back(0);
    }
    uint32_t delta_font = static_cast<uint32_t>(extra_font_blob.size());

    // Shift pointers >= shift_threshold across GEN8..FUNC
    uint32_t strg_off = cmap["STRG"].off;
    uint32_t strg_sz = cmap["STRG"].sz;
    uint32_t shift_threshold = f_off + f_sz;
    std::unordered_set<uint32_t> ptrs_to_shift;

    auto mark_if_ge = [&](uint32_t off) {
        if (rd_u32(d_en, off) >= shift_threshold) ptrs_to_shift.insert(off);
    };
    auto mark_ptr_list = [&](uint32_t list_off) -> std::vector<uint32_t> {
        uint32_t cnt = rd_u32(d_en, list_off);
        std::vector<uint32_t> res(cnt);
        for (uint32_t i = 0; i < cnt; ++i) {
            uint32_t po = list_off + 4 + i * 4;
            uint32_t v = rd_u32(d_en, po);
            if (v >= shift_threshold) ptrs_to_shift.insert(po);
            res[i] = v;
        }
        return res;
    };

    uint32_t gen8_off = cmap["GEN8"].off;
    for (uint32_t d_o : {4u, 8u, 40u, 100u}) mark_if_ge(gen8_off + d_o);

    uint32_t optn_off = cmap["OPTN"].off, optn_sz = cmap["OPTN"].sz;
    uint32_t strg_cnt_orig = rd_u32(d_en, strg_off);
    std::unordered_set<uint32_t> valid_strg_orig;
    valid_strg_orig.reserve(strg_cnt_orig);
    for (uint32_t i = 0; i < strg_cnt_orig; ++i) {
        valid_strg_orig.insert(rd_u32(d_en, strg_off + 4 + i * 4) + 4);
    }
    for (uint32_t o = optn_off; o < optn_off + optn_sz; o += 4) {
        if (valid_strg_orig.count(rd_u32(d_en, o))) ptrs_to_shift.insert(o);
    }
    uint32_t lang_off = cmap["LANG"].off, lang_sz = cmap["LANG"].sz;
    for (uint32_t o = lang_off; o < lang_off + lang_sz; o += 4) {
        if (valid_strg_orig.count(rd_u32(d_en, o))) ptrs_to_shift.insert(o);
    }

    for (uint32_t p : mark_ptr_list(cmap["SOND"].off)) {
        if (p) { mark_if_ge(p); mark_if_ge(p + 12); mark_if_ge(p + 16); }
    }
    for (uint32_t p : mark_ptr_list(cmap["AGRP"].off)) {
        if (p) mark_if_ge(p);
    }
    for (uint32_t p : mark_ptr_list(cmap["SPRT"].off)) {
        if (!p) continue;
        mark_if_ge(p);
        int32_t chk = rd_i32(d_en, p + 56);
        uint32_t pos_s = p + 60;
        if (chk == -1) {
            uint32_t sver = rd_u32(d_en, pos_s);
            pos_s += 16;
            if (sver >= 2) pos_s += 4;
            if (sver >= 3) pos_s += 4;
            chk = rd_i32(d_en, pos_s);
            pos_s += 4;
        }
        for (int32_t j = 0; j < chk; ++j) mark_if_ge(pos_s + uint32_t(j) * 4);
    }
    for (uint32_t p : mark_ptr_list(cmap["BGND"].off)) {
        if (p) { mark_if_ge(p); mark_if_ge(p + 16); }
    }
    for (uint32_t p : mark_ptr_list(cmap["PATH"].off)) {
        if (p) mark_if_ge(p);
    }
    for (uint32_t p : mark_ptr_list(cmap["SCPT"].off)) {
        if (p) mark_if_ge(p);
    }
    for (uint32_t i = 0; i < f_cnt; ++i) {
        uint32_t p = rd_u32(d_en, f_off + 4 + i * 4);
        if (p && p < f_off + f_sz) { mark_if_ge(p); mark_if_ge(p + 4); mark_if_ge(p + 28); }
    }
    for (uint32_t p : mark_ptr_list(cmap["OBJT"].off)) {
        if (!p) continue;
        mark_if_ge(p);
        uint32_t vcnt = rd_u32(d_en, p + 64);
        uint32_t ev_off = p + 64 + 4 + 12 + vcnt * 8;
        for (uint32_t sp_ev : mark_ptr_list(ev_off)) {
            for (uint32_t ap_ev : mark_ptr_list(sp_ev)) {
                for (uint32_t actp : mark_ptr_list(ap_ev + 4)) {
                    mark_if_ge(actp + 28);
                }
            }
        }
    }
    for (uint32_t p : mark_ptr_list(cmap["ROOM"].off)) {
        if (!p) continue;
        mark_if_ge(p); mark_if_ge(p + 4);
        for (uint32_t sub_off : {p + 40, p + 44, p + 48, p + 52, p + 88}) {
            mark_if_ge(sub_off);
            uint32_t lp = rd_u32(d_en, sub_off);
            if (lp) {
                auto ptrs = mark_ptr_list(lp);
                if (sub_off == p + 88) {
                    for (uint32_t lay_p : ptrs) {
                        mark_if_ge(lay_p);
                        uint32_t ltype = rd_u32(d_en, lay_p + 8);
                        if (ltype == 3) {
                            mark_if_ge(lay_p + 36);
                            mark_if_ge(lay_p + 40);
                            uint32_t tp1 = rd_u32(d_en, lay_p + 36);
                            if (tp1) mark_ptr_list(tp1);
                            uint32_t sp1 = rd_u32(d_en, lay_p + 40);
                            if (sp1) {
                                for (uint32_t sinst : mark_ptr_list(sp1)) mark_if_ge(sinst);
                            }
                        }
                    }
                }
            }
        }
    }

    mark_ptr_list(tpag_off);
    uint32_t tgin_off = cmap["TGIN"].off;
    for (uint32_t p : mark_ptr_list(tgin_off + 4)) {
        mark_if_ge(p);
        for (uint32_t j = 0; j < 5; ++j) mark_if_ge(p + 4 + j * 4);
    }
    for (uint32_t p : mark_ptr_list(cmap["CODE"].off)) {
        if (p) mark_if_ge(p);
    }
    uint32_t vari_off = cmap["VARI"].off, vari_sz = cmap["VARI"].sz;
    for (uint32_t i = 0; i < (vari_sz - 12) / 20; ++i) {
        mark_if_ge(vari_off + 12 + i * 20);
        if (rd_u32(d_en, vari_off + 12 + i * 20 + 12) > 0) {
            mark_if_ge(vari_off + 12 + i * 20 + 16);
        }
    }
    uint32_t func_off = cmap["FUNC"].off;
    uint32_t fcnt = rd_u32(d_en, func_off);
    for (uint32_t i = 0; i < fcnt; ++i) {
        mark_if_ge(func_off + 4 + i * 12);
        if (rd_u32(d_en, func_off + 4 + i * 12 + 4) > 0) {
            mark_if_ge(func_off + 4 + i * 12 + 8);
        }
    }
    uint32_t l_pos = func_off + 4 + fcnt * 12;
    uint32_t lcnt = rd_u32(d_en, l_pos);
    l_pos += 4;
    for (uint32_t i = 0; i < lcnt; ++i) {
        uint32_t sub_cnt = rd_u32(d_en, l_pos);
        mark_if_ge(l_pos + 4);
        l_pos += 8;
        for (uint32_t j = 0; j < sub_cnt; ++j) {
            mark_if_ge(l_pos + 4);
            l_pos += 8;
        }
    }

    for (uint32_t off : ptrs_to_shift) {
        wr_u32(d_en, off, rd_u32(d_en, off) + delta_font);
    }

    size_t pos_ef = font_pad_start;
    for (int k = 0; k < 6; ++k) {
        for (uint32_t fdelta : {0u, 4u, 28u}) {
            uint32_t v = rd_u32(extra_font_blob, pos_ef + fdelta);
            if (v >= shift_threshold) wr_u32(extra_font_blob, pos_ef + fdelta, v + delta_font);
        }
        uint32_t gcnt = rd_u32(extra_font_blob, pos_ef + 44);
        pos_ef += 48 + gcnt * 4 + gcnt * 16;
    }

    wr_u32(d_en, f_off - 4, f_sz + delta_font);

    log("注入 " + std::to_string(trans_map.size()) + " 条简体中文文本并重排指针...");
    uint32_t new_strg_off = strg_off + delta_font;
    std::vector<uint8_t> orig_strg_bytes(d_en.begin() + strg_off, d_en.begin() + strg_off + strg_sz);
    for (uint32_t i = 0; i < strg_cnt_orig; ++i) {
        uint32_t p = rd_u32(orig_strg_bytes, 4 + i * 4);
        wr_u32(orig_strg_bytes, 4 + i * 4, p + delta_font);
    }
    for (const auto& kv : trans_map) {
        uint32_t idx = kv.first;
        const std::string& cn_text = kv.second;
        uint32_t new_ptr = new_strg_off + static_cast<uint32_t>(orig_strg_bytes.size());
        push_u32(orig_strg_bytes, static_cast<uint32_t>(cn_text.size()));
        orig_strg_bytes.insert(orig_strg_bytes.end(), cn_text.begin(), cn_text.end());
        orig_strg_bytes.push_back(0);
        while (orig_strg_bytes.size() % 4 != 0) orig_strg_bytes.push_back(0);
        wr_u32(orig_strg_bytes, 4 + idx * 4, new_ptr);
    }
    uint32_t new_strg_sz = static_cast<uint32_t>(orig_strg_bytes.size());

    // Build new TXTR chunk
    uint32_t audo_off = cmap["AUDO"].off, audo_sz = cmap["AUDO"].sz;
    struct OrigTxtr { uint32_t s, m, ioff; };
    std::vector<OrigTxtr> orig_entries(en_txtr_cnt);
    uint32_t min_img_off = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < en_txtr_cnt; ++i) {
        uint32_t p = rd_u32(d_en, txtr_off + 4 + i * 4);
        orig_entries[i] = OrigTxtr{rd_u32(d_en, p), rd_u32(d_en, p + 4), rd_u32(d_en, p + 8)};
        min_img_off = std::min(min_img_off, orig_entries[i].ioff);
    }

    uint32_t new_txtr_cnt = en_txtr_cnt + static_cast<uint32_t>(extra_pngs.size());
    uint32_t header_size = 4 + new_txtr_cnt * 4 + new_txtr_cnt * 12;
    while (header_size % 16 != 0) ++header_size;

    uint32_t new_txtr_off = new_strg_off + new_strg_sz + 8;
    uint32_t new_min_img_off = new_txtr_off + header_size;
    int64_t img_shift = int64_t(new_min_img_off) - int64_t(min_img_off);

    std::vector<uint8_t> new_txtr_buf(header_size, 0);
    wr_u32(new_txtr_buf, 0, new_txtr_cnt);
    uint32_t entries_base = 4 + new_txtr_cnt * 4;
    for (uint32_t i = 0; i < en_txtr_cnt; ++i) {
        uint32_t e_off = entries_base + i * 12;
        wr_u32(new_txtr_buf, 4 + i * 4, new_txtr_off + e_off);
        wr_u32(new_txtr_buf, e_off + 0, orig_entries[i].s);
        wr_u32(new_txtr_buf, e_off + 4, orig_entries[i].m);
        wr_u32(new_txtr_buf, e_off + 8, static_cast<uint32_t>(int64_t(orig_entries[i].ioff) + img_shift));
    }

    new_txtr_buf.insert(new_txtr_buf.end(), d_en.begin() + min_img_off, d_en.begin() + txtr_off + txtr_sz);
    while (new_txtr_buf.size() % 4 != 0) new_txtr_buf.push_back(0);

    for (size_t k = 0; k < extra_pngs.size(); ++k) {
        uint32_t idx = en_txtr_cnt + static_cast<uint32_t>(k);
        uint32_t e_off = entries_base + idx * 12;
        wr_u32(new_txtr_buf, 4 + idx * 4, new_txtr_off + e_off);
        uint32_t ioff = new_txtr_off + static_cast<uint32_t>(new_txtr_buf.size());
        wr_u32(new_txtr_buf, e_off + 0, 0);
        wr_u32(new_txtr_buf, e_off + 4, 0);
        wr_u32(new_txtr_buf, e_off + 8, ioff);
        new_txtr_buf.insert(new_txtr_buf.end(), extra_pngs[k].begin(), extra_pngs[k].end());
        while (new_txtr_buf.size() % 4 != 0) new_txtr_buf.push_back(0);
    }

    uint32_t new_txtr_sz = static_cast<uint32_t>(new_txtr_buf.size());
    uint32_t new_audo_off = new_txtr_off + new_txtr_sz + 8;
    int64_t delta_audo = int64_t(new_audo_off) - int64_t(audo_off);

    std::vector<uint8_t> new_audo_buf(d_en.begin() + audo_off, d_en.begin() + audo_off + audo_sz);
    uint32_t audo_cnt = rd_u32(new_audo_buf, 0);
    for (uint32_t i = 0; i < audo_cnt; ++i) {
        uint32_t ap = rd_u32(new_audo_buf, 4 + i * 4);
        wr_u32(new_audo_buf, 4 + i * 4, static_cast<uint32_t>(int64_t(ap) + delta_audo));
    }

    std::vector<uint8_t> out;
    out.reserve(d_en.size() + extra_font_blob.size() + new_strg_sz + new_txtr_sz);
    out.insert(out.end(), d_en.begin(), d_en.begin() + f_off + f_sz);
    out.insert(out.end(), extra_font_blob.begin(), extra_font_blob.end());
    out.insert(out.end(), d_en.begin() + f_off + f_sz, d_en.begin() + strg_off - 8);
    out.insert(out.end(), {'S','T','R','G'});
    push_u32(out, new_strg_sz);
    out.insert(out.end(), orig_strg_bytes.begin(), orig_strg_bytes.end());
    out.insert(out.end(), {'T','X','T','R'});
    push_u32(out, new_txtr_sz);
    out.insert(out.end(), new_txtr_buf.begin(), new_txtr_buf.end());
    out.insert(out.end(), {'A','U','D','O'});
    push_u32(out, audo_sz);
    out.insert(out.end(), new_audo_buf.begin(), new_audo_buf.end());
    wr_u32(out, 4, static_cast<uint32_t>(out.size() - 8));

    if (!write_file_bytes(paths.out_data_win, out, err_msg)) return false;
    log("已输出本地化 data.win (" + std::to_string(out.size() / (1024 * 1024)) + " MiB)。");
    return true;
}
