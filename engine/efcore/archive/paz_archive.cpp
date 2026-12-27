#include "paz_archive.h"
#include <cstring>
#include <algorithm>

namespace efcore {
namespace archive {

void PazVolume::open(const std::string& path) {
    path_ = path;
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        throw std::runtime_error("无法打开 PAZ: " + path);
    }
    // TODO：按实际 Musica/ef 变体格式解析目录表并填充 entries_。
    // 目前先按未知格式留桩，entries_ 为空，供后续密钥恢复后补齐。
    entries_.clear();
    dir_offset_ = 0;
    dir_size_ = 0;
}

const PazEntry& PazVolume::entry(std::size_t idx) const {
    if (idx >= entries_.size()) {
        throw std::out_of_range("PazVolume 条目索引越界");
    }
    return entries_[idx];
}

const PazEntry* PazVolume::find(const std::string& name) const {
    for (const auto& e : entries_) {
        if (e.name == name) return &e;
    }
    return nullptr;
}

std::vector<std::uint8_t> PazVolume::read_raw(const PazEntry& e) const {
    if (e.size > kMaxReadBytes) {
        throw std::runtime_error("条目超过内存上限: " + e.name);
    }
    std::ifstream f(path_, std::ios::binary);
    if (!f) {
        throw std::runtime_error("无法打开 PAZ: " + path_);
    }
    f.seekg(std::streampos(e.offset));
    if (!f) {
        throw std::runtime_error("PAZ 定位失败: " + e.name);
    }
    std::vector<std::uint8_t> buf(static_cast<std::size_t>(e.comp_size > 0 ? e.comp_size : e.size));
    f.read(reinterpret_cast<char*>(buf.data()),
           static_cast<std::streamsize>(buf.size()));
    if (!f && !f.eof()) {
        throw std::runtime_error("PAZ 读取失败: " + e.name);
    }
    buf.resize(static_cast<std::size_t>(f.gcount()));
    return buf;
}

std::vector<std::uint8_t> PazVolume::read(const PazEntry& e,
                                          DecryptFn decrypt,
                                          void* user_ctx) const {
    auto buf = read_raw(e);
    if (decrypt) {
        std::vector<std::uint8_t> out;
        if (!decrypt(buf.data(), buf.size(), user_ctx, out)) {
            throw std::runtime_error("解密失败: " + e.name);
        }
        return out;
    }
    return buf;
}

void PazVolumeSet::add_volume(std::unique_ptr<PazVolume> vol) {
    volumes_.push_back(std::move(vol));
}

PazVolumeSet::Found PazVolumeSet::find(const std::string& name) const {
    for (auto& v : volumes_) {
        if (auto* e = v->find(name)) {
            return Found{v.get(), e};
        }
    }
    return Found{nullptr, nullptr};
}

std::vector<std::uint8_t> PazVolumeSet::read(const std::string& name,
                                             DecryptFn decrypt,
                                             void* user_ctx) const {
    auto f = find(name);
    if (!f.vol || !f.ent) {
        throw std::runtime_error("条目不存在: " + name);
    }
    return f.vol->read(*f.ent, decrypt, user_ctx);
}

} // namespace archive
} // namespace efcore
