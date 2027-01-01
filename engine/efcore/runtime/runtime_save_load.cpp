// runtime_save_load.cpp — 完整运行时状态序列化/反序列化（JSON格式）

#include "runtime.h"
#include "script_vm.h"
#include <fstream>
#include <sstream>
#include <iomanip>

namespace efcore {
namespace runtime {

// JSON 辅助函数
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
                    oss << "\\u" << std::hex << std::setw(4) << std::setfill('0') << (int)(unsigned char)c;
                } else {
                    oss << c;
                }
        }
    }
    return oss.str();
}

// 简单的 JSON 值结构
struct JsonValue {
    enum Type { Null, Bool, Int, Double, String, Array, Object } type = Null;
    bool bool_val = false;
    int64_t int_val = 0;
    double double_val = 0.0;
    std::string str_val;
    std::vector<JsonValue> arr_val;
    std::unordered_map<std::string, JsonValue> obj_val;

    JsonValue() : type(Null) {}
    JsonValue(bool b) : type(Bool), bool_val(b) {}
    JsonValue(int64_t v) : type(Int), int_val(v) {}
    JsonValue(double v) : type(Double), double_val(v) {}
    JsonValue(const std::string& s) : type(String), str_val(s) {}
    JsonValue(const char* s) : type(String), str_val(s) {}
};

// 简易 JSON 解析器
class JsonParser {
    const std::string& s;
    size_t pos = 0;

    void skip_ws() {
        while (pos < s.size() && isspace((unsigned char)s[pos])) pos++;
    }

    JsonValue parse_value() {
        skip_ws();
        if (pos >= s.size()) return JsonValue();
        char c = s[pos];
        if (c == '{') return parse_object();
        if (c == '[') return parse_array();
        if (c == '"') return parse_string();
        if (c == 't' || c == 'f') return parse_bool();
        if (c == '-' || isdigit(c)) return parse_number();
        return JsonValue();
    }

    JsonValue parse_string() {
        ++pos; // skip "
        std::string result;
        while (pos < s.size() && s[pos] != '"') {
            if (s[pos] == '\\') {
                ++pos;
                if (pos < s.size()) {
                    char c = s[pos++];
                    if (c == 'u' && pos + 4 <= s.size()) {
                        try {
                            int code = std::stoi(s.substr(pos, 4), nullptr, 16);
                            if (code <= 0x7F) result += static_cast<char>(code);
                            else if (code <= 0x7FF) {
                                result += char(0xC0 | (code >> 6));
                                result += char(0x80 | (code & 0x3F));
                            } else {
                                result += char(0xE0 | (code >> 12));
                                result += char(0x80 | ((code >> 6) & 0x3F));
                                result += char(0x80 | (code & 0x3F));
                            }
                            pos += 4;
                        } catch (...) {}
                    } else {
                        char c = s[pos - 1];
                        if (c == 'n') result += '\n';
                        else if (c == 't') result += '\t';
                        else if (c == 'r') result += '\r';
                        else if (c == 'n') result += '\n';
                        else result += c;
                    } else {
                        result += c;
                    }
                } else {
                    result += c;
                }
            } else {
                result += c;
            }
        }
        ++pos; // skip closing "
        return JsonValue(result);
    }

    JsonValue parse_number() {
        size_t start = pos;
        bool neg = false;
        if (s[pos] == '-') { neg = true; ++pos; }
        int64_t int_val = 0;
        bool has_decimal = false;
        double double_val = 0;
        double div = 1.0;
        while (pos < s.size() && (isdigit(s[pos]) || s[pos] == '.')) {
            if (s[pos] == '.') {
                has_decimal = true;
                ++pos;
            } else {
                int digit = s[pos++] - '0';
                if (has_decimal) {
                    div *= 10.0;
                    double_val += (s[pos-1] - '0') / div;
                } else {
                    int_val = int_val * 10 + (s[pos-1] - '0');
                }
            }
        }
        if (has_decimal) {
            double_val = neg ? -int_val - double_val : int_val + double_val;
            return JsonValue(neg ? -double_val : double_val);
        }
        return JsonValue(neg ? -int_val : int_val);
    }

    JsonValue parse_bool() {
        if (s.substr(pos, 4) == "true") { pos += 4; return JsonValue(true); }
        if (s.substr(pos, 5) == "false") { pos += 5; return JsonValue(false); }
        return JsonValue();
    }

