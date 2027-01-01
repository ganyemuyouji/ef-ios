#pragma once

// Runtime — 把文本指令脚本驱动为可渲染的剧情状态。
// Runtime 自身实现 script::Host：VM 每条指令经 on_directive 下发，
// .message/.wait 返回 false 请求暂停，外壳渲染/计时后再次 run() 续行。
// 资产为解包后的明文目录（import/），设备端无 PAZ/解密依赖。

#include "../script/script_vm.h"

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace efcore {
namespace runtime {

// 画面图层（背景/立绘/面板/前景特效共用）
struct Layer {
    std::string name;            // 层名（.stage 首参；"*" 为默认层）
    std::string texture;         // 贴图文件名（相对资产根）
    int x = 0, y = 0;
    bool visible = true;
};

// 当前文字框内容
struct TextLine {
    std::string speaker;         // 角色名（旁白为空）
    std::string content;         // 文本（UTF-8）
};

// 选择肢：文本 + 跳转目标标签
struct Choice {
    std::string text;   // 选项显示文本
    std::string label;  // 被选中时跳转的标签（可为空）
};

// 音频状态（外壳据此起停播放器）
struct AudioState {
    std::string bgm;
    std::string se;
    std::string voice;
    float bgm_volume = 1.0f;
    float se_volume = 1.0f;
    float voice_volume = 1.0f;
};

class Runtime final : public script::Host {
public:
    // asset_root 为 import/ 目录；scr 目录在其中。
    explicit Runtime(std::string asset_root);

    // 加载并开始运行一个脚本（UTF-8 .sc 文件名，如 "300_01"）。
    bool start(const std::string& script_name);

    // 继续推进至下一个暂停点（.message 已显示 / .wait 到期需外壳调 resume_wait）。
    bool advance();
    bool finished() const { return vm_.finished(); }
    const std::string& error() const { return error_; }

    // 设置资产根目录（Swift 侧导入游戏后传入；设备端只读明文资产）。
    void set_asset_root(const std::string& root);

    // 画面/音频状态（供外壳渲染）
    const std::vector<Layer>& layers() const { return layers_; }
    const TextLine& text() const { return text_; }
    bool text_valid() const { return text_valid_; }
    const AudioState& audio() const { return audio_; }

    // 演出事件（外壳消费）：.shakeScreen 触发一次抖动；.movie 携带视频文件名（"*"=停止）
    bool take_shake() { const bool s = shake_pending_; shake_pending_ = false; return s; }
    const std::string& movie_file() const { return movie_file_; }
    float bgm_volume() const { return audio_.bgm_volume; }
    float se_volume() const { return audio_.se_volume; }
    float voice_volume() const { return audio_.voice_volume; }

    // .wait 累积的等待毫秒数（0=无）；外壳计时结束后调 clear_wait()
    int pending_wait_ms() const { return pending_wait_ms_; }
    void clear_wait() { pending_wait_ms_ = 0; }

    // .select 收集的选择肢；外壳展示后调 select(i) 记录选择，再 advance 续行并跳转
    const std::vector<Choice>& choices() const { return choices_; }
    void select(int index) { selected_ = index; }  // 不清空 choices_，供 VM 重执行 .select 时查找目标标签

    // 存档/读档：保存/恢复完整运行时状态（含 VM、图层、音频、文本、选择肢、全局变量等）。
    bool save(int slot, const std::string& path);
    bool load(int slot, const std::string& path);

    // 兼容旧版：仅保存/读取全局变量（JSON 行格式 key=value）。
    bool save_globals(const std::string& path);
    bool load_globals(const std::string& path);

    // 音量设置（供外壳调用，作用于 AudioState）。
    void set_bgm_volume(float v) { audio_.bgm_volume = v; }
    void set_se_volume(float v) { audio_.se_volume = v; }
    void set_voice_volume(float v) { audio_.voice_volume = v; }

    // 状态查询（供外壳 UI 显示保存/读档确认等）。
    // const std::string& error() const { return error_; } // 重复定义，已在 line 60 处声明

    // —— script::Host ——
    // 返回 false：指令已生效但需要暂停（.message/.wait）；再次 advance 会重试并通过。
    bool on_directive(const std::string& name, const std::string& args) override;

private:
    void handle_stage(const std::string& args);
    void handle_message(const std::string& args);
    script::Script expand_includes(script::Script sc);  // #include 原位展开

    std::string asset_root_;
    script::Vm vm_;
    script::Script current_;
    std::vector<Layer> layers_;
    TextLine text_;
    bool text_valid_ = false;
    AudioState audio_;
    bool shake_pending_ = false;
    std::string movie_file_;
    std::string pending_chain_;  // .chain 待加载的下一章脚本
    int pending_wait_ms_ = 0;
    std::vector<Choice> choices_;
    int selected_ = -1;
    std::unordered_map<std::string, std::int64_t> globals_;
    bool line_shown_ = false;      // .message 翻转：false→显示并暂停，true→放行并复位
    bool wait_active_ = false;     // .wait 翻转：同上
    std::string error_;
    int unknown_directives_ = 0;   // 宽容跳过计数（诊断用）

    // 序列化/反序列化（JSON 格式，用于完整存档/读档）
    friend std::string serialize_runtime(const Runtime& rt);
    friend bool deserialize_runtime(const std::string& json_str, Runtime& rt);
};

} // namespace runtime
} // namespace efcore
