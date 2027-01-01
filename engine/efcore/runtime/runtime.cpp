// Runtime — 实现。见 runtime.h。

#include "runtime.h"
#include "runtime_save_load.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace efcore {
namespace runtime {

namespace {

std::string first_token(const std::string& s) {
    std::size_t i = 0;
    while (i < s.size() && s[i] != ' ' && s[i] != '\t') ++i;
    return s.substr(0, i);
}

std::string rest_after(const std::string& s, std::size_t n) {
    std::size_t i = n;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    return s.substr(i);
}

int to_int(const std::string& s, int def = 0) {
    try { return std::stoi(s); } catch (...) { return def; }
}

} // namespace

Runtime::Runtime(std::string asset_root)
    : asset_root_(std::move(asset_root)), vm_(*this) {}

void Runtime::set_asset_root(const std::string& root) {
    asset_root_ = root;
}

bool Runtime::start(const std::string& script_name) {
    std::ifstream f(asset_root_ + "/scr/" + script_name + ".sc", std::ios::binary);
    if (!f) {
        error_ = "无法打开脚本: " + script_name;
        return false;
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    current_ = expand_includes(script::parse_utf8(ss.str(), script_name));
    layers_.clear();
    text_ = TextLine{};
    text_valid_ = false;
    audio_ = AudioState{};
    pending_wait_ms_ = 0;
    line_shown_ = wait_active_ = false;
    error_.clear();
    vm_.load(current_);
    return advance();
}

// #include <file.sc> 原位展开（一行换入整个子脚本行集，并重建标签表）。
// 递归深度按 ef 实际使用（≤2 层）不设防；找不到被包含文件时保留原行并计数。
// 注意：parse_utf8 会剥掉 '#'，此处指令名是 "include" 而非 "#include"。
// 无 include 的脚本（绝大多数）零拷贝原样返回——绝不能先 move 再判断。
script::Script Runtime::expand_includes(script::Script sc) {
    bool has_include = false;
    for (const auto& ln : sc.lines)
        if (ln.directive == "include") { has_include = true; break; }
    if (!has_include) return sc;

    bool changed = false;
    std::vector<script::Line> out;
    out.reserve(sc.lines.size());
    for (auto& ln : sc.lines) {
        if (ln.directive == "include") {
            const std::string inc = first_token(ln.args);
            std::ifstream f(asset_root_ + "/scr/" + inc, std::ios::binary);
            if (f) {
                std::ostringstream ss;
                ss << f.rdbuf();
                script::Script sub = expand_includes(script::parse_utf8(ss.str(), inc));
                out.insert(out.end(), sub.lines.begin(), sub.lines.end());
                changed = true;
                continue;
            }
        }
        out.push_back(std::move(ln));
    }
    sc.lines = std::move(out);
    sc.labels.clear();
    for (std::size_t i = 0; i < sc.lines.size(); ++i) {
        for (const auto& lb : sc.lines[i].labels) sc.labels.emplace(lb, i);
        if (sc.lines[i].directive == "label") {
            const std::string lb = first_token(sc.lines[i].args);
            if (!lb.empty()) sc.labels.emplace(lb, i);
        }
    }
    return sc;
}

bool Runtime::advance() {
    if (!vm_.run()) {
        error_ = vm_.error();
        return false;
    }
    // 处理章节跳转：如果有待处理的 .chain，加载下一章并继续运行到首个暂停点
    if (!pending_chain_.empty()) {
        const std::string next = pending_chain_;
        pending_chain_.clear();
        if (!start(next.substr(0, next.find('.')))) return false;
        // 新章节已加载，继续运行直到首个暂停点（.message/.wait/.select 等）
        if (!vm_.run()) {
            error_ = vm_.error();
            return false;
        }
    }
    return true;
}

bool Runtime::on_directive(const std::string& name, const std::string& args) {
    if (std::getenv("EFDBG"))
        std::fprintf(stderr, "[dir] %s shown=%d\n", name.c_str(), (int)line_shown_);
    if (name == "stage")        { handle_stage(args); return true; }
    if (name == "chain")        { pending_chain_ = first_token(args); return true; }
    if (name == "message") {
        if (!line_shown_) {
            const TextLine prev = text_;
            handle_message(args);   // 首次：显示文本，置 line_shown_=true
            if (text_.content.empty() || text_.content == "\a") {
                //  = 提示音标记行（原作不显示文本）；保留上一条可见文本并直接放行
                text_ = prev;
                line_shown_ = false;
                return true;
            }
            return false;           // 暂停，等外壳渲染后再 advance 续行
        }
        line_shown_ = false;        // 重试：放行并复位（翻转语义）
        return true;
    }
    if (name == "wait") {
        if (!wait_active_) {
            pending_wait_ms_ += to_int(first_token(args));
            wait_active_ = true;
            return false;               // 暂停，外壳计时后 advance 续行
        }
        wait_active_ = false;           // 重试放行；ms 保留至 clear_wait()
        return true;
    }
    if (name == "playBGM")      { audio_.bgm = first_token(args); return true; }
    if (name == "playSE" || name == "playSE2")
                                { audio_.se = first_token(args); return true; }
    if (name == "playVoice")    { audio_.voice = first_token(args); return true; }
    if (name == "select") {
        if (selected_ >= 0) {
            // 用户已做选择：跳转到对应标签，然后清空
            const auto& c = choices_[selected_];
            selected_ = -1;
            choices_.clear();
            if (c.label.empty()) return true;  // 防御：无标签选择肢不跳转（当前脚本未出现）
            return vm_.jump_to(c.label);
        }
        // 首次触发：解析 "文本:label 文本2:label2 ..."，收集选择肢，暂停等待外壳
        choices_.clear();
        std::istringstream iss(args);
        std::string token;
        while (iss >> token) {
            auto pos = token.find(':');
            if (pos != std::string::npos) {
                choices_.push_back(Choice{token.substr(0, pos), token.substr(pos + 1)});
            } else {
                choices_.push_back(Choice{token, ""});
            }
        }
        return false;  // 暂停，外壳展示选择肢后调用 select(i) 再 advance
    }
    if (name == "movie") {
        audio_.se.clear();
        // 格式：.movie 0 <file.avi> 800 600 <f|t>——文件名是第 2 段（首段是编号）
        const std::string t0 = first_token(args);
        const std::string f = first_token(rest_after(args, t0.size()));
        movie_file_ = (f.empty() || f == "*") ? "" : f;  // 外壳据变化起停 AVPlayer
        return true;
    }
    if (name == "shakeScreen")  { shake_pending_ = true; return true; }
    // transition/panel/screen/overlay/effect/chain/pragma/#include 等暂不影响核心状态
    if (name == "setGlobal")    { globals_[first_token(args)] = 1; return true; }
    ++unknown_directives_;      // 宽容跳过（引擎同样忽略未知指令）
    return true;
}

void Runtime::handle_stage(const std::string& args) {
    // .stage <层|*> <贴图.png> <x> <y>
    const std::string layer_name = first_token(args);
    const std::string rest = rest_after(args, layer_name.size());
    const std::string texture = first_token(rest);
    const std::string rest2 = rest_after(rest, texture.size());
    Layer* target = nullptr;
    for (auto& l : layers_)
        if (l.name == layer_name) { target = &l; break; }
    if (!target) {
        layers_.push_back(Layer{});
        target = &layers_.back();
        target->name = layer_name;
    }
    target->texture = texture;
    target->visible = !texture.empty();
    const std::string xs = first_token(rest2);
    const std::string ys = first_token(rest_after(rest2, xs.size()));
    target->x = xs == "*" ? target->x : to_int(xs, target->x);
    target->y = ys == "*" ? target->y : to_int(ys, target->y);
}

void Runtime::handle_message(const std::string& args) {
    // 三形态：4段 ms voice-id(含'-') 角色(@/#可选) 文本；3段 ms 角色 文本；2段 ms 文本（旁白）。
    // 文本取"余下整段"而非第 N 个词——文本本身可含空格（如 'Come on'），
    // 旧实现按第 4 个词截断会丢内容（全 89 脚本比对实证 9 行受损）。
    std::string tok[3];
    std::size_t end[3];
    int n = 0;
    std::size_t i = 0;
    while (n < 3 && i < args.size()) {
        while (i < args.size() && (args[i] == ' ' || args[i] == '\t')) ++i;
        std::size_t j = i;
        while (j < args.size() && args[j] != ' ' && args[j] != '\t') ++j;
        if (j > i) { tok[n] = args.substr(i, j - i); end[n] = j; ++n; }
        i = j;
    }
    if (!line_shown_) {
        auto rest = [&](std::size_t from) {
            std::size_t k = from;
            while (k < args.size() && (args[k] == ' ' || args[k] == '\t')) ++k;
            return args.substr(k);
        };
        auto strip = [](std::string s) {
            if (!s.empty() && (s[0] == '@' || s[0] == '#')) s.erase(0, 1);
            return s;   // @千寻/#千寻 → 千寻（@/# 同为角色名前缀）
        };
        std::string speaker, content;
        if (n >= 3 && tok[1].find('-') != std::string::npos) {
            speaker = strip(tok[2]);            // 4段：ms voice-id 角色 文本
            content = rest(end[2]);
            audio_.voice = tok[1];              // 台词自带语音 ID → 外壳据此播 voice/<id>（此前被丢弃致无语音）
        } else if (n >= 3) {
            speaker = strip(tok[1]);            // 3段：ms 角色 文本
            content = rest(end[1]);
        } else if (n == 2) {
            content = rest(end[0]);             // 2段：旁白
        } else {
            content = args;
        }
        // （响铃）/ 等控制标记：原作不显示，从可见文本剥除（纯标记行由 on_directive 静默放行）
        std::string cleaned;
        for (std::size_t k = 0; k < content.size(); ++k) {
            if (content[k] == '\\' && k + 1 < content.size() &&
                (content[k+1] == 'a' || content[k+1] == 'v')) { ++k; continue; }
            cleaned += content[k];
        }
        text_.speaker = speaker;
        text_.content = cleaned;
        text_valid_ = true;
        line_shown_ = true;      // 下次 advance 重试本行时放行
    }
}

    bool Runtime::save(int slot, const std::string& path) {
        (void)slot;
        std::string json = Runtime::serialize_runtime(*this);
        std::ofstream f(path, std::ios::trunc);
        if (!f) {
            error_ = "无法写入存档: " + path;
            return false;
        }
        f << json;
        return f.good();
    }

    bool Runtime::load(int slot, const std::string& path) {
        (void)slot;
        std::ifstream f(path, std::ios::binary);
        if (!f) {
            error_ = "无法读取存档: " + path;
            return false;
        }
        std::stringstream ss;
        ss << f.rdbuf();
        std::string json = ss.str();
        
        if (!Runtime::deserialize_runtime(json, *this)) {
            error_ = "存档格式错误";
            return false;
        }
        return true;
    }

    bool Runtime::save_globals(const std::string& path) {
        std::ofstream f(path, std::ios::binary | std::ios::trunc);
        if (!f) {
            error_ = "无法写入存档: " + path;
            return false;
        }
        for (const auto& kv : globals_) {
            f << kv.first << "=" << kv.second << "\n";
        }
        return f.good();
    }

    bool Runtime::load_globals(const std::string& path) {
        std::ifstream f(path, std::ios::binary);
        if (!f) {
            error_ = "无法读取存档: " + path;
            return false;
        }
        globals_.clear();
        std::string line;
        while (std::getline(f, line)) {
            auto pos = line.find('=');
            if (pos == std::string::npos) continue;
            std::string name = line.substr(0, pos);
            std::int64_t val = 0;
            try { val = std::stoll(line.substr(pos + 1)); } catch (...) {}
            vm_.set_var(name, val);
        }
        return true;
    }

} // namespace runtime
} // namespace efcore