    JsonValue parse_array() {
        ++pos; // skip [
        JsonValue arr;
        arr.type = JsonValue::Array;
        skip_ws();
        if (pos < s.size() && s[pos] == ']') { ++pos; return arr; }
        while (true) {
            arr.arr_val.push_back(parse_value());
            skip_ws();
            if (pos >= s.size()) break;
            if (s[pos] == ']') { ++pos; break; }
            if (s[pos] == ',') ++pos;
            else break;
        }
        return arr;
    }

    JsonValue parse_object() {
        ++pos; // skip {
        JsonValue obj;
        obj.type = JsonValue::Object;
        skip_ws();
        if (pos < s.size() && s[pos] == '}') { ++pos; return obj; }
        while (true) {
            skip_ws();
            if (pos >= s.size() || s[pos] == '}') { ++pos; break; }
            if (s[pos] != '"') break;
            JsonValue key = parse_string();
            skip_ws();
            if (pos >= s.size() || s[pos] != ':') break;
            ++pos; // skip :
            JsonValue val = parse_value();
            obj.obj_val[key.str_val] = val;
            skip_ws();
            if (pos >= s.size()) break;
            if (s[pos] == '}') { ++pos; break; }
            if (s[pos] == ',') ++pos;
            else break;
        }
        return obj;
    }
}; // JsonParser

// 辅助函数
static bool get_bool(const JsonValue& v, bool def = false) {
    if (v.type == JsonValue::Bool) return v.bool_val;
    return def;
}

static int64_t get_int(const JsonValue& v, int64_t def = 0) {
    if (v.type == JsonValue::Int) return v.int_val;
    if (v.type == JsonValue::Double) return (int64_t)v.double_val;
    return def;
}

static double get_double(const JsonValue& v, double def = 0.0) {
    if (v.type == JsonValue::Double) return v.double_val;
    if (v.type == JsonValue::Int) return (double)v.int_val;
    return def;
}

static std::string get_string(const JsonValue& v, const std::string& def = "") {
    if (v.type == JsonValue::String) return v.str_val;
    return def;
}

const JsonValue* find_obj(const JsonValue& obj, const std::string& key) {
    if (obj.type != JsonValue::Object) return nullptr;
    auto it = obj.obj_val.find(key);
    if (it == obj.obj_val.end()) return nullptr;
    return &it->second;
}

