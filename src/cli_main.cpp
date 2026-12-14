#include "patcher_core.hpp"
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "Usage: " << argv[0] << " <3ds_ds.data.win> <out_cn.data.win> [assets_root]\n";
        return 1;
    }

    fs::path root = (argc >= 4) ? fs::path(argv[3]) : fs::current_path();
    PatchPaths p;
    p.ds_data_win = argv[1];
    p.out_data_win = argv[2];
    p.zh_hans_json = (root / "translations" / "zh_hans.json").string();
    p.font_metadata_json = (root / "fonts" / "tieba" / "font_metadata.json").string();
    p.fonts_dir = (root / "fonts" / "tieba").string();

    std::string err;
    bool ok = patch_3ds_data_win(p, [](const std::string& s) {
        std::cout << s << std::endl;
    }, err);
    if (!ok) {
        std::cerr << "ERROR: " << err << std::endl;
        return 1;
    }
    return 0;
}
