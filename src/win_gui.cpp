#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shellapi.h>

#include <atomic>
#include <cwctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "patcher_core.hpp"

namespace fs = std::filesystem;

namespace {

constexpr int IDC_EDIT_INPUT = 101;
constexpr int IDC_BTN_BROWSE_DIR = 102;
constexpr int IDC_BTN_BROWSE_FILE = 103;
constexpr int IDC_EDIT_OUTPUT = 104;
constexpr int IDC_BTN_BROWSE_OUT = 105;
constexpr int IDC_CHK_CIA = 106;
constexpr int IDC_CHK_LAYEREDFS = 107;
constexpr int IDC_BTN_START = 108;
constexpr int IDC_BTN_OPEN_OUT = 109;
constexpr int IDC_LBL_STATUS = 110;
constexpr int IDC_PROGRESS = 111;
constexpr int IDC_EDIT_LOG = 112;

constexpr UINT WM_APP_LOG = WM_APP + 1;
constexpr UINT WM_APP_PROGRESS = WM_APP + 2;
constexpr UINT WM_APP_DONE = WM_APP + 3;

struct AppState {
    HWND hwnd = nullptr;
    HWND edit_input = nullptr;
    HWND btn_browse_dir = nullptr;
    HWND btn_browse_file = nullptr;
    HWND edit_output = nullptr;
    HWND btn_browse_out = nullptr;
    HWND chk_cia = nullptr;
    HWND chk_layeredfs = nullptr;
    HWND btn_start = nullptr;
    HWND btn_open_out = nullptr;
    HWND lbl_status = nullptr;
    HWND progress = nullptr;
    HWND edit_log = nullptr;
    HFONT ui_font = nullptr;
    HFONT title_font = nullptr;
    HFONT mono_font = nullptr;
    std::atomic<bool> running{false};
    std::wstring exe_dir;
};

AppState g_app;

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), &w[0], n);
    return w;
}

std::string wide_to_utf8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return "";
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}

std::string wide_to_acp(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_ACP, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return "";
    std::string s(n, '\0');
    WideCharToMultiByte(CP_ACP, 0, w.data(), int(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}

void post_log(const std::string& msg) {
    auto* copy = new std::string(msg);
    PostMessageW(g_app.hwnd, WM_APP_LOG, 0, reinterpret_cast<LPARAM>(copy));
}

void post_progress(int pct, const std::string& status) {
    auto* copy = new std::string(status);
    PostMessageW(g_app.hwnd, WM_APP_PROGRESS, static_cast<WPARAM>(pct), reinterpret_cast<LPARAM>(copy));
}

void post_done(bool ok, const std::string& msg) {
    auto* copy = new std::string(msg);
    PostMessageW(g_app.hwnd, WM_APP_DONE, ok ? 1 : 0, reinterpret_cast<LPARAM>(copy));
}

std::wstring get_window_wstr(HWND h) {
    int len = GetWindowTextLengthW(h);
    if (len <= 0) return L"";
    std::wstring buf(len + 1, L'\0');
    GetWindowTextW(h, &buf[0], len + 1);
    buf.resize(len);
    return buf;
}

bool pick_folder(HWND owner, const wchar_t* title, std::wstring& out_path) {
    bool ok = false;
    IFileOpenDialog* pfd = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pfd)))) {
        DWORD opts = 0;
        pfd->GetOptions(&opts);
        pfd->SetOptions(opts | FOS_PICKFOLDERS | FOS_PATHMUSTEXIST);
        pfd->SetTitle(title);
        if (SUCCEEDED(pfd->Show(owner))) {
            IShellItem* psi = nullptr;
            if (SUCCEEDED(pfd->GetResult(&psi))) {
                PWSTR psz = nullptr;
                if (SUCCEEDED(psi->GetDisplayName(SIGDN_FILESYSPATH, &psz)) && psz) {
                    out_path = psz;
                    CoTaskMemFree(psz);
                    ok = true;
                }
                psi->Release();
            }
        }
        pfd->Release();
    }
    return ok;
}

