#include "patcher_core.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

namespace {

inline uint16_t rd_u16(const std::vector<uint8_t>& b, size_t off) {
    return uint16_t(b[off]) | (uint16_t(b[off + 1]) << 8);
}

inline int16_t rd_i16(const std::vector<uint8_t>& b, size_t off) {
    return static_cast<int16_t>(rd_u16(b, off));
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

inline void wr_i16(std::vector<uint8_t>& b, size_t off, int16_t v) {
    wr_u16(b, off, static_cast<uint16_t>(v));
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

struct FontCharsetInfo {
    uint32_t em = 12;
    float sx = 1.0f;
    float sy = 1.0f;
    std::vector<uint32_t> codes;
};

bool load_font_charsets(const std::string& path, std::map<int, FontCharsetInfo>& out, std::string& err) {
    std::vector<uint8_t> raw;
    if (!read_file_bytes(path, raw, err)) return false;
    std::string text(reinterpret_cast<const char*>(raw.data()), raw.size());
    JsonCursor cur{text, 0};
    if (!cur.expect('{')) {
        err = "font_charsets.json 格式错误";
        return false;
    }
    while (true) {
        std::string fi_str;
        if (!cur.parse_string(fi_str) || !cur.expect(':') || !cur.expect('{')) {
            err = "解析 font_charsets.json 失败";
            return false;
        }
        FontCharsetInfo info;
        while (true) {
            std::string field;
            if (!cur.parse_string(field) || !cur.expect(':')) {
                err = "解析 font_charsets.json 字段失败";
                return false;
            }
            if (field == "em") {
                double v = 0;
                if (!cur.parse_number(v)) return false;
                info.em = static_cast<uint32_t>(v);
            } else if (field == "sx") {
                double v = 0;
                if (!cur.parse_number(v)) return false;
                info.sx = static_cast<float>(v);
            } else if (field == "sy") {
                double v = 0;
                if (!cur.parse_number(v)) return false;
                info.sy = static_cast<float>(v);
            } else if (field == "codes") {
                if (!cur.expect('[')) return false;
                cur.skip_ws();
                if (cur.pos < text.size() && text[cur.pos] == ']') {
                    ++cur.pos;
                } else {
                    while (true) {
                        double v = 0;
                        if (!cur.parse_number(v)) return false;
                        info.codes.push_back(static_cast<uint32_t>(v));
                        cur.skip_ws();
                        if (cur.pos < text.size() && text[cur.pos] == ',') {
                            ++cur.pos;
                            continue;
                        }
                        if (!cur.expect(']')) return false;
                        break;
                    }
                }
            } else {
                err = "未知 font_charsets 字段: " + field;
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
        out[std::stoi(fi_str)] = std::move(info);
        cur.skip_ws();
        if (cur.pos < text.size() && text[cur.pos] == ',') {
            ++cur.pos;
            continue;
        }
        if (cur.expect('}')) break;
        err = "font_charsets.json 语法错误";
        return false;
    }
    return true;
}

// --- BDF & Image ---
struct BdfGlyph {
    int dwidth = 12;
    int bw = 1;
    int bh = 1;
    int bx = 0;
    int by = 0;
    std::vector<uint8_t> alpha; // bw * bh, 0 or 255
};

inline int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 0;
}

void load_bdf_file(const std::string& path,
                   const std::unordered_set<uint32_t>& target_codes,
                   std::unordered_map<uint32_t, BdfGlyph>& glyphs) {
    std::ifstream ifs(path);
    if (!ifs) return;

    std::string line;
    bool in_char = false;
    bool has_enc = false;
    bool has_bbx = false;
    bool in_bmp = false;
    uint32_t enc = 0;
    int dwidth = 12;
    int bw = 0, bh = 0, bx = 0, by = 0;
    std::vector<std::string> rows;

    while (std::getline(ifs, line)) {
        // trim
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
        size_t p0 = 0;
        while (p0 < line.size() && (line[p0] == ' ' || line[p0] == '\t')) ++p0;
        if (p0 > 0) line = line.substr(p0);

        if (line.rfind("STARTCHAR", 0) == 0) {
            in_char = true;
            has_enc = false;
            has_bbx = false;
            in_bmp = false;
            dwidth = 12;
            rows.clear();
        } else if (in_char) {
            if (line.rfind("ENCODING ", 0) == 0) {
                int v = std::stoi(line.substr(9));
                if (v >= 0) {
                    enc = static_cast<uint32_t>(v);
                    has_enc = true;
                }
            } else if (line.rfind("DWIDTH ", 0) == 0) {
                dwidth = std::stoi(line.substr(7));
            } else if (line.rfind("BBX ", 0) == 0) {
                std::istringstream iss(line.substr(4));
                if (iss >> bw >> bh >> bx >> by) has_bbx = true;
            } else if (line == "BITMAP") {
                in_bmp = true;
            } else if (line == "ENDCHAR") {
                if (has_enc && has_bbx && target_codes.count(enc) && !glyphs.count(enc)) {
                    int cw = std::max(1, bw);
                    int ch = std::max(1, bh);
                    BdfGlyph g;
                    g.dwidth = dwidth;
                    g.bw = cw;
                    g.bh = ch;
                    g.bx = bx;
                    g.by = by;
                    g.alpha.assign(size_t(cw) * size_t(ch), 0);
                    int max_y = std::min(bh, static_cast<int>(rows.size()));
                    for (int y = 0; y < max_y; ++y) {
                        const std::string& h = rows[y];
                        for (int x = 0; x < bw; ++x) {
                            size_t nib = size_t(x / 4);
                            if (nib >= h.size()) break;
                            int bit = 3 - (x % 4);
                            if ((hex_val(h[nib]) >> bit) & 1) {
                                g.alpha[size_t(y) * size_t(cw) + size_t(x)] = 255;
                            }
                        }
                    }
                    glyphs[enc] = std::move(g);
                }
                in_char = false;
            } else if (in_bmp) {
                rows.push_back(line);
            }
        }
    }
}

BdfGlyph make_custom_ba() {
    static const char* pat[11] = {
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
    };
    BdfGlyph g;
    g.dwidth = 12;
    g.bw = 11;
    g.bh = 11;
    g.bx = 0;
    g.by = -1;
    g.alpha.assign(11 * 11, 0);
    for (int y = 0; y < 11; ++y) {
        for (int x = 0; x < 11; ++x) {
            if (pat[y][x] == '#') g.alpha[y * 11 + x] = 255;
        }
    }
    return g;
}

struct RgbaImage {
    int w = 0;
    int h = 0;
    std::vector<uint8_t> px; // w * h * 4

    void init(int width, int height) {
        w = width;
        h = height;
        px.assign(size_t(w) * size_t(h) * 4, 0);
    }

    void expand_height(int new_h) {
        if (new_h <= h) return;
        px.resize(size_t(w) * size_t(new_h) * 4, 0);
        h = new_h;
    }

    void blit(const RgbaImage& src, int dx, int dy) {
        for (int y = 0; y < src.h; ++y) {
            int ty = dy + y;
            if (ty < 0 || ty >= h) continue;
            for (int x = 0; x < src.w; ++x) {
                int tx = dx + x;
                if (tx < 0 || tx >= w) continue;
                size_t si = (size_t(y) * size_t(src.w) + size_t(x)) * 4;
                size_t di = (size_t(ty) * size_t(w) + size_t(tx)) * 4;
                px[di + 0] = src.px[si + 0];
                px[di + 1] = src.px[si + 1];
                px[di + 2] = src.px[si + 2];
                px[di + 3] = src.px[si + 3];
            }
        }
    }

    RgbaImage crop(int sx, int sy, int cw, int ch) const {
        RgbaImage out;
        out.init(std::max(1, cw), std::max(1, ch));
        for (int y = 0; y < ch; ++y) {
            int ry = sy + y;
            if (ry < 0 || ry >= h) continue;
            for (int x = 0; x < cw; ++x) {
                int rx = sx + x;
                if (rx < 0 || rx >= w) continue;
                size_t si = (size_t(ry) * size_t(w) + size_t(rx)) * 4;
                size_t di = (size_t(y) * size_t(out.w) + size_t(x)) * 4;
                out.px[di + 0] = px[si + 0];
                out.px[di + 1] = px[si + 1];
                out.px[di + 2] = px[si + 2];
                out.px[di + 3] = px[si + 3];
            }
        }
        return out;
    }
};

// Deterministic RGBA PNG encoder shared with the Python builder.
// Uses PNG filter 0 and a fixed-Huffman DEFLATE stream with RLE matches
// (distance 1). Both implementations emit the exact same bit stream.
namespace {
struct BitWriter {
    std::vector<uint8_t> buf;
    unsigned cur = 0;
    int nbits = 0;
    void write(uint32_t value, int n) {
        for (int i = 0; i < n; ++i) {
            cur |= ((value >> i) & 1u) << nbits;
            ++nbits;
            if (nbits == 8) { buf.push_back(uint8_t(cur)); cur = 0; nbits = 0; }
        }
    }
    std::vector<uint8_t> finish() {
        if (nbits) { buf.push_back(uint8_t(cur)); cur = 0; nbits = 0; }
        return buf;
    }
};
uint32_t rev_bits(uint32_t v, int n) {
    uint32_t r = 0;
    for (int i = 0; i < n; ++i) { r = (r << 1) | (v & 1u); v >>= 1; }
    return r;
}
void emit_lit(BitWriter& bw, uint32_t sym) {
    uint32_t code; int bits;
    if (sym <= 143) { code = 0x30u + sym; bits = 8; }
    else if (sym <= 255) { code = 0x190u + (sym - 144); bits = 9; }
    else if (sym <= 279) { code = sym - 256; bits = 7; }
    else { code = 0xC0u + (sym - 280); bits = 8; }
    bw.write(rev_bits(code, bits), bits);
}
void emit_match(BitWriter& bw, uint32_t length) {
    static const uint32_t LEN_BASE[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const int LEN_EXTRA[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    int idx = 0;
    for (int i = 28; i >= 0; --i) { if (length >= LEN_BASE[i]) { idx = i; break; } }
    emit_lit(bw, 257u + idx);
    if (LEN_EXTRA[idx]) bw.write(length - LEN_BASE[idx], LEN_EXTRA[idx]);
    bw.write(0, 5);
}
uint32_t crc32_bytes(const uint8_t* data, size_t n) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) {
        crc ^= data[i];
        for (int k = 0; k < 8; ++k) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}
uint32_t adler32_bytes(const uint8_t* data, size_t n) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < n; ++i) {
        a = (a + data[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}
void push_be32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(uint8_t(v >> 24));
    out.push_back(uint8_t(v >> 16));
    out.push_back(uint8_t(v >> 8));
    out.push_back(uint8_t(v));
}
void push_chunk(std::vector<uint8_t>& out, const char* tag, const std::vector<uint8_t>& payload) {
    push_be32(out, uint32_t(payload.size()));
    size_t tag_pos = out.size();
    out.insert(out.end(), tag, tag + 4);
    out.insert(out.end(), payload.begin(), payload.end());
    // crc over tag + payload
    std::vector<uint8_t> tmp;
    tmp.insert(tmp.end(), tag, tag + 4);
    tmp.insert(tmp.end(), payload.begin(), payload.end());
    push_be32(out, crc32_bytes(tmp.data(), tmp.size()));
}
}

std::vector<uint8_t> encode_png(const RgbaImage& img) {
    int w = img.w, h = img.h;
    size_t stride = size_t(w) * 4;
    std::vector<uint8_t> data;
    data.reserve(size_t(h) * (stride + 1));
    std::vector<uint8_t> prev_row(stride, 0);
    for (int y = 0; y < h; ++y) {
        data.push_back(2); // PNG Up filter
        const uint8_t* row = img.px.data() + size_t(y) * stride;
        for (size_t i = 0; i < stride; ++i) {
            data.push_back(uint8_t(row[i] - prev_row[i]));
        }
        prev_row.assign(row, row + stride);
    }

    static const uint32_t LEN_BASE[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const int LEN_EXTRA[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const uint32_t DIST_BASE[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const int DIST_EXTRA[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};

    uint32_t lit_code[288];
    int lit_bits[288];
    for (int sym = 0; sym < 288; ++sym) {
        uint32_t code; int bits;
        if (sym <= 143) { code = 0x30u + sym; bits = 8; }
        else if (sym <= 255) { code = 0x190u + (sym - 144); bits = 9; }
        else if (sym <= 279) { code = sym - 256; bits = 7; }
        else { code = 0xC0u + (sym - 280); bits = 8; }
        lit_code[sym] = rev_bits(code, bits);
        lit_bits[sym] = bits;
    }
    uint32_t dist_code[30];
    for (int d = 0; d < 30; ++d) {
        dist_code[d] = rev_bits(uint32_t(d), 5);
    }
    uint8_t len_lut[259] = {};
    for (int idx = 0; idx < 29; ++idx) {
        uint32_t nxt = (idx + 1 < 29) ? LEN_BASE[idx + 1] : 259;
        for (uint32_t l = LEN_BASE[idx]; l < nxt; ++l) len_lut[l] = uint8_t(idx);
    }

    std::vector<uint8_t> deflate;
    deflate.reserve(data.size() / 4);
    uint64_t cur = 0;
    int nbits = 0;
    auto write_bits = [&](uint32_t val, int nb) {
        cur |= (uint64_t(val) << nbits);
        nbits += nb;
        while (nbits >= 8) {
            deflate.push_back(uint8_t(cur & 0xFFu));
            cur >>= 8;
            nbits -= 8;
        }
    };

    write_bits(1, 1); // BFINAL
    write_bits(1, 2); // BTYPE=01 fixed Huffman

    const size_t n = data.size();
    std::vector<int32_t> head(65536, -1);
    std::vector<int32_t> prev_link(32768, -1);
    size_t i = 0;
    while (i < n) {
        uint8_t b = data[i];
        if (i + 3 < n && data[i + 1] == b && data[i + 2] == b && data[i + 3] == b) {
            write_bits(lit_code[b], lit_bits[b]);
            ++i;
            while (i + 2 < n && data[i] == b && data[i + 1] == b && data[i + 2] == b) {
                size_t l = 3;
                size_t limit = std::min<size_t>(258, n - i);
                while (l < limit && data[i + l] == b) ++l;
                int lidx = len_lut[l];
                write_bits(lit_code[257 + lidx], lit_bits[257 + lidx]);
                if (LEN_EXTRA[lidx]) write_bits(uint32_t(l - LEN_BASE[lidx]), LEN_EXTRA[lidx]);
                write_bits(0, 5);
                i += l;
            }
            continue;
        }
        if (i + 2 < n) {
            uint32_t hval = ((uint32_t(b) << 10) ^ (uint32_t(data[i + 1]) << 5) ^ uint32_t(data[i + 2])) & 0xFFFFu;
            int32_t p = head[hval];
            prev_link[i & 32767] = p;
            head[hval] = int32_t(i);
            size_t best_len = 2;
            uint32_t best_dist = 0;
            size_t limit = std::min<size_t>(258, n - i);
            int steps = 0;
            while (p >= 0 && (int64_t(i) - int64_t(p)) < 32768 && steps < 8) {
                if (data[p] == b && data[p + 1] == data[i + 1] && data[p + 2] == data[i + 2]) {
                    size_t mlen = 3;
                    while (mlen < limit && data[size_t(p) + mlen] == data[i + mlen]) ++mlen;
                    if (mlen > best_len) {
                        best_len = mlen;
                        best_dist = uint32_t(i - size_t(p));
                        if (best_len == limit) break;
                    }
                }
                p = prev_link[size_t(p) & 32767];
                ++steps;
            }
            if (best_len >= 3) {
                int lidx = len_lut[best_len];
                write_bits(lit_code[257 + lidx], lit_bits[257 + lidx]);
                if (LEN_EXTRA[lidx]) write_bits(uint32_t(best_len - LEN_BASE[lidx]), LEN_EXTRA[lidx]);
                int didx = 29;
                while (didx > 0 && best_dist < DIST_BASE[didx]) --didx;
                write_bits(dist_code[didx], 5);
                if (DIST_EXTRA[didx]) write_bits(best_dist - DIST_BASE[didx], DIST_EXTRA[didx]);
                i += best_len;
                continue;
            }
        }
        write_bits(lit_code[b], lit_bits[b]);
        ++i;
    }
    write_bits(lit_code[256], lit_bits[256]);
    if (nbits) deflate.push_back(uint8_t(cur & 0xFFu));

    std::vector<uint8_t> zstream;
    zstream.reserve(deflate.size() + 6);
    zstream.push_back(0x78);
    zstream.push_back(0x01);
    zstream.insert(zstream.end(), deflate.begin(), deflate.end());
    uint32_t ad = adler32_bytes(data.data(), data.size());
    zstream.push_back(uint8_t(ad >> 24));
    zstream.push_back(uint8_t(ad >> 16));
    zstream.push_back(uint8_t(ad >> 8));
    zstream.push_back(uint8_t(ad));

    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    std::vector<uint8_t> ihdr;
    push_be32(ihdr, uint32_t(w));
    push_be32(ihdr, uint32_t(h));
    ihdr.push_back(8); ihdr.push_back(6); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
    push_chunk(out, "IHDR", ihdr);
    push_chunk(out, "IDAT", zstream);
    std::vector<uint8_t> empty;
    push_chunk(out, "IEND", empty);
    return out;
}

bool decode_txtr_png(const std::vector<uint8_t>& d_en,
                     uint32_t txtr_off,
                     uint32_t txtr_idx,
                     RgbaImage& out,
                     std::string& err) {
    uint32_t ptr = rd_u32(d_en, txtr_off + 4 + txtr_idx * 4);
    uint32_t v1 = rd_u32(d_en, ptr + 4);
    uint32_t v2 = rd_u32(d_en, ptr + 8);
    uint32_t off = (v2 + 4 <= d_en.size() && d_en[v2] == 0x89 && d_en[v2 + 1] == 'P' && d_en[v2 + 2] == 'N' && d_en[v2 + 3] == 'G')
                       ? v2
                       : v1;
    // Find IEND
    size_t end = off;
    while (end + 8 <= d_en.size()) {
        if (d_en[end] == 'I' && d_en[end + 1] == 'E' && d_en[end + 2] == 'N' && d_en[end + 3] == 'D') {
            end += 8;
            break;
        }
        ++end;
    }
    int w = 0, h = 0, comp = 0;
    unsigned char* raw = stbi_load_from_memory(d_en.data() + off, int(end - off), &w, &h, &comp, 4);
    if (!raw) {
        err = "解码 TXTR PNG 失败 (index " + std::to_string(txtr_idx) + ")";
        return false;
    }
    out.w = w;
    out.h = h;
    out.px.assign(raw, raw + size_t(w) * size_t(h) * 4);
    stbi_image_free(raw);
    return true;
}

struct OrigGlyph {
    uint16_t x, y, w, h, shift;
    int16_t off;
};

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

FontSheetOut build_font_sheet(
    int fi,
    const std::vector<uint32_t>& codes,
    const std::unordered_map<uint32_t, BdfGlyph>& bdf_map,
    const std::unordered_map<uint32_t, OrigGlyph>& orig_ascii,
    const RgbaImage& orig_sheet_img,
    const TpagRect& orig_tpag) {

    int scale = 1, sheet_w = 4096, sheet_h = 256, line_h = 16, baseline = 12;
    bool use_orig_ascii = true;

    if (fi == 1) {
        scale = 2; sheet_w = 4096; sheet_h = 1024; line_h = 28; baseline = 24; use_orig_ascii = true;
    } else if (fi == 5) {
        scale = 4; sheet_w = 1024; sheet_h = 1024; line_h = 56; baseline = 48; use_orig_ascii = true;
    } else if (fi == 4) {
        scale = 1; sheet_w = 4096; sheet_h = 256; line_h = 16; baseline = 12; use_orig_ascii = false;
    } else if (fi == 2) {
        scale = 1; sheet_w = 4096; sheet_h = 256; line_h = 14; baseline = 12; use_orig_ascii = true;
    } else if (fi == 8) {
        scale = 1; sheet_w = 4096; sheet_h = 512; line_h = 16; baseline = 12; use_orig_ascii = true;
    } else if (fi == 16) { // fnt_ja_papyrus_btl (Papyrus battle bubble, 10px x2)
        scale = 2; sheet_w = 4096; sheet_h = 512; line_h = 24; baseline = 20; use_orig_ascii = false;
    } else { // fi == 9
        scale = 1; sheet_w = 4096; sheet_h = 512; line_h = 20; baseline = 15; use_orig_ascii = true;
    }

    RgbaImage atlas;
    atlas.init(sheet_w, sheet_h);
    int px_x = 2, px_y = 2;

    FontSheetOut res;
    res.records.reserve(codes.size());

    // Keep the original ASCII glyphs at their original atlas coordinates and
    // only pack newly added CJK glyphs into the remaining free space.
    std::unordered_set<uint32_t> placed_ascii;
    int ascii_bottom = 0;
    if (use_orig_ascii) {
        std::vector<uint32_t> ascii_keys;
        for (const auto& kv : orig_ascii) ascii_keys.push_back(kv.first);
        std::sort(ascii_keys.begin(), ascii_keys.end());
        std::unordered_set<uint32_t> code_set(codes.begin(), codes.end());
        for (uint32_t akey : ascii_keys) {
            if (akey > 0x7F || !code_set.count(akey)) continue;
            const auto& og = orig_ascii.at(akey);
            if (og.w == 0 || og.h == 0) continue;
            if (int(og.x) + int(og.w) > sheet_w || int(og.y) + int(og.h) > sheet_h) continue;
            RgbaImage bmp = orig_sheet_img.crop(orig_tpag.sx + og.x, orig_tpag.sy + og.y, og.w, og.h);
            atlas.blit(bmp, og.x, og.y);
            res.records.push_back(GlyphRecord{
                akey,
                og.x,
                og.y,
                og.w,
                og.h,
                og.shift,
                og.off,
            });
            placed_ascii.insert(akey);
            ascii_bottom = std::max(ascii_bottom, int(og.y) + int(og.h));
        }
    }
    if (!placed_ascii.empty()) {
        px_x = 2;
        px_y = ascii_bottom + 2;
    }

    for (uint32_t ch : codes) {
        if (placed_ascii.count(ch)) continue;
        RgbaImage g_img;
        int gw = 4 * scale;
        int gh = line_h;
        int shift = 12 * scale;
        int off_x = 0;

        auto it_orig = orig_ascii.find(ch);
        auto it_bdf = bdf_map.find(ch);

        if (use_orig_ascii && ch <= 0x7F && it_orig != orig_ascii.end()) {
            const auto& og = it_orig->second;
            if (og.w > 0 && og.h > 0) {
                g_img = orig_sheet_img.crop(orig_tpag.sx + og.x, orig_tpag.sy + og.y, og.w, og.h);
            } else {
                g_img.init(std::max(1, int(og.w)), line_h);
            }
            shift = og.shift;
            off_x = og.off;
            gw = g_img.w;
            gh = g_img.h;
        } else if (ch == 0x20) {
            gw = 4 * scale;
            gh = line_h;
            shift = (fi != 4) ? (6 * scale) : 5;
            g_img.init(gw, gh);
        } else if (it_bdf != bdf_map.end()) {
            const auto& bg = it_bdf->second;
            int sbw = bg.bw * scale;
            int sbh = bg.bh * scale;
            gw = std::max(1, sbw);
            gh = line_h;
            g_img.init(gw, gh);
            // Mirror PIL's RGBA paste: whole cell RGB=255, only alpha carries ink.
            for (size_t i = 0; i < g_img.px.size(); i += 4) {
                g_img.px[i + 0] = 255;
                g_img.px[i + 1] = 255;
                g_img.px[i + 2] = 255;
                g_img.px[i + 3] = 0;
            }
            int y_dst = std::max(0, std::min(gh - sbh, baseline - (bg.by + bg.bh) * scale));
            for (int sy = 0; sy < sbh; ++sy) {
                int dy = y_dst + sy;
                if (dy < 0 || dy >= gh) continue;
                int src_y = sy / scale;
                for (int sx = 0; sx < sbw; ++sx) {
                    int src_x = sx / scale;
                    uint8_t a = bg.alpha[size_t(src_y) * size_t(bg.bw) + size_t(src_x)];
                    size_t di = (size_t(dy) * size_t(gw) + size_t(sx)) * 4;
                    g_img.px[di + 3] = a;
                }
            }
            shift = (ch > 0x7F) ? (bg.dwidth * scale) : std::max(gw + 1, bg.dwidth * scale);
            off_x = bg.bx * scale;
        } else {
            gw = 4 * scale;
            gh = line_h;
            shift = 6 * scale;
            g_img.init(gw, gh);
        }

        if (px_x + gw + 2 > sheet_w) {
            px_x = 2;
            px_y += line_h + 2;
        }
        if (px_y + gh + 2 > sheet_h) {
            sheet_h *= 2;
            atlas.expand_height(sheet_h);
        }

        atlas.blit(g_img, px_x, px_y);
        res.records.push_back(GlyphRecord{
            ch,
            static_cast<uint16_t>(px_x),
            static_cast<uint16_t>(px_y),
            static_cast<uint16_t>(gw),
            static_cast<uint16_t>(gh),
            static_cast<uint16_t>(shift),
            static_cast<int16_t>(off_x),
        });
        px_x += gw + 2;
    }

    res.w = sheet_w;
    res.h = sheet_h;
    res.png_bytes = encode_png(atlas);
    return res;
}

std::vector<uint32_t> utf8_to_codepoints(const std::string& s) {
    std::vector<uint32_t> cps;
    size_t i = 0;
    while (i < s.size()) {
        uint8_t c = uint8_t(s[i]);
        if (c < 0x80) {
            cps.push_back(c);
            ++i;
        } else if ((c >> 5) == 0x6 && i + 1 < s.size()) {
            cps.push_back(((c & 0x1F) << 6) | (uint8_t(s[i + 1]) & 0x3F));
            i += 2;
        } else if ((c >> 4) == 0xE && i + 2 < s.size()) {
            cps.push_back(((c & 0x0F) << 12) | ((uint8_t(s[i + 1]) & 0x3F) << 6) | (uint8_t(s[i + 2]) & 0x3F));
            i += 3;
        } else if ((c >> 3) == 0x1E && i + 3 < s.size()) {
            cps.push_back(((c & 0x07) << 18) | ((uint8_t(s[i + 1]) & 0x3F) << 12) |
                          ((uint8_t(s[i + 2]) & 0x3F) << 6) | (uint8_t(s[i + 3]) & 0x3F));
            i += 4;
        } else {
            ++i;
        }
    }
    return cps;
}

RgbaImage render_cn_button(const RgbaImage& orig_im,
                           const std::string& label,
                           const std::unordered_map<uint32_t, BdfGlyph>& bdf_map,
                           bool is_large) {
    RgbaImage im = orig_im;
    int w = im.w, h = im.h;

    uint8_t fg[4] = {255, 127, 39, 255};
    for (int x = 0; x < w; ++x) {
        size_t i = size_t(x) * 4;
        if (im.px[i + 3] > 128 && (int(im.px[i]) + int(im.px[i + 1]) + int(im.px[i + 2])) > 100) {
            fg[0] = im.px[i];
            fg[1] = im.px[i + 1];
            fg[2] = im.px[i + 2];
            fg[3] = 255;
            break;
        }
    }

    uint8_t bg[4] = {0, 0, 0, 255};
    if (w > 1 && h > 1) {
        size_t i = (size_t(1) * size_t(w) + 1) * 4;
        if (im.px[i + 3] > 128 && (int(im.px[i]) + int(im.px[i + 1]) + int(im.px[i + 2])) < 40) {
            bg[0] = im.px[i];
            bg[1] = im.px[i + 1];
            bg[2] = im.px[i + 2];
            bg[3] = im.px[i + 3];
        }
    }

    int scale = is_large ? 2 : 1;
    int clear_x0 = 15 * scale;
    int clear_x1 = w - 2 * scale;
    int clear_y0 = 3 * scale;
    int clear_y1 = h - 3 * scale;
    for (int y = clear_y0; y < clear_y1; ++y) {
        for (int x = clear_x0; x < clear_x1; ++x) {
            if (x >= 0 && x < w && y >= 0 && y < h) {
                size_t i = (size_t(y) * size_t(w) + size_t(x)) * 4;
                im.px[i + 0] = bg[0];
                im.px[i + 1] = bg[1];
                im.px[i + 2] = bg[2];
                im.px[i + 3] = bg[3];
            }
        }
    }

    auto cps = utf8_to_codepoints(label);
    std::vector<const BdfGlyph*> glyphs;
    int total_w = 0;
    for (uint32_t cp : cps) {
        auto it = bdf_map.find(cp);
        if (it != bdf_map.end()) {
            glyphs.push_back(&it->second);
            total_w += it->second.bw * scale;
        }
    }
    if (glyphs.size() > 1) {
        total_w += int(glyphs.size() - 1) * (2 * scale);
    }

    int cur_x = clear_x0 + std::max(0, ((clear_x1 - clear_x0) - total_w) / 2);
    for (const BdfGlyph* g : glyphs) {
        int gw = g->bw * scale;
        int gh = g->bh * scale;
        int y0 = clear_y0 + std::max(0, ((clear_y1 - clear_y0) - gh) / 2);
        for (int dy = 0; dy < gh; ++dy) {
            int py = y0 + dy;
            if (py < 0 || py >= h) continue;
            int sy = dy / scale;
            for (int dx = 0; dx < gw; ++dx) {
                int px = cur_x + dx;
                if (px < 0 || px >= w) continue;
                int sx = dx / scale;
                if (g->alpha[size_t(sy) * size_t(g->bw) + size_t(sx)] > 128) {
                    size_t i = (size_t(py) * size_t(w) + size_t(px)) * 4;
                    im.px[i + 0] = fg[0];
                    im.px[i + 1] = fg[1];
                    im.px[i + 2] = fg[2];
                    im.px[i + 3] = fg[3];
                }
            }
        }
        cur_x += gw + 2 * scale;
    }

    return im;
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

    std::map<int, FontCharsetInfo> charsets;
    if (!load_font_charsets(paths.font_charsets_json, charsets, err_msg)) return false;

    std::unordered_set<uint32_t> all_codes;
    for (const auto& kv : charsets) {
        for (uint32_t c : kv.second.codes) all_codes.insert(c);
    }
    const char* bt_words[] = {"战斗", "行动", "物品", "仁慈", "交谈", "存档"};
    for (const char* w : bt_words) {
        for (uint32_t c : utf8_to_codepoints(w)) all_codes.insert(c);
    }

    log("加载 Fusion Pixel 12px / 10px 点阵字库...");
    std::unordered_map<uint32_t, BdfGlyph> bdf_map;
    load_bdf_file(paths.bdf_zh_hans, all_codes, bdf_map);
    load_bdf_file(paths.bdf_latin, all_codes, bdf_map);
    load_bdf_file(paths.bdf_ja, all_codes, bdf_map);
    bdf_map[0x5427] = make_custom_ba();

    std::unordered_map<uint32_t, BdfGlyph> bdf10_map;
    if (charsets.count(16)) {
        std::string fonts_dir = ".";
        size_t sl = paths.font_charsets_json.find_last_of("/\\");
        char sep = '/';
        if (sl != std::string::npos) {
            fonts_dir = paths.font_charsets_json.substr(0, sl);
            sep = paths.font_charsets_json[sl];
        }
        std::unordered_set<uint32_t> bdf10_codes(charsets.at(16).codes.begin(), charsets.at(16).codes.end());
        load_bdf_file(fonts_dir + sep + "papyrus-btl-handdrawn-10x10.bdf", bdf10_codes, bdf10_map);
        load_bdf_file(fonts_dir + sep + "fusion-pixel-10px-proportional-zh_hans.bdf", bdf10_codes, bdf10_map);
        load_bdf_file(fonts_dir + sep + "fusion-pixel-10px-proportional-latin.bdf", bdf10_codes, bdf10_map);
        for (uint32_t k : bdf10_codes) {
            if (!bdf10_map.count(k) && bdf_map.count(k)) bdf10_map[k] = bdf_map[k];
        }
    }

    log("生成 7 套中文字库贴图 (含 FONT[16] 帕派瑞斯战斗气泡)...");
    const int en_font_indices[7] = {1, 2, 4, 5, 8, 9, 16};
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

    std::unordered_map<uint16_t, RgbaImage> txtr_cache;
    std::vector<FontSheetOut> font_outputs;
    font_outputs.reserve(7);

    for (int fi : en_font_indices) {
        uint32_t fp = en_font_ptrs[fi];
        uint32_t orig_gcnt = rd_u32(d_en, fp + 44);
        std::unordered_map<uint32_t, OrigGlyph> orig_ascii;
        for (uint32_t gi = 0; gi < orig_gcnt; ++gi) {
            uint32_t gp = rd_u32(d_en, fp + 48 + gi * 4);
            uint16_t ch = rd_u16(d_en, gp);
            if (ch <= 0x7F) {
                orig_ascii[ch] = OrigGlyph{
                    rd_u16(d_en, gp + 2),
                    rd_u16(d_en, gp + 4),
                    rd_u16(d_en, gp + 6),
                    rd_u16(d_en, gp + 8),
                    rd_u16(d_en, gp + 10),
                    rd_i16(d_en, gp + 12),
                };
            }
        }
        uint32_t tpag_ptr = rd_u32(d_en, fp + 28);
        TpagRect tp = read_tpag(d_en, tpag_ptr);
        if (!txtr_cache.count(tp.stid)) {
            if (!decode_txtr_png(d_en, txtr_off, tp.stid, txtr_cache[tp.stid], err_msg)) return false;
        }
        const auto& cinfo = charsets.at(fi);
        std::vector<uint32_t> fixed_codes;
        fixed_codes.reserve(cinfo.codes.size() + 2);
        std::unordered_set<uint32_t> seen_codes;
        for (uint32_t c : cinfo.codes) {
            if (c == 0) continue;
            if (fi == 5 && c == 0x00C0) continue;
            if (seen_codes.insert(c).second) fixed_codes.push_back(c);
        }
        if (seen_codes.insert(0x20).second) fixed_codes.push_back(0x20);
        if (seen_codes.insert(0x21).second) fixed_codes.push_back(0x21);
        std::sort(fixed_codes.begin(), fixed_codes.end());
        const auto& use_bdf = (fi == 16) ? bdf10_map : bdf_map;
        FontSheetOut fo = build_font_sheet(fi, fixed_codes, use_bdf, orig_ascii, txtr_cache[tp.stid], tp);
        float sx_f = (fi == 4) ? 1.75f : cinfo.sx;
        float sy_f = (fi == 4) ? 1.75f : cinfo.sy;
        fo.sx_val = float_to_u32(sx_f);
        fo.sy_val = float_to_u32(sy_f);
        font_outputs.push_back(std::move(fo));
    }

    log("合成中文战斗/存档按钮贴图...");
    struct BtSpec { const char* name; const char* label; bool is_large; };
    const BtSpec bt_specs[] = {
        {"spr_fightbt", "战斗", false},
        {"spr_fightbt_hollow", "战斗", false},
        {"spr_fightbt_center", "战斗", true},
        {"spr_actbt_center", "行动", false},
        {"spr_actbt_center_hole", "行动", false},
        {"spr_talkbt", "交谈", true},
        {"spr_talkbt_hollow", "交谈", true},
        {"spr_itembt", "物品", false},
        {"spr_itembt_hollow", "物品", false},
        {"spr_sparebt", "仁慈", false},
        {"spr_sparebt_bandage", "仁慈", true},
        {"spr_mercybutton_normal", "仁慈", false},
        {"spr_savebt", "存档", false},
    };
    std::unordered_map<std::string, std::pair<std::string, bool>> bt_labels;
    for (const auto& s : bt_specs) bt_labels[s.name] = {s.label, s.is_large};

    RgbaImage bt_atlas;
    bt_atlas.init(512, 512);
    uint16_t bt_txtr_id = static_cast<uint16_t>(en_txtr_cnt + 6);
    int bx = 2, by = 2, row_h = 0;
    int bt_updated = 0;

    uint32_t tpag_off = cmap["TPAG"].off;
    uint32_t tpag_sz = cmap["TPAG"].sz;
    uint32_t so = cmap["SPRT"].off;
    uint32_t sc = rd_u32(d_en, so);

    for (uint32_t i = 0; i < sc; ++i) {
        uint32_t p = rd_u32(d_en, so + 4 + i * 4);
        uint32_t np = rd_u32(d_en, p);
        uint32_t ln = rd_u32(d_en, np - 4);
        std::string nm(reinterpret_cast<const char*>(d_en.data() + np), ln);
        auto it = bt_labels.find(nm);
        if (it == bt_labels.end()) continue;

        for (uint32_t off = 44; off < 80; off += 4) {
            uint32_t cnt = rd_u32(d_en, p + off);
            if (cnt >= 1 && cnt <= 20) {
                bool all_tpag = true;
                for (uint32_t j = 0; j < cnt; ++j) {
                    uint32_t tp = rd_u32(d_en, p + off + 4 + j * 4);
                    if (tp < tpag_off || tp >= tpag_off + tpag_sz) {
                        all_tpag = false;
                        break;
                    }
                }
                if (all_tpag) {
                    for (uint32_t j = 0; j < cnt; ++j) {
                        uint32_t etp = rd_u32(d_en, p + off + 4 + j * 4);
                        TpagRect tr = read_tpag(d_en, etp);
                        if (!txtr_cache.count(tr.stid)) {
                            if (!decode_txtr_png(d_en, txtr_off, tr.stid, txtr_cache[tr.stid], err_msg)) return false;
                        }
                        RgbaImage orig_crop = txtr_cache[tr.stid].crop(tr.sx, tr.sy, tr.sw, tr.sh);
                        RgbaImage cn_crop = render_cn_button(orig_crop, it->second.first, bdf_map, it->second.second);
                        if (bx + tr.sw + 2 > 512) {
                            bx = 2;
                            by += row_h + 2;
                            row_h = 0;
                        }
                        bt_atlas.blit(cn_crop, bx, by);
                        TpagRect nr{
                            static_cast<uint16_t>(bx), static_cast<uint16_t>(by),
                            tr.sw, tr.sh, 0, 0, tr.sw, tr.sh, tr.sw, tr.sh, bt_txtr_id
                        };
                        write_tpag(d_en, etp, nr);
                        bx += tr.sw + 2;
                        row_h = std::max(row_h, int(tr.sh));
                        ++bt_updated;
                    }
                    break;
                }
            }
        }
    }

    // Keep indices 0..5 = FONT[1,2,4,5,8,9], index 6 = battle buttons (matching v10_assets.bin),
    // index 7 = FONT[16] (fnt_ja_papyrus_btl).
    std::vector<std::vector<uint8_t>> extra_pngs;
    extra_pngs.reserve(8);
    for (int k = 0; k < 6; ++k) extra_pngs.push_back(font_outputs[k].png_bytes);
    extra_pngs.push_back(encode_png(bt_atlas));
    extra_pngs.push_back(font_outputs[6].png_bytes);
    log("已合成 " + std::to_string(font_outputs.size()) + " 张字库图集与 " + std::to_string(bt_updated) + " 帧本地化按钮。");

    // Update FONT TPAGs in-place (FONT[16] uses extra_pngs[7], skipping battle button slot 6)
    const int font_txtr_slots[7] = {0, 1, 2, 3, 4, 5, 7};
    for (int k = 0; k < 7; ++k) {
        int fi = en_font_indices[k];
        int slot = font_txtr_slots[k];
        uint32_t tp_off = rd_u32(d_en, en_font_ptrs[fi] + 28);
        uint16_t w = static_cast<uint16_t>(font_outputs[k].w);
        uint16_t h = static_cast<uint16_t>(font_outputs[k].h);
        TpagRect nr{0, 0, w, h, 0, 0, w, h, w, h, static_cast<uint16_t>(en_txtr_cnt + slot)};
        write_tpag(d_en, tp_off, nr);
    }

    std::vector<uint8_t> v10_font_override;
    {
        std::string v10_path;
        std::string fp = paths.font_charsets_json;
        size_t p1 = fp.find_last_of("/\\");
        if (p1 != std::string::npos) {
            std::string dir1 = fp.substr(0, p1);
            size_t p2 = dir1.find_last_of("/\\");
            if (p2 != std::string::npos) {
                char sep = dir1[p2];
                v10_path = dir1.substr(0, p2 + 1) + "runtime" + sep + "v10_assets.bin";
            } else {
                v10_path = "runtime/v10_assets.bin";
            }
        }
        std::vector<uint8_t> vdata;
        std::string verr;
        if (!v10_path.empty() && read_file_bytes(v10_path, vdata, verr) &&
            vdata.size() >= 12 && std::memcmp(vdata.data(), "UTV1", 4) == 0) {
            size_t vp = 4;
            uint32_t flen = rd_u32(vdata, vp); vp += 4;
            if (vp + flen <= vdata.size()) {
                v10_font_override.assign(vdata.begin() + vp, vdata.begin() + vp + flen);
                vp += flen;
            }
            if (vp + 4 <= vdata.size()) {
                uint32_t tcnt = rd_u32(vdata, vp); vp += 4;
                uint32_t tp_cnt = rd_u32(d_en, tpag_off);
                for (uint32_t ti = 0; ti < tcnt && vp + 26 <= vdata.size(); ++ti) {
                    uint32_t tidx = rd_u32(vdata, vp); vp += 4;
                    if (tidx < tp_cnt) {
                        uint32_t tptr = rd_u32(d_en, tpag_off + 4 + tidx * 4);
                        std::memcpy(d_en.data() + tptr, vdata.data() + vp, 22);
                    }
                    vp += 22;
                }
            }
            if (vp + 4 <= vdata.size()) {
                uint32_t xcnt = rd_u32(vdata, vp); vp += 4;
                for (uint32_t xi = 0; xi < xcnt && vp + 8 <= vdata.size(); ++xi) {
                    uint32_t xidx = rd_u32(vdata, vp); vp += 4;
                    uint32_t xlen = rd_u32(vdata, vp); vp += 4;
                    if (vp + xlen > vdata.size()) break;
                    if (xidx >= en_txtr_cnt && (xidx - en_txtr_cnt) < extra_pngs.size()) {
                        extra_pngs[xidx - en_txtr_cnt].assign(vdata.begin() + vp, vdata.begin() + vp + xlen);
                    }
                    vp += xlen;
                }
            }
        }
    }

    struct V10FontRec {
        uint32_t hdr[12];
        std::vector<GlyphRecord> records;
    };
    std::map<int, V10FontRec> v10_font_records;
    if (!v10_font_override.empty() && v10_font_override.size() >= size_t(f_sz)) {
        uint32_t v_fcnt = rd_u32(v10_font_override, 0);
        if (v_fcnt == f_cnt) {
            const int orig6[6] = {1, 2, 4, 5, 8, 9};
            for (int fi : orig6) {
                uint32_t v_fp = rd_u32(v10_font_override, 4 + fi * 4);
                if (v_fp < f_off) continue;
                size_t rel = size_t(v_fp - f_off);
                if (rel + 48 > v10_font_override.size()) continue;
                V10FontRec rec;
                for (int hi = 0; hi < 12; ++hi) rec.hdr[hi] = rd_u32(v10_font_override, rel + hi * 4);
                uint32_t vgcnt = rec.hdr[11];
                rec.records.reserve(vgcnt);
                for (uint32_t gi = 0; gi < vgcnt; ++gi) {
                    uint32_t v_gp = rd_u32(v10_font_override, rel + 48 + gi * 4);
                    size_t grel = size_t(v_gp - f_off);
                    rec.records.push_back(GlyphRecord{
                        rd_u16(v10_font_override, grel + 0),
                        rd_u16(v10_font_override, grel + 2),
                        rd_u16(v10_font_override, grel + 4),
                        rd_u16(v10_font_override, grel + 6),
                        rd_u16(v10_font_override, grel + 8),
                        rd_u16(v10_font_override, grel + 10),
                        rd_i16(v10_font_override, grel + 12),
                    });
                }
                v10_font_records[fi] = std::move(rec);
            }
            log("FONT 覆盖已套用 [1, 2, 4, 5, 8, 9] (v10_len=" + std::to_string(v10_font_override.size()) + ")。");
        }
    }

    // Build extra_font_blob
    std::vector<uint8_t> extra_font_blob;
    uint32_t font_pad_start = (4 - (f_sz % 4)) % 4;
    extra_font_blob.resize(font_pad_start, 0);
    uint32_t extra_font_base = f_off + f_sz;

    for (int k = 0; k < 7; ++k) {
        int fi = en_font_indices[k];
        uint32_t en_fp = en_font_ptrs[fi];
        const auto& fo = font_outputs[k];
        const auto& cinfo = charsets.at(fi);

        auto it_v10 = v10_font_records.find(fi);
        const std::vector<GlyphRecord>& recs = (it_v10 != v10_font_records.end()) ? it_v10->second.records : fo.records;
        uint32_t glyph_cnt = static_cast<uint32_t>(recs.size());

        uint32_t new_fp = extra_font_base + static_cast<uint32_t>(extra_font_blob.size());
        wr_u32(d_en, f_off + 4 + fi * 4, new_fp);

        push_u32(extra_font_blob, rd_u32(d_en, en_fp + 0));
        push_u32(extra_font_blob, rd_u32(d_en, en_fp + 4));
        if (it_v10 != v10_font_records.end()) {
            const uint32_t* vh = it_v10->second.hdr;
            push_u32(extra_font_blob, vh[2]);
            push_u32(extra_font_blob, vh[3]);
            push_u32(extra_font_blob, vh[4]);
            push_u32(extra_font_blob, vh[5]);
            push_u32(extra_font_blob, vh[6]);
            push_u32(extra_font_blob, rd_u32(d_en, en_fp + 28));
            push_u32(extra_font_blob, vh[8]);
            push_u32(extra_font_blob, vh[9]);
            push_u32(extra_font_blob, vh[10]);
        } else {
            push_u32(extra_font_blob, cinfo.em);
            push_u32(extra_font_blob, rd_u32(d_en, en_fp + 12));
            push_u32(extra_font_blob, rd_u32(d_en, en_fp + 16));
            push_u32(extra_font_blob, rd_u32(d_en, en_fp + 20));
            push_u32(extra_font_blob, 0xFF5E);
            push_u32(extra_font_blob, rd_u32(d_en, en_fp + 28));
            push_u32(extra_font_blob, fo.sx_val);
            push_u32(extra_font_blob, fo.sy_val);
            push_u32(extra_font_blob, rd_u32(d_en, en_fp + 40));
        }
        push_u32(extra_font_blob, glyph_cnt);

        size_t glyph_ptrs_pos = extra_font_blob.size();
        extra_font_blob.resize(glyph_ptrs_pos + glyph_cnt * 4, 0);
        for (uint32_t gi = 0; gi < glyph_cnt; ++gi) {
            const auto& r = recs[gi];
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
    for (int k = 0; k < 7; ++k) {
        for (uint32_t fdelta : {0u, 4u, 28u}) {
            uint32_t v = rd_u32(extra_font_blob, pos_ef + fdelta);
            if (v >= shift_threshold) wr_u32(extra_font_blob, pos_ef + fdelta, v + delta_font);
        }
        uint32_t gcnt = rd_u32(extra_font_blob, pos_ef + 44);
        pos_ef += 48 + gcnt * 4 + gcnt * 16;
    }

    wr_u32(d_en, f_off - 4, f_sz + delta_font);

    log("注入 14,000 条简体中文文本并重排指针...");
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
    log("FONT 区块最终长度: " + std::to_string(f_sz + delta_font) + " (orig=" + std::to_string(f_sz) + ", delta=" + std::to_string(delta_font) + ")。");
    wr_u32(out, 4, static_cast<uint32_t>(out.size() - 8));

    // Patch SCR_TEXTTYPE fnt_plain spacing & vspacing
    pos = 8;
    uint32_t code_off = 0;
    while (pos + 8 <= out.size()) {
        std::string tag(reinterpret_cast<const char*>(out.data() + pos), 4);
        uint32_t sz = rd_u32(out, pos + 4);
        if (tag == "CODE") {
            code_off = static_cast<uint32_t>(pos + 8);
            break;
        }
        pos += 8 + sz;
    }

    uint32_t c_cnt = rd_u32(out, code_off);
    for (uint32_t i = 0; i < c_cnt; ++i) {
        uint32_t cp = rd_u32(out, code_off + 4 + i * 4);
        uint32_t name_ptr = rd_u32(out, cp);
        uint32_t cln = rd_u32(out, name_ptr - 4);
        std::string cname(reinterpret_cast<const char*>(out.data() + name_ptr), cln);
        if (cname == "gml_Script_SCR_TEXTTYPE") {
            uint32_t clen = rd_u32(out, cp + 4);
            int32_t rel = rd_i32(out, cp + 12);
            uint32_t bc = static_cast<uint32_t>(int64_t(cp + 12) + int64_t(rel));
            uint32_t end = bc + clen;
            int patched = 0;
            for (uint32_t p = bc + 100; p + 16 < end; p += 4) {
                uint32_t i0 = rd_u32(out, p);
                uint32_t i8 = rd_u32(out, p + 8);
                if ((i0 >> 24) == 0x84 && (i0 & 0xFFFF) == 4 &&
                    (i8 >> 24) == 0x84 && (i8 & 0xFFFF) == 135) {
                    std::vector<std::pair<uint32_t, int16_t>> back;
                    for (uint32_t q = p - 104; q < p; q += 4) {
                        uint32_t iq = rd_u32(out, q);
                        if ((iq >> 24) == 0x84) {
                            back.emplace_back(q, rd_i16(out, q));
                        }
                    }
                    if (back.size() >= 3) {
                        int16_t vsp = back[1].second;
                        int16_t sp_v = back[2].second;
                        if ((vsp == 18 || vsp == 20) && (sp_v >= 8 && sp_v <= 11)) {
                            wr_i16(out, back[1].first, 22);
                            wr_i16(out, back[2].first, 10);
                            ++patched;
                        }
                    }
                }
            }
            log("已修正 SCR_TEXTTYPE 字体间距 (" + std::to_string(patched) + " 处)。");

            int pap_patched = 0;
            bool saw_22 = false, saw_83 = false;
            for (uint32_t p = bc; p + 0x70 < end; p += 4) {
                uint32_t i0 = rd_u32(out, p);
                if ((i0 >> 24) != 0x84) continue;
                int16_t tw = rd_i16(out, p);
                if (tw != 22 && tw != 83) continue;
                uint32_t iv = rd_u32(out, p + 0x0C);
                uint32_t isp = rd_u32(out, p + 0x14);
                uint32_t ifnt = rd_u32(out, p + 0x64);
                uint32_t iend = rd_u32(out, p + 0x6C);
                if ((iv >> 24) == 0x84 && rd_i16(out, p + 0x0C) == 20 &&
                    (isp >> 24) == 0x84 && rd_i16(out, p + 0x14) == 11 &&
                    (ifnt >> 24) == 0x84 && rd_i16(out, p + 0x64) == 9 &&
                    (iend >> 24) == 0x84 && rd_i16(out, p + 0x6C) == 135) {
                    wr_i16(out, p + 0x0C, 22);
                    wr_i16(out, p + 0x64, 16);
                    if (tw == 22) saw_22 = true;
                    if (tw == 83) saw_83 = true;
                    ++pap_patched;
                    std::ostringstream oss;
                    oss << "已修正帕派瑞斯战斗气泡 tw=" << tw << " at 0x" << std::hex << p
                        << " (vsp=0x" << (p + 0x0C) << ": 20->22, sp=0x" << (p + 0x14)
                        << ": 11, font=0x" << (p + 0x64) << ": 9->16)";
                    log(oss.str());
                }
            }
            if (pap_patched != 2 || !saw_22 || !saw_83) {
                err_msg = "未找到预期的 2 处帕派瑞斯战斗气泡打字机分支 (22/83)，实际匹配: " + std::to_string(pap_patched);
                return false;
            }
            break;
        }
    }

    if (!write_file_bytes(paths.out_data_win, out, err_msg)) return false;
    log("已输出本地化 data.win (" + std::to_string(out.size() / (1024 * 1024)) + " MiB)。");
    return true;
}
