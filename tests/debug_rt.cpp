// debug_rt.cpp — 探针 2：驱动 Runtime::start + advance，打印状态定位 0 对话根因。
// 用法: dbgrt <asset_root> <script_name>
#include <cstdio>

#include "../engine/efcore/runtime/runtime.h"

int main(int argc, char** argv) {
    if (argc < 3) { std::fprintf(stderr, "用法: dbgrt <asset_root> <script>\n"); return 2; }
    efcore::runtime::Runtime rt(argv[1]);
    std::printf("start=%d\n", (int)rt.start(argv[2]));
    for (int i = 0; i < 10 && !rt.finished(); ++i) {
        const bool adv = rt.advance();
        std::printf("step %d: adv=%d finished=%d text_valid=%d text=[%.40s] audio_bgm=[%s]\n",
                    i, (int)adv, (int)rt.finished(), (int)rt.text_valid(),
                    rt.text_valid() ? rt.text().content.c_str() : "",
                    rt.audio().bgm.c_str());
        if (!adv) { std::printf("advance error: %s\n", rt.error().c_str()); break; }
        if (rt.pending_wait_ms() > 0) rt.clear_wait();
        if (!rt.choices().empty()) rt.select(0);
    }
    std::printf("final: finished=%d error=[%s]\n", (int)rt.finished(), rt.error().c_str());
    return 0;
}
