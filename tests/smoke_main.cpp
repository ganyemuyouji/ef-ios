// smoke_main.cpp — 本机（Windows/zig c++ 或任意 clang++/g++）无头冒烟测试。
// 验证与 macOS/iOS 无关的引擎核心路径：
//   1) 遍历 asset_root/scr/*.sc 全部脚本：解析 → Runtime 指令分发 → 暂停语义
//      （.message 翻转 / .wait 计时 / .select 暂停+跳转）推进至 .end
//   2) save/load 存读档往返
//   3) decode_png 解码一张真实 PNG（zlib inflate + 反过滤）
// 用法: efsmoke <asset_root> [png_path]
// 退出码 0=全过；非 0=失败数。
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include "../engine/efcore/runtime/runtime.h"
#include "../engine/efcore/resource/resource.h"

using namespace efcore;

namespace {

std::vector<std::uint8_t> read_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

// 驱动一个脚本至 .end：自动应答 .wait（立即清零）与 .select（恒选第 0 项）。
// 返回该脚本对话条数；出错时输出诊断并返回 -1。
int drive_script(runtime::Runtime& rt, const std::string& name) {
    if (!rt.start(name)) {
        std::fprintf(stderr, "[FAIL] %s: start: %s\n", name.c_str(), rt.error().c_str());
        return -1;
    }
    int steps = 0;
    std::set<std::string> lines;
    while (!rt.finished() && steps < 100000) {
        if (!rt.advance()) {
            std::fprintf(stderr, "[FAIL] %s: advance: %s\n", name.c_str(), rt.error().c_str());
            return -1;
        }
        ++steps;
        if (rt.text_valid() && !rt.text().content.empty())
            lines.insert(rt.text().speaker + "|" + rt.text().content);
        if (rt.pending_wait_ms() > 0) rt.clear_wait();
        if (!rt.choices().empty()) rt.select(0);  // 恒选第一项，验证跳转路径
    }
    if (!rt.finished()) {
        std::fprintf(stderr, "[FAIL] %s: 步数上限内未到 .end（可能死循环）\n", name.c_str());
        return -1;
    }
    return static_cast<int>(lines.size());
}

}  // namespace

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);  // 诊断期禁缓冲：异常中止也不丢输出
    if (argc < 2) {
        std::fprintf(stderr, "用法: efsmoke <asset_root> [png_path]\n");
        return 2;
    }
    const std::string root = argv[1];
    int failures = 0;

    // —— 1. 全量脚本驱动（每脚本独立 Runtime，互不串状态）——
    const std::string scr_dir = root + "/scr";
    int scripts = 0, total_lines = 0;
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(scr_dir, ec)) {
        if (ec) break;
        if (!e.is_regular_file() || e.path().extension() != ".sc") continue;
        const std::string name = e.path().stem().string();
        runtime::Runtime rt(root);
        int n;
        try {
            n = drive_script(rt, name);
        } catch (const std::exception& ex) {
            std::fprintf(stderr, "[FAIL] %s: 异常 %s\n", name.c_str(), ex.what());
            ++failures;
            continue;
        }
        if (n < 0) { ++failures; continue; }
        ++scripts;
        total_lines += n;
    }
    if (ec) std::fprintf(stderr, "[FAIL] 目录遍历失败 %s: %s\n", scr_dir.c_str(), ec.message().c_str());
    std::printf("[info] 脚本: %d 个跑通, 对话 %d 条\n", scripts, total_lines);
    if (scripts == 0 || total_lines == 0) {
        std::fprintf(stderr, "[FAIL] 无任何对话产出——解析/分发链路断\n");
        ++failures;
    }

    // —— 2. save/load 往返（挂在最后一个成功脚本的状态上做一次）——
    {
        runtime::Runtime rt(root);
        if (rt.start("300_01")) {
            const std::string save_path = "build/smoke_save.txt";
            std::filesystem::create_directories("build");
            if (!rt.save(1, save_path)) { std::fprintf(stderr, "[FAIL] save\n"); ++failures; }
            else if (!rt.load(1, save_path)) { std::fprintf(stderr, "[FAIL] load\n"); ++failures; }
            else std::printf("[info] save/load 往返 OK\n");
        }
    }

    // —— 3. PNG 解码（可选参数）——
    if (argc >= 3) {
        const auto png = read_file(argv[2]);
        if (png.empty()) { std::fprintf(stderr, "[FAIL] 读不到 PNG: %s\n", argv[2]); ++failures; }
        else {
            try {
                const auto bmp = resource::decode_png(png.data(), png.size());
                if (bmp.width == 0 || bmp.height == 0 || bmp.rgba.empty()) {
                    std::fprintf(stderr, "[FAIL] decode_png 空结果: %s\n", argv[2]);
                    ++failures;
                } else {
                    std::printf("[info] PNG %s: %ux%u RGBA\n", argv[2],
                                (unsigned)bmp.width, (unsigned)bmp.height);
                }
            } catch (const std::exception& ex) {
                std::fprintf(stderr, "[FAIL] decode_png 异常 %s: %s\n", argv[2], ex.what());
                ++failures;
            }
        }
    }

    std::printf(failures == 0 ? "[SMOKE] ALL PASS\n" : "[SMOKE] %d FAILURE(S)\n", failures);
    return failures == 0 ? 0 : 1;
}
