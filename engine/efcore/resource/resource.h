#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <memory>
#include <stdexcept>

namespace efcore {
namespace resource {

// 位图：RGBA8 预乘或非预乘，由 decoder 决定
struct Bitmap {
    int width = 0;
    int height = 0;
    // 行优先，每像素 4 字节 (R,G,B,A)
    std::vector<std::uint8_t> rgba;
};

// 音频片段
struct AudioClip {
    int sample_rate = 0;
    int channels = 0;          // 1=mono, 2=stereo
    std::vector<float> samples; // 归一化 float PCM，[-1,1]
};

// 解码结果
struct DecodeError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// ---------- PNG ----------
Bitmap decode_png(const std::uint8_t* data, std::size_t len);

// ---------- OGG/Vorbis ----------
AudioClip decode_ogg(const std::uint8_t* data, std::size_t len);

// ---------- WAV ----------
AudioClip decode_wav(const std::uint8_t* data, std::size_t len);

// ---------- Musica ANI/SQZ ----------
// ANI：逐帧位图序列（用于立绘/背景动画）
struct AniFrame {
    Bitmap bitmap;
    int duration_ms = 0;
};
struct AniAnimation {
    std::vector<AniFrame> frames;
};
AniAnimation decode_ani(const std::uint8_t* data, std::size_t len);

// SQZ：压缩图块/脚本资源（视具体变体而定，骨架仅原样返回字节）
std::vector<std::uint8_t> decode_sqz(const std::uint8_t* data, std::size_t len);

// ---------- 解码入口约定 ----------
// 调用方自行读入文件字节（设备端为解包后的明文资产目录），再调用 decode_*。

} // namespace resource
} // namespace efcore
