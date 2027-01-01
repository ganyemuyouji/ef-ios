#pragma once

// ef (minori) .sc 文本指令脚本解释器 — 与 tools/sc/sc_parser.py 对齐。
//
// 行语法（GBK 源文件，读入后转为 UTF-8）：
//   [label]  /  [label].dir args  /  .dir args  /  #include <file>
// 控制流：.goto/.if <var> <op> <val> <label>/.label/.end；
// 对话：.message <ms> <voice-id> <@角色名> <文本…>。
// 引擎指令经 Host 回调下发（绘制/音频/等待由外壳实现）。

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace efcore {
namespace script {

struct Line {
    std::vector<std::string> labels;   // 行首 [label]（可多个）
    std::string directive;             // 不含点；空串=纯标签行
    std::string args;                  // 指令参数原文（UTF-8）
};

struct Script {
    std::string name;
    std::vector<Line> lines;
    std::unordered_map<std::string, std::size_t> labels;  // [x] 与 .label X
};

// 解析 UTF-8 源文本（GBK→UTF-8 由解包管线完成，见 tools/data）；
// 未知指令按宽容策略保留原样（运行时跳过并告警）。
Script parse_utf8(const std::string& utf8_bytes, const std::string& name);

// 宿主回调：返回 true 表示已消费；.wait/.message 等可返回 false 请求暂停。
struct Host {
    // name: 指令名（不含点）；args: 参数原文。缺省实现忽略一切。
    virtual ~Host() = default;
    virtual bool on_directive(const std::string& name, const std::string& args) {
        (void)name; (void)args; return true;
    }
};

// VM 可序列化状态快照（存档/读档用）
struct VmState {
    std::string script_name;
    std::size_t pc = 0;
    std::unordered_map<std::string, std::int64_t> vars;
    bool paused = false;
    bool finished = false;
    std::string error;
};

class Vm {
public:
    explicit Vm(Host& host) : host_(host) {}

    void load(Script s);
    // 运行至 .end/文件尾/暂停/跳转等待；返回 false 表示出错（见 error()）。
    bool run();
    bool paused() const { return paused_; }
    bool finished() const { return finished_; }
    const std::string& error() const { return error_; }

    // 状态快照（存档/读档用）
    VmState get_state() const;
    void restore_state(const VmState& st);

    // 全局变量（.setGlobal/.if 共用；跨脚本存活由外壳持久化）
    void set_var(std::string name, std::int64_t v) { vars_[std::move(name)] = v; }
    std::int64_t get_var(const std::string& name) const;

    // 由 Host 调用：跳转到指定标签（用于 .select 选项跳转等）
    bool jump_to(const std::string& label) { return jump(label); }

private:
    Host& host_;
    Script script_;
    std::size_t pc_ = 0;
    std::unordered_map<std::string, std::int64_t> vars_;
    bool paused_ = false;
    bool finished_ = false;
    std::string error_;

    bool step();                       // 执行一行；false=出错
    bool jump(const std::string& label);
    // .if <var> <op> <val> <label>；op ∈ == != <= >= < >
    bool exec_if(const std::string& args);
};

} // namespace script
} // namespace efcore