// 序列化 Runtime 状态
std::string serialize_runtime(const Runtime& rt) {
    std::ostringstream oss;
    oss << "{\n";
    
    // version
    oss << "  \"version\": 1,\n";
    
    // current script
    std::string script_name = rt.vm_.script_.name;
    oss << "  \"script_name\": \"" << json_escape(script_name) << "\",\n";
    
    // VM pc
    oss << "  \"pc\": " << rt.vm_.pc_ << ",\n";
    
    // paused, finished
    oss << "  \"paused\": " << (rt.vm_.paused_ ? "true" : "false") << ",\n";
    oss << "  \"finished\": " << (rt.vm_.finished_ ? "true" : "false") << ",\n";
    
    // error
    oss << "  \"error\": \"" << json_escape(rt.vm_.error()) << "\",\n";
    
    // asset_root
    oss << "  \"asset_root\": \"" << json_escape(rt.asset_root_) << "\",\n";
    
    // layers
    oss << "  \"layers\": [\n";
    for (size_t i = 0; i < rt.layers_.size(); ++i) {
        const auto& l = rt.layers_[i];
        if (i) oss << ",\n";
        oss << "    {\n";
        oss << "      \"name\": \"" << json_escape(l.name) << "\",\n";
        oss << "      \"texture\": \"" << json_escape(l.texture) << "\",\n";
        oss << "      \"x\": " << l.x << ",\n";
        oss << "      \"y\": " << l.y << ",\n";
        oss << "      \"visible\": " << (l.visible ? "true" : "false") << "\n";
        oss << "    }";
    }
    oss << "\n  ],\n";
    
    // text
    oss << "  \"text\": {\n";
    oss << "    \"speaker\": \"" << json_escape(rt.text_.speaker) << "\",\n";
    oss << "    \"content\": \"" << json_escape(rt.text_.content) << "\",\n";
    oss << "    \"valid\": " << (rt.text_valid_ ? "true" : "false") << "\n";
    oss << "  },\n";
    
    // audio
    oss << "  \"audio\": {\n";
    oss << "    \"bgm\": \"" << json_escape(rt.audio_.bgm) << "\",\n";
    oss << "    \"se\": \"" << json_escape(rt.audio_.se) << "\",\n";
    oss << "    \"voice\": \"" << json_escape(rt.audio_.voice) << "\",\n";
    oss << "    \"bgm_volume\": " << std::fixed << std::setprecision(6) << rt.audio_.bgm_volume << ",\n";
    oss << "    \"se_volume\": " << std::fixed << std::setprecision(6) << rt.audio_.se_volume << ",\n";
    oss << "    \"voice_volume\": " << std::fixed << std::setprecision(6) << rt.audio_.voice_volume << "\n";
    oss << "  },\n";
    
    // choices
    oss << "  \"choices\": [\n";
    for (size_t i = 0; i < rt.choices_.size(); ++i) {
        if (i) oss << ",\n";
        const auto& c = rt.choices_[i];
        oss << "    {\"text\": \"" << json_escape(c.text) << "\", \"label\": \"" << json_escape(c.label) << "\"}";
    }
    oss << "\n  ],\n";
    
    // selected
    oss << "  \"selected\": " << rt.selected_ << ",\n";
    
    // globals
    oss << "  \"globals\": {\n";
    bool first = true;
    for (const auto& kv : rt.globals_) {
        if (!first) oss << ",\n";
        first = false;
        oss << "    \"" << json_escape(kv.first) << "\": " << kv.second;
    }
    oss << "\n  },\n";
    
    // runtime state
    oss << "  \"line_shown\": " << (rt.line_shown_ ? "true" : "false") << ",\n";
    oss << "  \"wait_active\": " << (rt.wait_active_ ? "true" : "false") << ",\n";
    oss << "  \"pending_wait_ms\": " << rt.pending_wait_ms_ << ",\n";
    oss << "  \"shake_pending\": " << (rt.shake_pending_ ? "true" : "false") << ",\n";
    oss << "  \"movie_file\": \"" << json_escape(rt.movie_file_) << "\",\n";
    oss << "  \"pending_chain\": \"" << json_escape(rt.pending_chain_) << "\",\n";
    oss << "  \"pending_wait_ms\": " << rt.pending_wait_ms_ << ",\n";
    oss << "  \"line_shown\": " << (rt.line_shown_ ? "true" : "false") << ",\n";
    oss << "  \"wait_active\": " << (rt.wait_active_ ? "true" : "false") << ",\n";
    oss << "  \"selected\": " << rt.selected_ << ",\n";
    oss << "  \"error\": \"" << json_escape(rt.error_) << "\",\n";
    
    // VM state
    oss << "  \"vm_pc\": " << rt.vm_.pc_ << ",\n";
    oss << "  \"vm_paused\": " << (rt.vm_.paused_ ? "true" : "false") << ",\n";
    oss << "  \"vm_finished\": " << (rt.vm_.finished_ ? "true" : "false") << ",\n";
    oss << "  \"vm_error\": \"" << json_escape(rt.vm_.error_) << "\",\n";
    
    oss << "}\n";
    return oss.str();
}

// 反序列化辅助
static bool get_bool(const JsonValue& v, bool def = false) {
    if (v.type == JsonValue::Bool) return v.bool_val;
    return def;
}

static int64_t get_int(const JsonValue& v, int64_t def = 0) {
    if (v.type == JsonValue::Int) return v.int_val;
    if (v.type == JsonValue::Double) return (int64_t)v.double_val;
    return def;
}

static double get_double(const JsonValue& v, double def = 0.0) {
    if (v.type == JsonValue::Double) return v.double_val;
    if (v.type == JsonValue::Int) return (double)v.int_val;
    return def;
}

static std::string get_string(const JsonValue& v, const std::string& def = "") {
    if (v.type == JsonValue::String) return v.str_val;
    return def;
}

const JsonValue* find_obj(const JsonValue& obj, const std::string& key) {
    if (obj.type != JsonValue::Object) return nullptr;
    auto it = obj.obj_val.find(key);
    if (it == obj.obj_val.end()) return nullptr;
    return &it->second;
}