bool pick_data_win(HWND owner, std::wstring& out_path) {
    wchar_t buf[MAX_PATH * 4] = {0};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"GameMaker data.win (data.win)\0data.win\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = buf;
    ofn.nMaxFile = sizeof(buf) / sizeof(buf[0]);
    ofn.lpstrTitle = L"选择正版 UNDERTALE 的 data.win";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) {
        out_path = buf;
        return true;
    }
    return false;
}

std::wstring quote_arg(const std::wstring& a) {
    std::wstring q = L"\"";
    for (wchar_t c : a) {
        if (c == L'"') q += L"\\\"";
        else q += c;
    }
    q += L"\"";
    return q;
}

bool run_tool(const std::wstring& exe_path,
              const std::vector<std::wstring>& args,
              const std::wstring& work_dir,
              std::string& err_msg) {
    std::wstring cmd = quote_arg(exe_path);
    for (const auto& a : args) {
        cmd += L" ";
        cmd += quote_arg(a);
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE rd_pipe = nullptr, wr_pipe = nullptr;
    if (!CreatePipe(&rd_pipe, &wr_pipe, &sa, 0)) {
        err_msg = "创建进程管道失败";
        return false;
    }
    SetHandleInformation(rd_pipe, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr_pipe;
    si.hStdError = wr_pipe;

    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> cmd_buf(cmd.begin(), cmd.end());
    cmd_buf.push_back(L'\0');

    BOOL ok = CreateProcessW(
        exe_path.c_str(),
        cmd_buf.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        work_dir.empty() ? nullptr : work_dir.c_str(),
        &si,
        &pi);

    CloseHandle(wr_pipe);

    if (!ok) {
        CloseHandle(rd_pipe);
        err_msg = "启动工具失败: " + wide_to_utf8(exe_path);
        return false;
    }

    std::string pending;
    char buf[4096];
    DWORD bytes_read = 0;
    while (ReadFile(rd_pipe, buf, sizeof(buf), &bytes_read, nullptr) && bytes_read > 0) {
        pending.append(buf, bytes_read);
        size_t pos = 0;
        while (true) {
            size_t nl = pending.find('\n', pos);
            if (nl == std::string::npos) break;
            std::string line = pending.substr(pos, nl - pos);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) post_log("  " + line);
            pos = nl + 1;
        }
        pending.erase(0, pos);
    }
    if (!pending.empty()) {
        if (pending.back() == '\r') pending.pop_back();
        if (!pending.empty()) post_log("  " + pending);
    }

    CloseHandle(rd_pipe);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

    if (exit_code != 0) {
        err_msg = "工具退出码非 0 (" + std::to_string(exit_code) + "): " + wide_to_utf8(fs::path(exe_path).filename().wstring());
        return false;
    }
    return true;
}

void worker_thread(std::wstring input_w, std::wstring output_w, bool make_cia, bool make_layeredfs) {
    const std::wstring root = g_app.exe_dir;
    const std::wstring bin_dir = root + L"\\bin";
    const std::wstring fonts_dir = root + L"\\fonts";
    const std::wstring patches_dir = root + L"\\patches";
    const std::wstring runtime_dir = root + L"\\runtime";
    const std::wstring trans_dir = root + L"\\translations";

    std::error_code ec;
    fs::path in_path(input_w);
    fs::path pc_data, pc_dir;
    if (fs::is_directory(in_path, ec)) {
        pc_dir = in_path;
        pc_data = in_path / L"data.win";
    } else {
        pc_data = in_path;
        pc_dir = in_path.parent_path();
    }

    if (!fs::exists(pc_data, ec)) {
        post_done(false, "未找到 data.win: " + wide_to_utf8(pc_data.wstring()));
        return;
    }

    fs::path out_dir(output_w);
    fs::create_directories(out_dir, ec);
    if (ec) {
        post_done(false, "无法创建输出目录: " + wide_to_utf8(out_dir.wstring()));
        return;
    }

    wchar_t temp_base[MAX_PATH] = {0};
    GetTempPathW(MAX_PATH, temp_base);
    fs::path tmp_dir = fs::path(temp_base) / (L"ut3ds_cn_" + std::to_wstring(GetCurrentProcessId()));
    fs::remove_all(tmp_dir, ec);
    fs::create_directories(tmp_dir, ec);

    auto cleanup = [&]() {
        std::error_code cec;
        fs::remove_all(tmp_dir, cec);
    };

    std::string err_msg;

    // [1/4] xdelta3
    post_progress(10, "[1/4] 正在应用 3DS 双屏差分补丁 (xdelta3)...");
    post_log("[1/4] 应用 3DS 双屏补丁 (xdelta3)...");
    fs::path ds_data = tmp_dir / L"3ds_ds.data.win";
    if (!run_tool(
            bin_dir + L"\\xdelta3.exe",
            {L"-d", L"-f", L"-s", pc_data.wstring(), patches_dir + L"\\pc_to_3ds_ds.xdelta", ds_data.wstring()},
            bin_dir,
            err_msg)) {
        cleanup();
        post_done(false, err_msg);
        return;
    }

    // [2/4] C++ patcher
    post_progress(30, "[2/4] 正在合成中文字库、战斗按钮并注入汉化文本...");
    post_log("[2/4] 合成中文字库、战斗按钮并注入简体中文文本...");
    fs::path cn_in_dir = tmp_dir / L"cn_in";
    fs::create_directories(cn_in_dir, ec);
    fs::path cn_data = cn_in_dir / L"data.win";

    PatchPaths pp;
    pp.ds_data_win = wide_to_acp(ds_data.wstring());
    pp.out_data_win = wide_to_acp(cn_data.wstring());
    pp.zh_hans_json = wide_to_acp(trans_dir + L"\\zh_hans.json");
    pp.font_charsets_json = wide_to_acp(fonts_dir + L"\\font_charsets.json");
    pp.bdf_zh_hans = wide_to_acp(fonts_dir + L"\\fusion-pixel-12px-proportional-zh_hans.bdf");
    pp.bdf_latin = wide_to_acp(fonts_dir + L"\\fusion-pixel-12px-proportional-latin.bdf");
    pp.bdf_ja = wide_to_acp(fonts_dir + L"\\fusion-pixel-12px-proportional-ja.bdf");

    if (!patch_3ds_data_win(pp, [](const std::string& m) { post_log("  " + m); }, err_msg)) {
        cleanup();
        post_done(false, err_msg);
        return;
    }

    // Steam's UNDERTALE keeps its 208 mus_*.ogg tracks directly in the game root,
    // not in a mus/ subfolder. Older repacks may use mus/. Accept both, otherwise a
    // stock Steam install silently ships with no background music at all.
    std::error_code mec;
    bool has_mus = fs::is_directory(pc_dir / L"mus", mec);
    std::vector<fs::path> music_files;
    if (has_mus) {
        for (auto& e : fs::directory_iterator(pc_dir / L"mus", mec)) {
            if (e.is_regular_file(mec)) music_files.push_back(e.path());
        }
    }
    if (fs::is_directory(pc_dir, mec)) {
        for (auto& e : fs::directory_iterator(pc_dir, mec)) {
            if (!e.is_regular_file(mec)) continue;
            auto ext = e.path().extension().wstring();
            for (auto& c : ext) c = (wchar_t)std::towlower(c);
            if (ext == L".ogg" || ext == L".wav") music_files.push_back(e.path());
        }
    }
    if (!music_files.empty()) {
        has_mus = true;
        fs::create_directories(cn_in_dir / L"mus", mec);
        post_log("检测到正版音乐文件（" + std::to_string(music_files.size()) +
                 " 个），正在准备流式音频转换...");
        for (const auto& f : music_files) {
            fs::copy_file(f, cn_in_dir / L"mus" / f.filename(),
                          fs::copy_options::overwrite_existing, mec);
        }
    } else {
        post_log("提示：未检测到音乐文件，将仅打包内置音效（无背景音乐）。");
    }

    // [3/4] cinnamon-preprocessor
    post_progress(55, "[3/4] 正在通过 cinnamon-preprocessor 预处理 3DS 贴图与音频...");
    post_log("[3/4] 运行 cinnamon-preprocessor 预处理 3DS 资源...");
    fs::path romfs_dir = tmp_dir / L"romfs";
    std::vector<std::wstring> cp_args = {
        has_mus ? cn_in_dir.wstring() : cn_data.wstring(),
        L"--target", L"3ds",
        L"-o", romfs_dir.wstring()
    };
    if (has_mus) cp_args.push_back(L"--music-adpcm");

    if (!run_tool(bin_dir + L"\\cinnamon-preprocessor.exe", cp_args, bin_dir, err_msg)) {
        cleanup();
        post_done(false, err_msg);
        return;
    }

    fs::create_directories(romfs_dir / L"gfx", ec);
    fs::copy_file(runtime_dir + L"\\debugTinyFont.t3x", romfs_dir / L"gfx" / L"debugTinyFont.t3x", fs::copy_options::overwrite_existing, ec);
    if (fs::exists(pc_dir / L"credits.txt", ec)) {
        fs::copy_file(pc_dir / L"credits.txt", romfs_dir / L"credits.txt", fs::copy_options::overwrite_existing, ec);
    }
    if (fs::exists(pc_dir / L"options.ini", ec)) {
        fs::copy_file(pc_dir / L"options.ini", romfs_dir / L"options.ini", fs::copy_options::overwrite_existing, ec);
    } else {
        std::ofstream opt_out(romfs_dir / L"options.ini", std::ios::binary);
        opt_out << "[Windows]\r\nCreateTexturesOnDemand=0\r\n";
    }

    if (make_layeredfs || !make_cia) {
        post_progress(80, "正在导出 Luma3DS LayeredFS 补丁目录...");
        fs::path lfs_romfs = out_dir / L"luma" / L"titles" / L"00040000055D7400" / L"romfs";
        fs::remove_all(lfs_romfs, ec);
        fs::create_directories(lfs_romfs.parent_path(), ec);
        fs::copy(romfs_dir, lfs_romfs, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        post_log("已生成 LayeredFS 目录: " + wide_to_utf8((out_dir / L"luma").wstring()));
    }

    // [4/4] 3dstool + makerom
    if (make_cia) {
        post_progress(85, "[4/4] 正在打包 UNDERTALE_CN.cia (3dstool & makerom)...");
        post_log("[4/4] 打包 UNDERTALE_CN.cia...");

        fs::path exefs_dir = tmp_dir / L"exefs";
        fs::create_directories(exefs_dir, ec);
        fs::copy_file(runtime_dir + L"\\code.bin", exefs_dir / L"code.bin", fs::copy_options::overwrite_existing, ec);
        fs::copy_file(runtime_dir + L"\\icon.icn", exefs_dir / L"icon.icn", fs::copy_options::overwrite_existing, ec);

        fs::path exefs_bin = tmp_dir / L"exefs.bin";
        fs::path romfs_bin = tmp_dir / L"romfs.bin";
        fs::path cxi_bin = tmp_dir / L"undertale_cn.cxi";
        fs::path cia_out = out_dir / L"UNDERTALE_CN.cia";

        if (!run_tool(bin_dir + L"\\3dstool.exe",
                      {L"-cvtf", L"exefs", exefs_bin.wstring(), L"--header", runtime_dir + L"\\exefs_hdr.bin", L"--exefs-dir", exefs_dir.wstring()},
                      bin_dir, err_msg) ||
            !run_tool(bin_dir + L"\\3dstool.exe",
                      {L"-cvtf", L"romfs", romfs_bin.wstring(), L"--romfs-dir", romfs_dir.wstring()},
                      bin_dir, err_msg) ||
            !run_tool(bin_dir + L"\\3dstool.exe",
                      {L"-cvtf", L"cxi", cxi_bin.wstring(),
                       L"--header", runtime_dir + L"\\ncch.bin",
                       L"--exh", runtime_dir + L"\\exh.bin",
                       L"--logo", runtime_dir + L"\\logo.bin",
                       L"--exefs", exefs_bin.wstring(),
                       L"--romfs", romfs_bin.wstring(),
                       L"--not-encrypt"},
                      bin_dir, err_msg) ||
            !run_tool(bin_dir + L"\\makerom.exe",
                      {L"-ignoresign", L"-f", L"cia", L"-o", cia_out.wstring(), L"-i", cxi_bin.wstring() + L":0:0"},
                      bin_dir, err_msg)) {
            cleanup();
            post_done(false, err_msg);
            return;
        }

        uintmax_t cia_sz = fs::file_size(cia_out, ec);
        post_log("成功生成 CIA: " + wide_to_utf8(cia_out.wstring()) + " (" + std::to_string(cia_sz / (1024 * 1024)) + " MiB)");
    }

    cleanup();
    post_progress(100, "构建完成！");
    post_done(true, "构建成功！输出已保存至：" + wide_to_utf8(out_dir.wstring()));
}

void append_log(const std::wstring& line) {
    int len = GetWindowTextLengthW(g_app.edit_log);
    SendMessageW(g_app.edit_log, EM_SETSEL, len, len);
    std::wstring text = line + L"\r\n";
    SendMessageW(g_app.edit_log, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(text.c_str()));
    SendMessageW(g_app.edit_log, EM_SCROLLCARET, 0, 0);
}

void set_controls_enabled(bool en) {
    EnableWindow(g_app.edit_input, en);
    EnableWindow(g_app.btn_browse_dir, en);
    EnableWindow(g_app.btn_browse_file, en);
    EnableWindow(g_app.edit_output, en);
    EnableWindow(g_app.btn_browse_out, en);
    EnableWindow(g_app.chk_cia, en);
    EnableWindow(g_app.chk_layeredfs, en);
    EnableWindow(g_app.btn_start, en);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            g_app.hwnd = hwnd;
            HINSTANCE hInst = GetModuleHandleW(nullptr);

            g_app.title_font = CreateFontW(-18, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                           CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
            g_app.ui_font = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
            g_app.mono_font = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                          CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");

            auto set_font = [](HWND h, HFONT f) { SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE); };

            HWND hTitle = CreateWindowW(L"STATIC", L"UNDERTALE 3DS 汉化双屏版构建器 (Preprocessor)",
                                        WS_CHILD | WS_VISIBLE, 18, 14, 620, 26, hwnd, nullptr, hInst, nullptr);
            set_font(hTitle, g_app.title_font);

            HWND hSub = CreateWindowW(L"STATIC", L"选择正版 PC Steam 目录或 data.win，自动完成双屏补丁、简体中文化与 CIA 打包（无版权资源）",
                                      WS_CHILD | WS_VISIBLE, 18, 42, 620, 20, hwnd, nullptr, hInst, nullptr);
            set_font(hSub, g_app.ui_font);

            HWND hLblIn = CreateWindowW(L"STATIC", L"正版游戏目录 / data.win：",
                                        WS_CHILD | WS_VISIBLE, 18, 76, 180, 20, hwnd, nullptr, hInst, nullptr);
            set_font(hLblIn, g_app.ui_font);

            g_app.edit_input = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                               WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                               18, 98, 430, 26, hwnd, reinterpret_cast<HMENU>(IDC_EDIT_INPUT), hInst, nullptr);
            set_font(g_app.edit_input, g_app.ui_font);

            g_app.btn_browse_dir = CreateWindowW(L"BUTTON", L"选择目录...",
                                                 WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                                 456, 97, 90, 28, hwnd, reinterpret_cast<HMENU>(IDC_BTN_BROWSE_DIR), hInst, nullptr);
            set_font(g_app.btn_browse_dir, g_app.ui_font);

            g_app.btn_browse_file = CreateWindowW(L"BUTTON", L"选择文件...",
                                                  WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                                  552, 97, 90, 28, hwnd, reinterpret_cast<HMENU>(IDC_BTN_BROWSE_FILE), hInst, nullptr);
            set_font(g_app.btn_browse_file, g_app.ui_font);

            HWND hLblOut = CreateWindowW(L"STATIC", L"输出目录：",
                                         WS_CHILD | WS_VISIBLE, 18, 134, 180, 20, hwnd, nullptr, hInst, nullptr);
            set_font(hLblOut, g_app.ui_font);

            std::wstring def_out = g_app.exe_dir + L"\\output";
            g_app.edit_output = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", def_out.c_str(),
                                                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                                18, 156, 528, 26, hwnd, reinterpret_cast<HMENU>(IDC_EDIT_OUTPUT), hInst, nullptr);
            set_font(g_app.edit_output, g_app.ui_font);

            g_app.btn_browse_out = CreateWindowW(L"BUTTON", L"浏览...",
                                                 WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                                 552, 155, 90, 28, hwnd, reinterpret_cast<HMENU>(IDC_BTN_BROWSE_OUT), hInst, nullptr);
            set_font(g_app.btn_browse_out, g_app.ui_font);

            g_app.chk_cia = CreateWindowW(L"BUTTON", L"生成 CIA 安装包 (UNDERTALE_CN.cia)",
                                          WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                          18, 196, 260, 22, hwnd, reinterpret_cast<HMENU>(IDC_CHK_CIA), hInst, nullptr);
            set_font(g_app.chk_cia, g_app.ui_font);
            SendMessageW(g_app.chk_cia, BM_SETCHECK, BST_CHECKED, 0);

            g_app.chk_layeredfs = CreateWindowW(L"BUTTON", L"同时生成 Luma3DS LayeredFS 补丁目录",
                                                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                                290, 196, 280, 22, hwnd, reinterpret_cast<HMENU>(IDC_CHK_LAYEREDFS), hInst, nullptr);
            set_font(g_app.chk_layeredfs, g_app.ui_font);

            g_app.btn_start = CreateWindowW(L"BUTTON", L"开始构建 (Process)",
                                            WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                                            18, 230, 160, 34, hwnd, reinterpret_cast<HMENU>(IDC_BTN_START), hInst, nullptr);
            set_font(g_app.btn_start, g_app.ui_font);

            g_app.btn_open_out = CreateWindowW(L"BUTTON", L"打开输出目录",
                                               WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                               190, 230, 120, 34, hwnd, reinterpret_cast<HMENU>(IDC_BTN_OPEN_OUT), hInst, nullptr);
            set_font(g_app.btn_open_out, g_app.ui_font);

            g_app.lbl_status = CreateWindowW(L"STATIC", L"就绪 — 请选择正版 Steam 游戏目录或 data.win",
                                             WS_CHILD | WS_VISIBLE, 18, 276, 624, 20, hwnd, reinterpret_cast<HMENU>(IDC_LBL_STATUS), hInst, nullptr);
            set_font(g_app.lbl_status, g_app.ui_font);

            g_app.progress = CreateWindowExW(0, PROGRESS_CLASSW, nullptr,
                                             WS_CHILD | WS_VISIBLE | PBS_SMOOTH,
                                             18, 298, 624, 18, hwnd, reinterpret_cast<HMENU>(IDC_PROGRESS), hInst, nullptr);
            SendMessageW(g_app.progress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));

            g_app.edit_log = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                             WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL,
                                             18, 326, 624, 210, hwnd, reinterpret_cast<HMENU>(IDC_EDIT_LOG), hInst, nullptr);
            set_font(g_app.edit_log, g_app.mono_font);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            if (id == IDC_BTN_BROWSE_DIR) {
                std::wstring p;
                if (pick_folder(hwnd, L"选择正版 UNDERTALE 游戏目录（含 data.win）", p)) {
                    SetWindowTextW(g_app.edit_input, p.c_str());
                }
            } else if (id == IDC_BTN_BROWSE_FILE) {
                std::wstring p;
                if (pick_data_win(hwnd, p)) {
                    SetWindowTextW(g_app.edit_input, p.c_str());
                }
            } else if (id == IDC_BTN_BROWSE_OUT) {
                std::wstring p;
                if (pick_folder(hwnd, L"选择输出目录", p)) {
                    SetWindowTextW(g_app.edit_output, p.c_str());
                }
            } else if (id == IDC_BTN_OPEN_OUT) {
                std::wstring out = get_window_wstr(g_app.edit_output);
                if (!out.empty()) {
                    std::error_code ec;
                    fs::create_directories(fs::path(out), ec);
                    ShellExecuteW(hwnd, L"open", out.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                }
            } else if (id == IDC_BTN_START) {
                if (g_app.running.load()) return 0;
                std::wstring in_p = get_window_wstr(g_app.edit_input);
                std::wstring out_p = get_window_wstr(g_app.edit_output);
                if (in_p.empty()) {
                    MessageBoxW(hwnd, L"请先选择正版 UNDERTALE 目录或 data.win 文件！", L"提示", MB_ICONWARNING);
                    return 0;
                }
                if (out_p.empty()) {
                    out_p = g_app.exe_dir + L"\\output";
                    SetWindowTextW(g_app.edit_output, out_p.c_str());
                }
                bool make_cia = (SendMessageW(g_app.chk_cia, BM_GETCHECK, 0, 0) == BST_CHECKED);
                bool make_lfs = (SendMessageW(g_app.chk_layeredfs, BM_GETCHECK, 0, 0) == BST_CHECKED);
                if (!make_cia && !make_lfs) {
                    MessageBoxW(hwnd, L"请至少勾选一种输出格式（CIA 或 LayeredFS）。", L"提示", MB_ICONWARNING);
                    return 0;
                }

                SetWindowTextW(g_app.edit_log, L"");
                SendMessageW(g_app.progress, PBM_SETPOS, 0, 0);
                set_controls_enabled(false);
                g_app.running.store(true);
                struct WorkerArgs { std::wstring in_p, out_p; bool make_cia, make_lfs; };
                auto* wa = new WorkerArgs{in_p, out_p, make_cia, make_lfs};
                HANDLE ht = CreateThread(nullptr, 0, [](LPVOID p) -> DWORD {
                    std::unique_ptr<WorkerArgs> a(static_cast<WorkerArgs*>(p));
                    worker_thread(a->in_p, a->out_p, a->make_cia, a->make_lfs);
                    return 0;
                }, wa, 0, nullptr);
                if (ht) CloseHandle(ht);
            }
            return 0;
        }
        case WM_APP_LOG: {
            std::unique_ptr<std::string> s(reinterpret_cast<std::string*>(lParam));
            append_log(utf8_to_wide(*s));
            return 0;
        }
        case WM_APP_PROGRESS: {
            std::unique_ptr<std::string> s(reinterpret_cast<std::string*>(lParam));
            SendMessageW(g_app.progress, PBM_SETPOS, wParam, 0);
            SetWindowTextW(g_app.lbl_status, utf8_to_wide(*s).c_str());
            return 0;
        }
        case WM_APP_DONE: {
            std::unique_ptr<std::string> s(reinterpret_cast<std::string*>(lParam));
            bool ok = (wParam != 0);
            g_app.running.store(false);
            set_controls_enabled(true);
            std::wstring wmsg = utf8_to_wide(*s);
            SetWindowTextW(g_app.lbl_status, wmsg.c_str());
            append_log(wmsg);
            if (ok) {
                MessageBoxW(hwnd, wmsg.c_str(), L"构建完成", MB_ICONINFORMATION);
            } else {
                MessageBoxW(hwnd, wmsg.c_str(), L"构建失败", MB_ICONERROR);
            }
            return 0;
        }
        case WM_CLOSE: {
            if (g_app.running.load()) {
                MessageBoxW(hwnd, L"正在构建中，请等待当前任务完成。", L"提示", MB_ICONINFORMATION);
                return 0;
            }
            DestroyWindow(hwnd);
            return 0;
        }
        case WM_DESTROY: {
            if (g_app.title_font) DeleteObject(g_app.title_font);
            if (g_app.ui_font) DeleteObject(g_app.ui_font);
            if (g_app.mono_font) DeleteObject(g_app.mono_font);
            PostQuitMessage(0);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    SetProcessDPIAware();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    wchar_t exe_buf[MAX_PATH * 4] = {0};
    GetModuleFileNameW(nullptr, exe_buf, sizeof(exe_buf) / sizeof(exe_buf[0]));
    g_app.exe_dir = fs::path(exe_buf).parent_path().wstring();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW);
    wc.lpszClassName = L"UT3DSCNPreprocessorWnd";
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    RegisterClassExW(&wc);

    RECT rc{0, 0, 660, 554};
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&rc, style, FALSE);

    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"UNDERTALE 3DS 汉化双屏版构建器 (Preprocessor)",
        style, CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top,
        nullptr, nullptr, hInstance, nullptr);

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    CoUninitialize();
    return 0;
}
