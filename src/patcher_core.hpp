#pragma once

#include <functional>
#include <string>

struct PatchPaths {
    std::string ds_data_win;
    std::string out_data_win;
    std::string zh_hans_json;
    std::string font_metadata_json;
    std::string fonts_dir;
};

using LogCallback = std::function<void(const std::string&)>;

// Applies Chinese text and the reference font atlases to a 3DS dual-screen
// data.win, writing out_data_win.
// Returns true on success; on failure sets err_msg and returns false.
bool patch_3ds_data_win(const PatchPaths& paths,
                       const LogCallback& log_cb,
                       std::string& err_msg);
