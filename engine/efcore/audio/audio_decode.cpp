// audio_decode.cpp — OGG(Vorbis) → WAV(PCM16) 离线解码，供外壳用 AVAudioPlayer 播放。
// iOS 不原生支持 Vorbis；stb_vorbis（公有领域）单头解码，WAV 写临时目录后按文件名缓存。
// ABI：ef_audio_decode_ogg_to_wav(输入, 输出) → 1 成功 / 0 失败。

#include "stb_vorbis.c"

#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>

static void put_u32(FILE* f, std::uint32_t v) {
    std::fputc(v & 0xFF, f); std::fputc((v >> 8) & 0xFF, f);
    std::fputc((v >> 16) & 0xFF, f); std::fputc((v >> 24) & 0xFF, f);
}
static void put_u16(FILE* f, std::uint16_t v) {
    std::fputc(v & 0xFF, f); std::fputc((v >> 8) & 0xFF, f);
}

extern "C" int ef_audio_decode_ogg_to_wav(const char* in_path, const char* out_path) {
    if (!in_path || !out_path) return 0;
    int err = 0;
    stb_vorbis* v = stb_vorbis_open_filename(in_path, &err, nullptr);
    if (!v) return 0;
    const stb_vorbis_info info = stb_vorbis_get_info(v);

    FILE* out = std::fopen(out_path, "wb");
    if (!out) { stb_vorbis_close(v); return 0; }

    // WAV 头（44 字节；RIFF 尺寸在解码完成后回填）
    const std::uint16_t channels = static_cast<std::uint16_t>(info.channels);
    const std::uint32_t rate = info.sample_rate;
    const std::uint16_t block = channels * 2;
    std::fwrite("RIFF----WAVEfmt ", 1, 16, out);
    put_u32(out, 16); put_u16(out, 1); put_u16(out, channels);
    put_u32(out, rate); put_u32(out, rate * block);
    put_u16(out, block); put_u16(out, 16);
    std::fwrite("data----", 1, 8, out);

    std::uint32_t bytes = 0;
    const int frames_per_read = 4096;
    short* buf = static_cast<short*>(std::malloc(sizeof(short) * frames_per_read * channels));
    if (!buf) { std::fclose(out); stb_vorbis_close(v); return 0; }
    for (;;) {
        const int n = stb_vorbis_get_frame_short_interleaved(v, channels, buf, frames_per_read * channels);
        if (n <= 0) break;
        const std::size_t sz = static_cast<std::size_t>(n) * channels * sizeof(short);
        if (std::fwrite(buf, 1, sz, out) != sz) { bytes = 0; break; }
        bytes += static_cast<std::uint32_t>(sz);
    }
    std::free(buf);
    stb_vorbis_close(v);

    // 回填尺寸
    if (bytes > 0) {
        std::fseek(out, 4, SEEK_SET);
        put_u32(out, 36 + bytes);
        std::fseek(out, 40, SEEK_SET);
        put_u32(out, bytes);
    }
    std::fclose(out);
    return bytes > 0 ? 1 : 0;
}
