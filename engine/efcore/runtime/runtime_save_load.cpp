// runtime_save_load.cpp — 完整运行时状态序列化/反序列化（JSON 格式）
//
// VM 状态经 script::Vm 的 VmState 快照接口访问（不直接触碰私有成员）；
// Runtime 其余私有成员经 runtime.h 中的 friend 声明访问。

#include "runtime_save_load.h"
#include "script_vm.h"

#include <cctype>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <vector>

namespace efcore {
namespace runtime {

// ---------- JSON 序列化辅助 ----------

static std::string json_escape(const std::string& s) {
    std::ostringstream oss;
    for (char c : s) {
        switch (c) {
            case '"':  oss << "\\\""; break;
            case '\\': oss << "\\\\"; break;
            case '\b': oss << "\\b"; break;
            case '\f': oss << "\\f"; break;
            case '\n': oss << "\\n"; break;
            case '\r': oss << "\\r"; break;
            case '\t': oss << "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    oss << "\\u" << std::hex << std::setw(4)
                        << std::setfill('0') << (int)(unsigned char)c << std::dec;
                } else {
                    oss << c;
                }
        }
    }
    return oss.str();
}

// ---------- 简易 JSON 值与解析器 ----------

struct JsonValue {
    enum Type { Null, Bool, Int, Double, String, Array, Object } type = Null;
    bool bool_val = false;
    long long int_val = 0;
    double double_val = 0.0;
    std::string str_val;
    std::vector<JsonValue> arr_val;
    std::unordered_map<std::string, JsonValue> obj_val;

    JsonValue() = default;
    explicit JsonValue(bool b) : type(Bool), bool_val(b) {}
    explicit JsonValue(long long v) : type(Int), int_val(v) {}
    explicit JsonValue(const std::string& s) : type(String), str_val(s) {}
};

class JsonParser {
public:
    explicit JsonParser(const std::string& text) : s_(text) {}

    JsonValue parse() { return parse_value(); }

private:
    const std::string& s_;
    size_t pos_ = 0;

    void skip_ws() {
        while (pos_ < s_.size() && std::isspace((unsigned char)s_[pos_])) ++pos_;
    }

    JsonValue parse_value() {
        skip_ws();
        if (pos_ >= s_.size()) return JsonValue();
        char c = s_[pos_];
        if (c == '{') return parse_object();
        if (c == '[') return parse_array();
        if (c == '"') return parse_string();
        if (c == 't' || c == 'f') return parse_bool();
        if (c == '-' || std::isdigit((unsigned char)c)) return parse_number();
        return JsonValue();
    }

    JsonValue parse_string() {
        JsonValue v; v.type = JsonValue::String;
        ++pos_;  // 跳过开头引号
        while (pos_ < s_.size() && s_[pos_] != '"') {
            if (s_[pos_] == '\\' && pos_ + 1 < s_.size()) {
                ++pos_;
                char c = s_[pos_];
                switch (c) {
                    case 'n': v.str_val += '\n'; break;
                    case 't': v.str_val += '\t'; break;
                    case 'r': v.str_val += '\r'; break;
                    case 'b': v.str_val += '\b'; break;
                    case 'f': v.str_val += '\f'; break;
                    case 'u': {
                        if (pos_ + 4 < s_.size()) {
                            std::string hex = s_.substr(pos_ + 1, 4);
                            try {
                                int code = std::stoi(hex, nullptr, 16);
                                if (code <= 0x7F) {
                                    v.str_val += static_cast<char>(code);
                                } else if (code <= 0x7FF) {
                                    v.str_val += static_cast<char>(0xC0 | (code >> 6));
                                    v.str_val += static_cast<char>(0x80 | (code & 0x3F));
                                } else {
                                    v.str_val += static_cast<char>(0xE0 | (code >> 12));
                                    v.str_val += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
                                    v.str_val += static_cast<char>(0x80 | (code & 0x3F));
                                }
                            } catch (...) {}
                            pos_ += 4;
                        }
                        break;
                    }
                    default: v.str_val += c; break;
                }
                ++pos_;
            } else {
                v.str_val += s_[pos_];
                ++pos_;
            }
        }
        ++pos_;  // 跳过结尾引号
        return v;
    }