bool Runtime::deserialize_runtime(const std::string& json_str, Runtime& rt) {
    JsonParser parser;
    parser.s = json_str;
    parser.pos = 0;
    JsonValue root = parser.parse_value();
    
    if (root.type != JsonValue::Object) return false;
    
    auto get_bool = [](const JsonValue& v, bool def = false) -> bool {
        if (v.type == JsonValue::Bool) return v.bool_val;
        return def;
    };
    auto get_int = [](const JsonValue& v, int64_t def = 0) -> int64_t {
        if (v.type == JsonValue::Int) return v.int_val;
        if (v.type == JsonValue::Double) return (int64_t)v.double_val;
        return 0;
    };
    auto get_double = [](const JsonValue& v, double def = 0.0) -> double {
        if (v.type == JsonValue::Double) return v.double_val;
        if (v.type == JsonValue::Int) return (double)v.int_val;
        return 0.0;
    };
    auto get_string = [](const JsonValue& v, const std::string& def = "") -> std::string {
        if (v.type == JsonValue::String) return v.str_val;
        return "";
    };
    auto find_obj = [](const JsonValue& obj, const std::string& key) -> const JsonValue* {
        if (obj.type != JsonValue::Object) return nullptr;
        auto it = obj.obj_val.find(key);
        if (it == obj.obj_val.end()) return nullptr;
        return &it->second;
    };
    auto get_bool = [](const JsonValue& v, bool def = false) -> bool {
        if (v.type == JsonValue::Bool) return v.bool_val;
        return def;
    };
    auto get_int = [](const JsonValue& v, int64_t def = 0) -> int64_t {
        if (v.type == JsonValue::Int) return v.int_val;
        if (v.type == JsonValue::Double) return (int64_t)v.double_val;
        return 0;
    };
    auto get_double = [](const JsonValue& v, double def = 0.0) -> double {
        if (v.type == JsonValue::Double) return v.double_val;
        if (v.type == JsonValue::Int) return (double)v.int_val;
        return 0.0;
    };
    auto get_string = [](const JsonValue& v, const std::string& def = "") -> std::string {
        if (v.type == JsonValue::String) return v.str_val;
        return "";
    };
    auto find_obj = [](const JsonValue& obj, const std::string& key) -> const JsonValue* {
        if (obj.type != JsonValue::Object) return nullptr;
        auto it = obj.obj_val.find(key);
        if (it == obj.obj_val.end()) return nullptr;
        return &it->second;
    };
    
    JsonParser parser;
    parser.s = json_str;
    parser.pos = 0;
    JsonValue root = parser.parse_value();
    
    if (root.type != JsonValue::Object) return false;
    
    // 恢复脚本名
    const JsonValue* sn = find_obj(root, "script_name");
    if (sn) {
        if (!rt.start(get_string(*sn))) return false;
    }
    
    // 恢复 PC
    const JsonValue* pc = find_obj(root, "pc");
    if (pc) rt.vm_.pc_ = get_int(*pc);
    
    // 恢复 paused/finished
    const JsonValue* p = find_obj(root, "paused");
    if (p) rt.vm_.paused_ = get_bool(*p);
    const JsonValue* fin = find_obj(root, "finished");
    if (fin) rt.vm_.finished_ = get_bool(*fin);
    
    // error
    const JsonValue* err = find_obj(root, "error");
    if (err) rt.vm_.error_ = get_string(*err);
    
    // asset_root
    const JsonValue* ar = find_obj(root, "asset_root");
    if (ar) rt.asset_root_ = get_string(*ar);
    
    // layers
    const JsonValue* layers = find_obj(root, "layers");
    if (layers && layers->type == JsonValue::Array) {
        rt.layers_.clear();
        for (const auto& l : layers->arr_val) {
            if (l.type == JsonValue::Object) {
                Layer layer;
                layer.name = get_string(*find_obj(l, "name"));
                layer.texture = get_string(*find_obj(l, "texture"));
                layer.x = get_int(*find_obj(l, "x"), 0);
                layer.y = get_int(*find_obj(l, "y"), 0);
                layer.visible = get_bool(*find_obj(l, "visible"), true);
                rt.layers_.push_back(std::move(layer));
            }
        }
    }
    
    // text
    const JsonValue* txt = find_obj(root, "text");
    if (txt && txt->type == JsonValue::Object) {
        rt.text_.speaker = get_string(*find_obj(*txt, "speaker"));
        rt.text_.content = get_string(*find_obj(*txt, "content"));
        rt.text_valid_ = get_bool(*find_obj(*txt, "valid"));
    }
    
    // audio
    const JsonValue* aud = find_obj(root, "audio");
    if (aud && aud->type == JsonValue::Object) {
        rt.audio_.bgm = get_string(*find_obj(*aud, "bgm"));
        rt.audio_.se = get_string(*find_obj(*aud, "se"));
        rt.audio_.voice = get_string(*find_obj(*aud, "voice"));
        rt.audio_.bgm_volume = get_double(*find_obj(*aud, "bgm_volume"), 1.0);
        rt.audio_.se_volume = get_double(*find_obj(*aud, "se_volume"), 1.0);
        rt.audio_.voice_volume = get_double(*find_obj(*aud, "voice_volume"), 1.0);
    }
    
    // choices
    const JsonValue* ch = find_obj(root, "choices");
    if (ch && ch->type == JsonValue::Array) {
        rt.choices_.clear();
        for (const auto& c : ch->arr_val) {
            if (c.type == JsonValue::Object) {
                Choice c_;
                c_.text = get_string(*find_obj(c, "text"));
                c_.label = get_string(*find_obj(c, "label"));
                rt.choices_.push_back(std::move(c_));
            }
        }
    }
    
    // selected
    const JsonValue* sel = find_obj(root, "selected");
    if (sel) rt.selected_ = get_int(*sel);
    
    // globals
    const JsonValue* glob = find_obj(root, "globals");
    if (glob && glob->type == JsonValue::Object) {
        rt.globals_.clear();
        for (const auto& kv : glob->obj_val) {
            rt.globals_[kv.first] = get_int(kv.second);
        }
    }
    
    // runtime state
    const JsonValue* ls = find_obj(root, "line_shown");
    if (ls) rt.line_shown_ = get_bool(*ls);
    
    const JsonValue* wa = find_obj(root, "wait_active");
    if (wa) rt.wait_active_ = get_bool(*wa);
    
    const JsonValue* pwm = find_obj(root, "pending_wait_ms");
    if (pwm) rt.pending_wait_ms_ = get_int(*pwm);
    
    const JsonValue* sp = find_obj(root, "shake_pending");
    if (sp) rt.shake_pending_ = get_bool(*sp);
    
    const JsonValue* mf = find_obj(root, "movie_file");
    if (mf) rt.movie_file_ = get_string(*mf);
    
    const JsonValue* pc = find_obj(root, "pending_chain");
    if (pc) rt.pending_chain_ = get_string(*pc);
    
    const JsonValue* ls2 = find_obj(root, "line_shown");
    if (ls2) rt.line_shown_ = get_bool(*ls2);
    
    const JsonValue* wa2 = find_obj(root, "wait_active");
    if (wa2) rt.wait_active_ = get_bool(*wa2);
    
    const JsonValue* pwm2 = find_obj(root, "pending_wait_ms");
    if (pwm2) rt.pending_wait_ms_ = get_int(*pwm2);
    
    const JsonValue* err = find_obj(root, "error");
    if (err) rt.error_ = get_string(*err);
    
    const JsonValue* vm_pc = find_obj(root, "vm_pc");
    if (vm_pc) rt.vm_.pc_ = get_int(*vm_pc);
    
    const JsonValue* vp = find_obj(root, "vm_paused");
    if (vp) rt.vm_.paused_ = get_bool(*vp);
    
    const JsonValue* vf = find_obj(root, "vm_finished");
    if (vf) rt.vm_.finished_ = get_bool(*vf);
    
    const JsonValue* ve = find_obj(root, "vm_error");
    if (ve) rt.vm_.error_ = get_string(*ve);
    
    return true;
}

// 保存
bool Runtime::save(int slot, const std::string& path) {
    (void)slot;
    std::string json = serialize_runtime(*this);
    std::ofstream f(path, std::ios::trunc);
    if (!f) {
        error_ = "无法写入存档: " + path;
        return false;
    }
    f << json;
    return f.good();
}

// 读档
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
    
    if (!deserialize_runtime(json, *this)) {
        error_ = "存档格式错误";
        return false;
    }
    return true;
}

// 保留原有的 globals 保存/读取作为兼容
bool Runtime::save_globals(const std::string& path) {
    std::ofstream f(path, std::ios::trunc);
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