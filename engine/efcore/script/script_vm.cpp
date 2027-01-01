// ef (minori) .sc 文本指令脚本解释器 — 实现。见 script_vm.h。

#include "script_vm.h"

namespace efcore {
namespace script {

namespace {

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' ||
                          s.back() == '\r')) s.remove_suffix(1);
    return s;
}

// 取一行内首个空白分隔的词，rest 指向其余部分（已去左侧空白）。
std::string first_word(std::string_view s, std::string_view* rest) {
    std::size_t i = 0;
    while (i < s.size() && s[i] != ' ' && s[i] != '\t') ++i;
    std::string w(s.substr(0, i));
    if (rest) {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
        *rest = s.substr(i);
    }
    return w;
}

bool starts_with(std::string_view s, std::string_view p) {
    return s.size() >= p.size() && s.compare(0, p.size(), p) == 0;
}

} // namespace

Script parse_utf8(const std::string& utf8_bytes, const std::string& name) {
    Script sc;
    sc.name = name;
    std::size_t pos = 0;
    while (pos < utf8_bytes.size()) {
        std::size_t eol = utf8_bytes.find('\n', pos);
        if (eol == std::string::npos) eol = utf8_bytes.size();
        std::string_view raw(utf8_bytes.data() + pos, eol - pos);
        pos = eol + 1;

        Line ln;
        std::string_view s = trim(raw);
        while (starts_with(s, "[")) {
            std::size_t end = s.find(']');
            if (end == std::string_view::npos) break;
            ln.labels.emplace_back(s.substr(1, end - 1));
            s = trim(s.substr(end + 1));
        }
        if (!s.empty()) {
            if (s.front() == '#' || s.front() == '.') {
                ln.directive = first_word(s.substr(1), nullptr);
                ln.args = std::string(trim(s.substr(1 + ln.directive.size())));
            } else {
                ln.args = std::string(s);   // 裸文本：宽容保留，运行时告警
            }
        }
        if (ln.labels.empty() && ln.directive.empty() && ln.args.empty()) continue;
        for (const auto& lb : ln.labels)
            sc.labels.emplace(lb, sc.lines.size());
        if (ln.directive == "label") {
            std::string lb = first_word(ln.args, nullptr);
            if (!lb.empty()) sc.labels.emplace(lb, sc.lines.size());
        }
        sc.lines.push_back(std::move(ln));
    }
    return sc;
}

std::int64_t Vm::get_var(const std::string& name) const {
    auto it = vars_.find(name);
    return it == vars_.end() ? 0 : it->second;   // 未定义按 0（引擎惯例）
}

void Vm::load(Script s) {
    script_ = std::move(s);
    pc_ = 0;
    paused_ = finished_ = false;
    error_.clear();
}

VmState Vm::get_state() const {
    VmState st;
    st.script_name = script_.name;
    st.pc = pc_;
    st.vars = vars_;
    st.paused = paused_;
    st.finished = finished_;
    st.error = error_;
    return st;
}

void Vm::restore_state(const VmState& st) {
    // 脚本本体不恢复（pc 对应当前已加载脚本）；恢复位置/变量/标志
    pc_ = st.pc;
    vars_ = st.vars;
    paused_ = st.paused;
    finished_ = st.finished;
    error_ = st.error;
}

bool Vm::jump(const std::string& label) {
    auto it = script_.labels.find(label);
    if (it == script_.labels.end()) {
        error_ = "未定义标签: " + label;
        return false;
    }
    pc_ = it->second;
    return true;
}

bool Vm::exec_if(const std::string& args) {
    std::string_view s = args;
    const std::string var = first_word(s, &s);
    const std::string op = first_word(s, &s);
    const std::string val = first_word(s, &s);
    const std::string target = first_word(s, &s);
    if (var.empty() || op.empty() || target.empty()) {
        error_ = ".if 参数不足: " + args;
        return false;
    }
    const std::int64_t lhs = get_var(var);
    std::int64_t rhs = 0;
    try { rhs = std::stoll(val); } catch (...) { rhs = get_var(val); }
    bool take;
    if (op == "==") take = lhs == rhs;
    else if (op == "!=") take = lhs != rhs;
    else if (op == "<") take = lhs < rhs;
    else if (op == ">") take = lhs > rhs;
    else if (op == "<=") take = lhs <= rhs;
    else if (op == ">=") take = lhs >= rhs;
    else { error_ = ".if 未知比较符: " + op; return false; }
    return take ? jump(target) : true;
}

bool Vm::step() {
    if (pc_ >= script_.lines.size()) {
        finished_ = true;
        return true;
    }
    const Line& ln = script_.lines[pc_++];
    if (ln.directive.empty()) return true;      // 纯标签行
    if (ln.directive == "goto") return jump(first_word(ln.args, nullptr));
    if (ln.directive == "if")   return exec_if(ln.args);
    if (ln.directive == "end")  { finished_ = true; return true; }
    if (ln.directive == "label" || ln.directive == "pragma") return true;
    // 其余引擎指令（含 #include）交宿主；false = 请求暂停并重试本行
    if (!host_.on_directive(ln.directive, ln.args)) {
        --pc_;
        paused_ = true;
    }
    return true;
}

bool Vm::run() {
    paused_ = false;   // 每次进入 run() 即一次新的推进：上次暂停的指令（pc 已回退）被重试
    while (!paused_ && !finished_) {
        if (!step()) return false;      // error_ 已设置
    }
    return true;
}

} // namespace script
} // namespace efcore