    JsonValue parse_number() {
        bool neg = false;
        if (s_[pos_] == '-') { neg = true; ++pos_; }
        long long int_part = 0;
        bool has_decimal = false;
        double frac = 0.0, frac_div = 1.0;
        while (pos_ < s_.size() && (std::isdigit((unsigned char)s_[pos_]) || s_[pos_] == '.')) {
            if (s_[pos_] == '.') { has_decimal = true; ++pos_; continue; }
            int d = s_[pos_] - '0';
            ++pos_;
            if (has_decimal) { frac_div *= 10.0; frac += d / frac_div; }
            else int_part = int_part * 10 + d;
        }
        if (has_decimal) {
            double v = int_part + frac;
            if (neg) v = -v;
            JsonValue out; out.type = JsonValue::Double;
            out.double_val = v;
            out.int_val = static_cast<long long>(v);
            return out;
        }
        long long v = neg ? -int_part : int_part;
        JsonValue out(v);
        out.double_val = static_cast<double>(v);
        return out;
    }

    JsonValue parse_bool() {
        if (s_.compare(pos_, 4, "true") == 0) { pos_ += 4; return JsonValue(true); }
        if (s_.compare(pos_, 5, "false") == 0) { pos_ += 5; return JsonValue(false); }
        return JsonValue();
    }

    JsonValue parse_array() {
        JsonValue arr;
        arr.type = JsonValue::Array;
        ++pos_;  // [
        skip_ws();
        if (pos_ < s_.size() && s_[pos_] == ']') { ++pos_; return arr; }
        for (;;) {
            arr.arr_val.push_back(parse_value());
            skip_ws();
            if (pos_ >= s_.size()) break;
            if (s_[pos_] == ',') { ++pos_; continue; }
            if (s_[pos_] == ']') { ++pos_; break; }
            break;
        }
        return arr;
    }

