// save_load_test.cpp — 存档/读档端到端闭环验证
// 流程：启动→推进N条→存档→记录状态→新建Runtime→读档→比对状态→继续推进验证连续性
#include <cstdio>
#include <string>

#include "../../../engine/efcore/runtime/runtime.h"

static void run_to(efcore::runtime::Runtime& rt, int target, std::string& last, int& shown) {
    for (int i = 0; i < 5000 && !rt.finished(); ++i) {
        if (!rt.advance()) { std::printf("[run_to] advance error: %s\n", rt.error().c_str()); return; }
        if (rt.text_valid() && !rt.text().content.empty() && rt.text().content != last) {
            last = rt.text().content; ++shown;
        }
        if (shown >= target) return;
        if (rt.pending_wait_ms() > 0) rt.clear_wait();
        if (!rt.choices().empty()) rt.select(0);
    }
}

int main() {
    const char* root = "../../import";

    // ===== 阶段1：启动并推进 8 条 =====
    efcore::runtime::Runtime rt1(root);
    if (!rt1.start("300_01")) { std::printf("start 失败\n"); return 1; }
    std::string last; int shown = 0;
    run_to(rt1, 8, last, shown);
    std::printf("[1] 推进至 %d 条 | speaker=[%s] text=[%.40s] | layers=%d bgm=[%s]\n",
                shown, rt1.text().speaker.c_str(), rt1.text().content.c_str(),
                (int)rt1.layers().size(), rt1.audio().bgm.c_str());

    // ===== 阶段2：存档 =====
    if (!rt1.save(1, "slot1_test.sav")) { std::printf("[2] 存档失败: %s\n", rt1.error().c_str()); return 1; }
    std::printf("[2] 存档成功 -> slot1_test.sav\n");

    // 记录存档时刻状态（用于比对）
    const std::string save_speaker = rt1.text().speaker;
    const std::string save_text = rt1.text().content;
    const std::string save_bgm = rt1.audio().bgm;
    const size_t save_layers = rt1.layers().size();

    // ===== 阶段3：继续推进 5 条（改变状态，模拟"存档后玩了一会儿"）=====
    run_to(rt1, shown + 5, last, shown);
    std::printf("[3] 继续推进至 %d 条 | text=[%.40s] | bgm=[%s]\n",
                shown, rt1.text().content.c_str(), rt1.audio().bgm.c_str());

    // ===== 阶段4：新建 Runtime 读档 =====
    efcore::runtime::Runtime rt2(root);
    if (!rt2.load(1, "slot1_test.sav")) { std::printf("[4] 读档失败: %s\n", rt2.error().c_str()); return 1; }
    std::printf("[4] 读档成功 | speaker=[%s] text=[%.40s] | layers=%d bgm=[%s]\n",
                rt2.text().speaker.c_str(), rt2.text().content.c_str(),
                (int)rt2.layers().size(), rt2.audio().bgm.c_str());

    // ===== 阶段5：状态比对 =====
    int fails = 0;
    if (rt2.text().speaker != save_speaker) { std::printf("[5] FAIL speaker: [%s] != [%s]\n", rt2.text().speaker.c_str(), save_speaker.c_str()); ++fails; }
    if (rt2.text().content != save_text) { std::printf("[5] FAIL text: [%s] != [%s]\n", rt2.text().content.c_str(), save_text.c_str()); ++fails; }
    if (rt2.audio().bgm != save_bgm) { std::printf("[5] FAIL bgm: [%s] != [%s]\n", rt2.audio().bgm.c_str(), save_bgm.c_str()); ++fails; }
    if (rt2.layers().size() != save_layers) { std::printf("[5] FAIL layers: %d != %d\n", (int)rt2.layers().size(), (int)save_layers); ++fails; }
    if (rt2.finished()) { std::printf("[5] FAIL 读档后不应为 finished\n"); ++fails; }
    if (fails == 0) std::printf("[5] 状态比对全部一致 ✓\n");

    // ===== 阶段6：读档后继续推进，验证剧情连续 =====
    std::string last2 = rt2.text().content; int shown2 = 0;
    // 先把存档时已显示的当前句放行（点按语义）
    for (int i = 0; i < 5000 && !rt2.finished(); ++i) {
        if (!rt2.advance()) { std::printf("[6] advance error: %s\n", rt2.error().c_str()); break; }
        if (rt2.text_valid() && !rt2.text().content.empty() && rt2.text().content != last2) {
            last2 = rt2.text().content; ++shown2;
            std::printf("[6] 续进第 %d 条 | text=[%.50s]\n", shown2, last2.c_str());
            break;  // 验证能推进到下一条即可
        }
        if (rt2.pending_wait_ms() > 0) rt2.clear_wait();
        if (!rt2.choices().empty()) rt2.select(0);
    }
    if (shown2 > 0) std::printf("[6] 读档后剧情可继续 ✓\n");
    else { std::printf("[6] FAIL 读档后无法推进\n"); ++fails; }

    std::printf("==== 总失败数: %d ====\n", fails);
    return fails == 0 ? 0 : 1;
}
