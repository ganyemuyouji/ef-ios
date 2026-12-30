// C ABI 桥接实现：Swift EfFFI 调用 C++ efcore Runtime
// 与 ef_bridge.h 声明对应；所有函数使用 extern "C" 以便 Swift 通过 @_silgen_name 链接。

#include "runtime.h"
#include "ef_bridge.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>

namespace efcore {
namespace runtime {

namespace {

// Runtime 实例表：opaque handle -> Runtime*
std::unordered_map<void*, Runtime*> g_runtimes;
std::mutex g_runtime_mutex;
std::uintptr_t g_next_handle = 1;

Runtime* get_runtime(void* handle) {
    std::lock_guard<std::mutex> lock(g_runtime_mutex);
    auto it = g_runtimes.find(handle);
    return it == g_runtimes.end() ? nullptr : it->second;
}

void* make_handle(Runtime* rt) {
    std::lock_guard<std::mutex> lock(g_runtime_mutex);
    void* h = reinterpret_cast<void*>(g_next_handle++);
    g_runtimes[h] = rt;
    return h;
}

void release_handle(void* handle) {
    std::lock_guard<std::mutex> lock(g_runtime_mutex);
    auto it = g_runtimes.find(handle);
    if (it != g_runtimes.end()) {
        delete it->second;
        g_runtimes.erase(it);
    }
}

// 线程本地缓冲区，用于返回 const char* 给 Swift
thread_local std::string g_tls_buffer;

} // namespace

extern "C" {

void* ef_runtime_create(void) {
    Runtime* rt = new Runtime("");
    return make_handle(rt);
}

void ef_runtime_destroy(void* rt) {
    release_handle(rt);
}

void ef_runtime_set_archives(void* rt, const char* const* paths, int count) {
    Runtime* runtime = get_runtime(rt);
    if (!runtime || count <= 0 || !paths) return;
    // 设备端只读明文资产：以第一个路径作为资产根目录（即 import/ 父目录）。
    runtime->set_asset_root(paths[0] ? paths[0] : "");
}

int ef_runtime_start_script(void* rt, const char* script_name) {
    Runtime* runtime = get_runtime(rt);
    if (!runtime || !script_name) return 0;
    return runtime->start(script_name) ? 1 : 0;
}

int ef_runtime_advance(void* rt) {
    Runtime* runtime = get_runtime(rt);
    if (!runtime) return 0;
    return runtime->advance() ? 1 : 0;
}

const char* ef_runtime_dialogue_text(void* rt) {
    g_tls_buffer.clear();
    Runtime* runtime = get_runtime(rt);
    if (!runtime) return g_tls_buffer.c_str();
    const auto& tl = runtime->text();
    if (!runtime->text_valid()) return g_tls_buffer.c_str();
    g_tls_buffer = tl.content;
    return g_tls_buffer.c_str();
}

const char* ef_runtime_dialogue_speaker(void* rt) {
    g_tls_buffer.clear();
    Runtime* runtime = get_runtime(rt);
    if (!runtime) return g_tls_buffer.c_str();
    const auto& tl = runtime->text();
    if (!runtime->text_valid()) return g_tls_buffer.c_str();
    g_tls_buffer = tl.speaker;
    return g_tls_buffer.c_str();
}

int ef_runtime_choice_count(void* rt) {
    Runtime* runtime = get_runtime(rt);
    if (!runtime) return 0;
    return static_cast<int>(runtime->choices().size());
}

const char* ef_runtime_choice_text(void* rt, int index) {
    g_tls_buffer.clear();
    Runtime* runtime = get_runtime(rt);
    if (!runtime) return g_tls_buffer.c_str();
    const auto& choices = runtime->choices();
    if (index < 0 || index >= static_cast<int>(choices.size())) return g_tls_buffer.c_str();
    g_tls_buffer = choices[index].text;
    return g_tls_buffer.c_str();
}

void ef_runtime_select_choice(void* rt, int index) {
    Runtime* runtime = get_runtime(rt);
    if (!runtime) return;
    runtime->select(index);
}

int ef_runtime_save(void* rt, int slot, const char* path) {
    Runtime* runtime = get_runtime(rt);
    if (!runtime || !path) return 0;
    return runtime->save(slot, path) ? 1 : 0;
}

int ef_runtime_load(void* rt, int slot, const char* path) {
    Runtime* runtime = get_runtime(rt);
    if (!runtime || !path) return 0;
    return runtime->load(slot, path) ? 1 : 0;
}

void ef_runtime_set_bgm_volume(void* rt, float v) {
    Runtime* runtime = get_runtime(rt);
    if (!runtime) return;
    runtime->set_bgm_volume(v);
}

void ef_runtime_set_se_volume(void* rt, float v) {
    Runtime* runtime = get_runtime(rt);
    if (!runtime) return;
    runtime->set_se_volume(v);
}

void ef_runtime_set_voice_volume(void* rt, float v) {
    Runtime* runtime = get_runtime(rt);
    if (!runtime) return;
    runtime->set_voice_volume(v);
}

// ---- 画面图层状态（.stage 维护）----
int ef_runtime_layer_count(void* rt) {
    Runtime* runtime = get_runtime(rt);
    return runtime ? static_cast<int>(runtime->layers().size()) : 0;
}

const char* ef_runtime_layer_name(void* rt, int index) {
    Runtime* runtime = get_runtime(rt);
    if (!runtime || index < 0 || index >= static_cast<int>(runtime->layers().size()))
        return "";
    return runtime->layers()[index].name.c_str(); // Swift 侧立即拷贝为 String
}

const char* ef_runtime_layer_texture(void* rt, int index) {
    Runtime* runtime = get_runtime(rt);
    if (!runtime || index < 0 || index >= static_cast<int>(runtime->layers().size()))
        return "";
    return runtime->layers()[index].texture.c_str(); // Swift 侧立即拷贝为 String
}

int ef_runtime_layer_visible(void* rt, int index) {
    Runtime* runtime = get_runtime(rt);
    if (!runtime || index < 0 || index >= static_cast<int>(runtime->layers().size()))
        return 0;
    return runtime->layers()[index].visible ? 1 : 0;
}

// ---- 音频文件名状态（.playBGM/.playSE/.playVoice 维护）----
const char* ef_runtime_bgm(void* rt) {
    Runtime* runtime = get_runtime(rt);
    return runtime ? runtime->audio().bgm.c_str() : "";
}

const char* ef_runtime_se(void* rt) {
    Runtime* runtime = get_runtime(rt);
    return runtime ? runtime->audio().se.c_str() : "";
}

const char* ef_runtime_voice(void* rt) {
    Runtime* runtime = get_runtime(rt);
    return runtime ? runtime->audio().voice.c_str() : "";
}

// ---- 演出事件 ----
int ef_runtime_take_shake(void* rt) {
    Runtime* runtime = get_runtime(rt);
    return runtime ? (runtime->take_shake() ? 1 : 0) : 0;
}

const char* ef_runtime_movie(void* rt) {
    Runtime* runtime = get_runtime(rt);
    return runtime ? runtime->movie_file().c_str() : "";
}

float ef_runtime_get_bgm_volume(void* rt) {
    Runtime* runtime = get_runtime(rt);
    return runtime ? runtime->bgm_volume() : 1.0f;
}

float ef_runtime_get_se_volume(void* rt) {
    Runtime* runtime = get_runtime(rt);
    return runtime ? runtime->se_volume() : 1.0f;
}

float ef_runtime_get_voice_volume(void* rt) {
    Runtime* runtime = get_runtime(rt);
    return runtime ? runtime->voice_volume() : 1.0f;
}

const char* ef_runtime_error(void* rt) {
    Runtime* runtime = get_runtime(rt);
    return runtime ? runtime->error().c_str() : "";
}

int ef_runtime_finished(void* rt) {
    Runtime* runtime = get_runtime(rt);
    return runtime ? (runtime->finished() ? 1 : 0) : 0;
}

} // extern "C"
} // namespace runtime
} // namespace efcore