    JsonValue parse_object() {
        JsonValue obj;
        obj.type = JsonValue::Object;
        ++pos_;  // {
        skip_ws();
        if (pos_ < s_.size() && s_[pos_] == '}') { ++pos_; return obj; }
        for (;;) {
            skip_ws();
            if (pos_ >= s_.size() || s_[pos_] != '"') break;
            JsonValue key = parse_string();
            skip_ws();
            if (pos_ >= s_.size() || s_[pos_] != ':') break;
            ++pos_;
            obj.obj_val[key.str_val] = parse_value();
            skip_ws();
            if (pos_ >= s_.size()) break;
            if (s_[pos_] == ',') { ++pos_; continue; }
            if (s_[pos_] == '}') { ++pos_; break; }
            break;
        }
        return obj;
    }
};

// ---------- 取值辅助 ----------

static const JsonValue* jfind(const JsonValue& obj, const std::string& key) {
    if (obj.type != JsonValue::Object) return nullptr;
    auto it = obj.obj_val.find(key);
    return it == obj.obj_val.end() ? nullptr : &it->second;
}

static std::string jstr(const JsonValue* v, const std::string& def = "") {
    return (v && v->type == JsonValue::String) ? v->str_val : def;
}

static long long jint(const JsonValue* v, long long def = 0) {
    if (!v) return def;
    if (v->type == JsonValue::Int) return v->int_val;
    if (v->type == JsonValue::Double) return static_cast<long long>(v->double_val);
    return def;
}

static double jdbl(const JsonValue* v, double def = 0.0) {
    if (!v) return def;
    if (v->type == JsonValue::Double) return v->double_val;
    if (v->type == JsonValue::Int) return static_cast<double>(v->int_val);
    return def;
}

static bool jbool(const JsonValue* v, bool def = false) {
    return (v && v->type == JsonValue::Bool) ? v->bool_val : def;
}

// ---------- 序列化 ----------

std::string serialize_runtime(const Runtime& rt) {
    std::ostringstream oss;
    const script::VmState vm = rt.vm_.get_state();

    oss << "{\n";
    oss << "  \"version\": 1,\n";
    oss << "  \"script_name\": \"" << json_escape(vm.script_name) << "\",\n";
    oss << "  \"pc\": " << vm.pc << ",\n";
    oss << "  \"vm_paused\": " << (vm.paused ? "true" : "false") << ",\n";
    oss << "  \"vm_finished\": " << (vm.finished ? "true" : "false") << ",\n";
    oss << "  \"vm_error\": \"" << json_escape(vm.error) << "\",\n";

    // 图层
    oss << "  \"layers\": [\n";
    for (size_t i = 0; i < rt.layers_.size(); ++i) {
        const Layer& l = rt.layers_[i];
        if (i) oss << ",\n";
        oss << "    {\"name\": \"" << json_escape(l.name)
            << "\", \"texture\": \"" << json_escape(l.texture)
            << "\", \"x\": " << l.x << ", \"y\": " << l.y
            << ", \"visible\": " << (l.visible ? "true" : "false") << "}";
    }
    oss << "\n  ],\n";

    // 文本
    oss << "  \"text\": {\n";
    oss << "    \"speaker\": \"" << json_escape(rt.text_.speaker) << "\",\n";
    oss << "    \"content\": \"" << json_escape(rt.text_.content) << "\",\n";
    oss << "    \"valid\": " << (rt.text_valid_ ? "true" : "false") << "\n";
    oss << "  },\n";

    // 音频
    oss << "  \"audio\": {\n";
    oss << "    \"bgm\": \"" << json_escape(rt.audio_.bgm) << "\",\n";
    oss << "    \"se\": \"" << json_escape(rt.audio_.se) << "\",\n";
    oss << "    \"voice\": \"" << json_escape(rt.audio_.voice) << "\",\n";
    oss << "    \"bgm_volume\": " << rt.audio_.bgm_volume << ",\n";
    oss << "    \"se_volume\": " << rt.audio_.se_volume << ",\n";
    oss << "    \"voice_volume\": " << rt.audio_.voice_volume << "\n";
    oss << "  },\n";

    // 选择肢
    oss << "  \"choices\": [\n";
    for (size_t i = 0; i < rt.choices_.size(); ++i) {
        if (i) oss << ",\n";
        oss << "    {\"text\": \"" << json_escape(rt.choices_[i].text)
            << "\", \"label\": \"" << json_escape(rt.choices_[i].label) << "\"}";
    }
    oss << "\n  ],\n";
    oss << "  \"selected\": " << rt.selected_ << ",\n";

    // 全局变量
    oss << "  \"globals\": {\n";
    bool first = true;
    for (const auto& kv : rt.globals_) {
        if (!first) oss << ",\n";
        first = false;
        oss << "    \"" << json_escape(kv.first) << "\": " << kv.second;
    }
    oss << "\n  },\n";

    // 运行时标志
    oss << "  \"line_shown\": " << (rt.line_shown_ ? "true" : "false") << ",\n";
    oss << "  \"wait_active\": " << (rt.wait_active_ ? "true" : "false") << ",\n";
    oss << "  \"pending_wait_ms\": " << rt.pending_wait_ms_ << ",\n";
    oss << "  \"movie_file\": \"" << json_escape(rt.movie_file_) << "\",\n";
    oss << "  \"pending_chain\": \"" << json_escape(rt.pending_chain_) << "\"\n";

    oss << "}\n";
    return oss.str();
}

// ---------- 反序列化 ----------

bool deserialize_runtime(const std::string& json_str, Runtime& rt) {
    JsonParser parser(json_str);
    JsonValue root = parser.parse();
    if (root.type != JsonValue::Object) return false;

    // VM 状态（script_name 为空时跳过 start，保留当前脚本）
    const JsonValue* sn = jfind(root, "script_name");
    const std::string script_name = jstr(sn);
    const long long pc = jint(jfind(root, "pc"));
    const bool vm_paused = jbool(jfind(root, "vm_paused"));
    const bool vm_finished = jbool(jfind(root, "vm_finished"));
    const std::string vm_error = jstr(jfind(root, "vm_error"));

    rt.pending_chain_.clear();  // 防御：start() 内部 advance 不因残留 chain 递归跳章
    if (!script_name.empty()) {
        if (!rt.start(script_name)) return false;
        // 恢复 PC（start 后 pc 已被 run 前移，此处按存档回退）
        script::VmState st = rt.vm_.get_state();
        st.pc = static_cast<size_t>(pc);
        st.paused = vm_paused;
        st.finished = vm_finished;
        st.error = vm_error;
        rt.vm_.restore_state(st);
    }

    // 图层
    const JsonValue* layers = jfind(root, "layers");
    if (layers && layers->type == JsonValue::Array) {
        rt.layers_.clear();
        for (const auto& lv : layers->arr_val) {
            Layer l;
            l.name = jstr(jfind(lv, "name"));
            l.texture = jstr(jfind(lv, "texture"));
            l.x = static_cast<int>(jint(jfind(lv, "x")));
            l.y = static_cast<int>(jint(jfind(lv, "y")));
            l.visible = jbool(jfind(lv, "visible"), true);
            rt.layers_.push_back(std::move(l));
        }
    }

    // 文本
    const JsonValue* txt = jfind(root, "text");
    if (txt && txt->type == JsonValue::Object) {
        rt.text_.speaker = jstr(jfind(*txt, "speaker"));
        rt.text_.content = jstr(jfind(*txt, "content"));
        rt.text_valid_ = jbool(jfind(*txt, "valid"));
    }

    // 音频
    const JsonValue* aud = jfind(root, "audio");
    if (aud && aud->type == JsonValue::Object) {
        rt.audio_.bgm = jstr(jfind(*aud, "bgm"));
        rt.audio_.se = jstr(jfind(*aud, "se"));
        rt.audio_.voice = jstr(jfind(*aud, "voice"));
        rt.audio_.bgm_volume = static_cast<float>(jdbl(jfind(*aud, "bgm_volume"), 1.0));
        rt.audio_.se_volume = static_cast<float>(jdbl(jfind(*aud, "se_volume"), 1.0));
        rt.audio_.voice_volume = static_cast<float>(jdbl(jfind(*aud, "voice_volume"), 1.0));
    }

    // 选择肢
    const JsonValue* ch = jfind(root, "choices");
    if (ch && ch->type == JsonValue::Array) {
        rt.choices_.clear();
        for (const auto& cv : ch->arr_val) {
            Choice c;
            c.text = jstr(jfind(cv, "text"));
            c.label = jstr(jfind(cv, "label"));
            rt.choices_.push_back(std::move(c));
        }
    }
    rt.selected_ = static_cast<int>(jint(jfind(root, "selected")));

    // 全局变量
    const JsonValue* glob = jfind(root, "globals");
    if (glob && glob->type == JsonValue::Object) {
        rt.globals_.clear();
        for (const auto& kv : glob->obj_val) {
            rt.globals_[kv.first] = jint(&kv.second);
            rt.vm_.set_var(kv.first, jint(&kv.second));
        }
    }

    // 运行时标志
    rt.line_shown_ = jbool(jfind(root, "line_shown"));
    rt.wait_active_ = jbool(jfind(root, "wait_active"));
    rt.pending_wait_ms_ = static_cast<int>(jint(jfind(root, "pending_wait_ms")));
    rt.movie_file_ = jstr(jfind(root, "movie_file"));
    rt.pending_chain_ = jstr(jfind(root, "pending_chain"));

    return true;
}

} // namespace runtime
} // namespace efcore