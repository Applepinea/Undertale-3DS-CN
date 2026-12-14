#pragma once

#include <functional>
#include <string>

struct PatchPaths {
    std::string ds_data_win;
    std::string out_data_win;
    std::string zh_hans_json;
    std::string font_charsets_json;
    std::string bdf_zh_hans;
    std::string bdf_latin;
    std::string bdf_ja;
};

using LogCallback = std::function<void(const std::string&)>;

// Applies Chinese text, Fusion Pixel fonts, and localized battle buttons
// to a 3DS dual-screen data.win, writing out_data_win.
// Returns true on success; on failure sets err_msg and returns false.
bool patch_3ds_data_win(const PatchPaths& paths,
                       const LogCallback& log_cb,
                       std::string& err_msg);
