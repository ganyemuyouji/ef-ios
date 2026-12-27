#pragma once

// [已停用 2026-12-26] 设备端只读解包后的明文资产（fuckpaz 序号 6 在 Windows 侧解包，
// 见 progress.md / docs/使用说明.md）。本文件保留作 PAZ 格式参考，不参与构建。

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <memory>
#include <stdexcept>
#include <fstream>

namespace efcore {
namespace archive {

// 单个 PAZ 条目（只读元数据，不缓存内容）
struct PazEntry {
    std::string name;          // 条目名（相对路径）
    std::uint64_t offset = 0;  // 在卷内的偏移（字节）
    std::uint64_t size = 0;    // 解压后大小（字节）
    std::uint64_t comp_size = 0; // 压缩/加密后大小（字节，等于 size 时未压缩）
    int volume = 0;            // 所属卷索引（0 = 主卷，1 = 分卷 A，2 = 分卷 B……）
};

// 解密回调：由上层提供。data 指向已读取的加密/压缩原始字节，
// out 写入解密后字节。返回 false 表示解密失败。
using DecryptFn = bool (*)(const std::uint8_t* data, std::size_t len,
                           void* user_ctx, std::vector<std::uint8_t>& out);

// 单卷 PAZ 只读流式读取
class PazVolume {
public:
    PazVolume() = default;
    PazVolume(const PazVolume&) = delete;
    PazVolume& operator=(const PazVolume&) = delete;

    // 打开指定 .paz 文件，读取目录表（子类按实际格式解析）
    virtual void open(const std::string& path);

    // 条目数
    std::size_t entry_count() const { return entries_.size(); }

    // 按索引取条目
    const PazEntry& entry(std::size_t idx) const;

    // 按名查找条目（线性，条目数通常不大）
    const PazEntry* find(const std::string& name) const;

    // 读取条目原始字节（未解密），按需读取，不整包载入
    std::vector<std::uint8_t> read_raw(const PazEntry& e) const;

    // 读取并（可选）解密条目
    std::vector<std::uint8_t> read(const PazEntry& e,
                                   DecryptFn decrypt = nullptr,
                                   void* user_ctx = nullptr) const;

    const std::string& path() const { return path_; }

protected:
    std::string path_;
    std::vector<PazEntry> entries_;
    std::uint64_t dir_offset_ = 0;   // 目录表在文件中的偏移（子类填充）
    std::uint64_t dir_size_ = 0;     // 目录表大小（子类填充）
};

// 多卷集合：主卷 + 分卷（bg.pazA / bg.pazB……），统一命名空间查找
class PazVolumeSet {
public:
    void add_volume(std::unique_ptr<PazVolume> vol);
    std::size_t volume_count() const { return volumes_.size(); }
    PazVolume* volume(int idx) { return volumes_[idx].get(); }
    const PazVolume* volume(int idx) const { return volumes_[idx].get(); }

    // 跨卷按名查找，返回指向卷及条目
    struct Found { PazVolume* vol; const PazEntry* ent; };
    Found find(const std::string& name) const;

    // 跨卷读取
    std::vector<std::uint8_t> read(const std::string& name,
                                   DecryptFn decrypt = nullptr,
                                   void* user_ctx = nullptr) const;

private:
    std::vector<std::unique_ptr<PazVolume>> volumes_;
};

// 内存上限守护：单次 read 不得超过此值（防止整包载入）
inline constexpr std::uint64_t kMaxReadBytes = 16ull * 1024 * 1024 * 1024; // 16 GiB 上限

} // namespace archive
} // namespace efcore
