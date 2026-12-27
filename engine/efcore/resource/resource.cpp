#include "resource.h"

#include <cstring>
#include <stdexcept>
#include <vector>
#include <cstdint>
#include <zlib.h>

namespace efcore {
namespace resource {

namespace {

[[noreturn]] [[maybe_unused]] void not_implemented(const char* fmt) {
    throw DecodeError(std::string("未实现解码器: ") + fmt);
}

// ---------- zlib inflate（解压 IDAT 原始 deflate 流）----------
std::vector<std::uint8_t> inflate_data(const std::uint8_t* in, std::size_t in_len) {
    std::vector<std::uint8_t> out;
    z_stream zs{};
    zs.next_in = const_cast<Bytef*>(in);
    zs.avail_in = (uInt)in_len;
    if (inflateInit(&zs) != Z_OK) throw DecodeError("zlib inflateInit 失败");
    std::uint8_t buf[65536];
    int ret = 0;
    do {
        zs.next_out = buf;
        zs.avail_out = (uInt)sizeof(buf);
        ret = inflate(&zs, Z_NO_FLUSH);
        if (ret == Z_STREAM_ERROR || ret == Z_DATA_ERROR || ret == Z_MEM_ERROR) {
            inflateEnd(&zs);
            throw DecodeError("zlib inflate 失败");
        }
        std::size_t have = sizeof(buf) - zs.avail_out;
        out.insert(out.end(), buf, buf + have);
    } while (ret != Z_STREAM_END);
    inflateEnd(&zs);
    return out;
}

// Paeth 预测器（PNG 过滤类型 4 用）
int paeth(int a, int b, int c) {
    int p = a + b - c;
    int pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

// 对一行做解过滤：raw 是当前行（已放入 prev/cur 缓冲），bpp 每像素字节数
void unfilter_row(std::uint8_t* cur, const std::uint8_t* prev,
                  std::size_t bytes, int bpp, int filter) {
    if (filter == 0) return;  // None
    for (std::size_t i = 0; i < bytes; ++i) {
        int a = (i >= (std::size_t)bpp) ? cur[i - bpp] : 0;
        int b = prev ? prev[i] : 0;
        int c = (prev && i >= (std::size_t)bpp) ? prev[i - bpp] : 0;
        int v = cur[i];
        if (filter == 1) v += a;                                 // Sub
        else if (filter == 2) v += b;                            // Up
        else if (filter == 3) v += (a + b) / 2;                  // Average
        else if (filter == 4) v += paeth(a, b, c);               // Paeth
        cur[i] = (std::uint8_t)(v & 0xff);
    }
}

// 读取大端整数
std::uint32_t read_be32(const std::uint8_t* p) {
    return ((std::uint32_t)p[0] << 24) | ((std::uint32_t)p[1] << 16) |
           ((std::uint32_t)p[2] << 8) | (std::uint32_t)p[3];
}
[[maybe_unused]] std::uint16_t read_be16(const std::uint8_t* p) {
    return ((std::uint16_t)p[0] << 8) | (std::uint16_t)p[1];
}

} // namespace

// ================= PNG =================
// 支持：非交织、位深 8（灰度/真彩/调色板/灰度+Alpha/真彩+Alpha）、
// 可选 tRNS 透明、PLTE 调色板。输出 RGBA8 非预乘。
Bitmap decode_png(const std::uint8_t* data, std::size_t len) {
    if (len < 8) throw DecodeError("PNG 文件过短");
    static const std::uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (std::memcmp(data, sig, 8) != 0) throw DecodeError("非 PNG 文件");

    std::size_t pos = 8;
    std::uint32_t width = 0, height = 0;
    int bit_depth = 0, color_type = 0, compression = 0, filter_method = 0, interlace = 0;
    std::vector<std::uint8_t> palette;   // RGB 三元组
    bool has_trns = false;
    std::vector<std::uint8_t> trns;      // 调色板索引透明度 或 灰度/真彩透明样本
    std::vector<std::uint8_t> idat;      // 所有 IDAT 分段拼接
    bool ihdr_seen = false;

    auto require_ihdr = [&]() {
        if (!ihdr_seen) throw DecodeError("PNG 缺少 IHDR");
    };

    while (pos < len) {
        if (pos + 8 > len) break;
        std::uint32_t chunk_len = read_be32(data + pos);
        std::uint8_t ctype[5] = {0};
        std::memcpy(ctype, data + pos + 4, 4);
        const std::uint8_t* chunk = data + pos + 8;
        pos += 8 + chunk_len + 4;   // 长度+类型(8) + 数据(chunk_len) + CRC(4)
        if (pos > len) throw DecodeError("PNG chunk 长度越界");
        if (std::memcmp(ctype, "IHDR", 4) != 0) require_ihdr();  // IHDR 必须是第一个块

        if (std::memcmp(ctype, "IHDR", 4) == 0) {
            if (chunk_len < 13) throw DecodeError("IHDR 过短");
            ihdr_seen = true;
            width = read_be32(chunk);
            height = read_be32(chunk + 4);
            bit_depth = chunk[8];
            color_type = chunk[9];
            compression = chunk[10];
            filter_method = chunk[11];
            interlace = chunk[12];
            if (compression != 0 || filter_method != 0)
                throw DecodeError("PNG 不支持的压缩/过滤方法");
            if (interlace != 0) throw DecodeError("PNG 暂不支持交织");
            if (bit_depth != 8) throw DecodeError("PNG 暂只支持位深 8");
        } else if (std::memcmp(ctype, "PLTE", 4) == 0) {
            if (chunk_len % 3 != 0) throw DecodeError("PLTE 长度非 3 的倍数");
            palette.assign(chunk, chunk + chunk_len);
        } else if (std::memcmp(ctype, "tRNS", 4) == 0) {
            has_trns = true;
            trns.assign(chunk, chunk + chunk_len);
        } else if (std::memcmp(ctype, "IDAT", 4) == 0) {
            idat.insert(idat.end(), chunk, chunk + chunk_len);
        } else if (std::memcmp(ctype, "IEND", 4) == 0) {
            break;
        }
        // 其它 chunk（cHRM/gAMA/etc.）忽略
    }
    if (!ihdr_seen) throw DecodeError("PNG 缺少 IHDR");
    if (idat.empty()) throw DecodeError("PNG 无 IDAT 数据");

    std::vector<std::uint8_t> raw = inflate_data(idat.data(), idat.size());

    // 判定每像素通道数与色彩类型
    int channels = 0;   // 用于过滤时的 bpp（字节/像素，未解码前）
    bool gray = false, alpha = false, palette_mode = false;
    switch (color_type) {
        case 0: channels = 1; gray = true; break;             // 灰度
        case 2: channels = 3; break;                          // 真彩
        case 3: channels = 1; palette_mode = true; break;     // 调色板
        case 4: channels = 2; gray = true; alpha = true; break;
        case 6: channels = 3; alpha = true; break;            // 真彩+Alpha
        default: throw DecodeError("PNG 不支持的色彩类型");
    }
    int bpp = channels;  // 8 位深时每通道 1 字节

    std::size_t row_bytes = width * (std::size_t)bpp;
    std::size_t stride = row_bytes + 1;  // 每行前面 1 字节过滤类型
    if (raw.size() < height * stride) throw DecodeError("PNG 解压数据不足");

    Bitmap bm;
    bm.width = (int)width;
    bm.height = (int)height;
    bm.rgba.assign(width * height * 4, 0);

    std::vector<std::uint8_t> prev(row_bytes, 0);
    std::vector<std::uint8_t> cur(row_bytes);
    const std::uint8_t* src = raw.data();

    for (std::uint32_t y = 0; y < height; ++y) {
        int filter = src[0];
        std::memcpy(cur.data(), src + 1, row_bytes);
        unfilter_row(cur.data(), prev.empty() ? nullptr : prev.data(), row_bytes, bpp, filter);
        std::swap(prev, cur);

        std::uint8_t* dst = &bm.rgba[y * width * 4];
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::uint8_t* px = &prev[x * (std::size_t)bpp];
            std::uint8_t r = 0, g = 0, bb = 0, a = 255;
            if (palette_mode) {
                std::size_t idx = px[0];
                if (idx * 3 + 2 < palette.size()) {
                    r = palette[idx * 3];
                    g = palette[idx * 3 + 1];
                    bb = palette[idx * 3 + 2];
                }
                if (has_trns && idx < trns.size()) a = trns[idx];
            } else if (gray) {
                r = g = bb = px[0];
                if (alpha) { a = px[1]; }
                else if (has_trns && trns.size() >= 2 &&
                         px[0] == trns[0] && px[0] == trns[1]) { a = 0; }
            } else {  // truecolor 或 truecolor+alpha
                r = px[0]; g = px[1]; bb = px[2];
                if (alpha) { a = px[3]; }
                else if (has_trns && trns.size() >= 6 &&
                         px[0] == trns[0] && px[1] == trns[1] &&
                         px[2] == trns[2]) { a = 0; }
            }
            dst[0] = r; dst[1] = g; dst[2] = bb; dst[3] = a;
            dst += 4;
        }
    }
    return bm;
}

// ================= WAV =================
// 支持 PCM WAV（8/16/24/32 位，单/双声道），输出 [-1,1] float PCM。
// 注意：实际游戏音频为 OGG，Vorbis 解码需 libvorbis 或平台框架，此处仅实现 WAV。
AudioClip decode_wav(const std::uint8_t* data, std::size_t len) {
    AudioClip clip;
    if (len < 12) throw DecodeError("WAV 文件过短");
    if (std::memcmp(data, "RIFF", 4) != 0 ||
        std::memcmp(data + 8, "WAVE", 4) != 0)
        throw DecodeError("非 WAV 文件");

    auto read_le16 = [](const std::uint8_t* p) {
        return (std::uint16_t)p[0] | ((std::uint16_t)p[1] << 8);
    };
    auto read_le32 = [](const std::uint8_t* p) {
        return (std::uint32_t)p[0] | ((std::uint32_t)p[1] << 8) |
               ((std::uint32_t)p[2] << 16) | ((std::uint32_t)p[3] << 24);
    };

    std::size_t pos = 12;
    std::uint16_t audio_format = 0, channels = 0, bits = 0;
    std::uint32_t sample_rate = 0;
    std::size_t data_offset = 0, data_size = 0;
    bool fmt_seen = false, data_seen = false;

    while (pos + 8 <= len && !(fmt_seen && data_seen)) {
        std::uint32_t chunk_len = read_le32(data + pos);
        const char* ctype = (const char*)(data + pos + 4);
        const std::uint8_t* chunk = data + pos + 8;
        pos += 8 + chunk_len;
        if (pos > len) throw DecodeError("WAV chunk 长度越界");
        if (std::memcmp(ctype, "fmt ", 4) == 0) {
            if (chunk_len < 16) throw DecodeError("WAV fmt 过短");
            audio_format = read_le16(chunk);
            channels = read_le16(chunk + 2);
            sample_rate = read_le32(chunk + 4);
            bits = read_le16(chunk + 14);
            fmt_seen = true;
        } else if (std::memcmp(ctype, "data", 4) == 0) {
            data_offset = pos - chunk_len;
            data_size = chunk_len;
            data_seen = true;
        }
    }
    if (!fmt_seen || !data_seen) throw DecodeError("WAV 缺少 fmt/data chunk");
    if (audio_format != 1) throw DecodeError("WAV 非 PCM 格式");

    clip.sample_rate = (int)sample_rate;
    clip.channels = (int)channels;
    int bytes_per_sample = bits / 8;
    if (bytes_per_sample == 0) throw DecodeError("WAV 位数无效");
    std::size_t frame_bytes = (std::size_t)bytes_per_sample * channels;
    std::size_t frame_count = data_size / frame_bytes;
    clip.samples.reserve(frame_count * channels);

    const std::uint8_t* p = data + data_offset;
    for (std::size_t i = 0; i < frame_count; ++i) {
        for (int ch = 0; ch < channels; ++ch) {
            int64_t raw = 0;
            for (int b = 0; b < bytes_per_sample; ++b)
                raw |= (int64_t)(p[b]) << (8 * b);
            p += bytes_per_sample;
            // 归一化到 [-1,1]（有符号整数，8 位为偏移二进制）
            double v;
            if (bits == 8) v = (raw - 128) / 128.0;
            else if (bits == 16) v = (int16_t)raw / 32768.0;
            else if (bits == 24) v = (int32_t)(raw << 8) / 8388608.0;
            else v = (int32_t)raw / 2147483648.0;
            clip.samples.push_back((float)v);
        }
    }
    return clip;
}

} // namespace resource
} // namespace efcore
