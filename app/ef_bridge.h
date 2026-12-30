#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// C ABI 桥接：Swift 外壳调用 C++ efcore Runtime

// 创建/销毁 Runtime 实例
void* ef_runtime_create(void);
void ef_runtime_destroy(void* rt);

// 设置 PAZ 卷集（由 Swift 传入已打开的卷路径数组，数组指针、数量）
void ef_runtime_set_archives(void* rt, const char* const* paths, int count);

// 加载脚本并开始
int ef_runtime_start_script(void* rt, const char* script_name);

// 推进一帧；返回 1 继续，0 暂停/结束
int ef_runtime_advance(void* rt);

// 取当前对话文本（UTF-8，返回指向内部缓冲的指针，下次调用覆盖）
const char* ef_runtime_dialogue_text(void* rt);
const char* ef_runtime_dialogue_speaker(void* rt);

// 选择肢：取选项数量、第 i 个选项文本
int ef_runtime_choice_count(void* rt);
const char* ef_runtime_choice_text(void* rt, int index);
void ef_runtime_select_choice(void* rt, int index);

// 存档/读档
int ef_runtime_save(void* rt, int slot_id, const char* path);
int ef_runtime_load(void* rt, int slot_id, const char* path);

// 音频音量
void ef_runtime_set_bgm_volume(void* rt, float v);
void ef_runtime_set_se_volume(void* rt, float v);
void ef_runtime_set_voice_volume(void* rt, float v);

// 画面图层状态（.stage 维护；外壳据此显示背景/立绘）
int ef_runtime_layer_count(void* rt);
const char* ef_runtime_layer_name(void* rt, int index);    // 层名（"*"=背景层）
const char* ef_runtime_layer_texture(void* rt, int index); // 贴图文件名（空=无）
int ef_runtime_layer_visible(void* rt, int index);         // 1=可见

// 音频文件名状态（.playBGM/.playSE/.playVoice 维护；空串=无/已停）
const char* ef_runtime_bgm(void* rt);
const char* ef_runtime_se(void* rt);
const char* ef_runtime_voice(void* rt);

// OGG → WAV 解码（stb_vorbis；iOS 不原生支持 Vorbis）。1 成功 / 0 失败。
int ef_audio_decode_ogg_to_wav(const char* in_path, const char* out_path);

// 演出事件：.shakeScreen 抖动（读即清）；.movie 视频文件名（空=无/已停，"*" 已在引擎侧归空）
int ef_runtime_take_shake(void* rt);
const char* ef_runtime_movie(void* rt);

// 音量 getter（设置面板用；setter 已有 ef_runtime_set_*_volume）
float ef_runtime_get_bgm_volume(void* rt);
float ef_runtime_get_se_volume(void* rt);
float ef_runtime_get_voice_volume(void* rt);

// 状态查询（外壳提示用）
const char* ef_runtime_error(void* rt);
int ef_runtime_finished(void* rt);

#ifdef __cplusplus
}
#endif
