#!/usr/bin/env python3
"""paz_detour_keys.py — 用 .detour 节数据作为 RC4 密钥尝试解密 scr.paz。

对 .detour 节的每个 4-32 字节窗口作为 RC4 密钥，检查解密后可读比例。
"""

import sys
from pathlib import Path

SIGNATURE = b"ef_latter_en_AA\0"


def try_rc4(data: bytes, key: bytes) -> bytes:
    if not key:
        return data
    S = list(range(256))
    j = 0
    for i in range(256):
        j = (j + S[i] + key[i % len(key)]) & 0xFF
        S[i], S[j] = S[j], S[i]
    i = j = 0
    out = bytearray()
    for b in data:
        i = (i + 1) & 0xFF
        j = (j + S[i]) & 0xFF
        S[i], S[j] = S[j], S[i]
        out.append(b ^ S[(S[i] + S[j]) & 0xFF])
    return bytes(out)


def printable_ratio(buf: bytes) -> float:
    if not buf:
        return 0.0
    return sum(1 for b in buf if 32 <= b < 127 or b in (9, 10, 13)) / len(buf)


def main() -> None:
    if len(sys.argv) < 3:
        print("用法: python paz_detour_keys.py <hooked EXE> <scr.paz>")
        sys.exit(2)

    hooked_path = Path(sys.argv[1])
    paz_path = Path(sys.argv[2])

    if not hooked_path.is_file():
        print(f"错误：{hooked_path} 不存在")
        sys.exit(2)
    if not paz_path.is_file():
        print(f"错误：{paz_path} 不存在")
        sys.exit(2)

    hooked_data = hooked_path.read_bytes()
    # .detour section: raw_ptr=0x1fb400, raw_size=0x2000
    detour = hooked_data[0x1FB400:0x1FB400 + 0x2000]

    paz_data = paz_path.read_bytes()
    if paz_data.startswith(SIGNATURE):
        body = paz_data[len(SIGNATURE):]
    else:
        body = paz_data[:2048]

    test_bytes = body[:512]

    print(f"在 .detour 节 ({len(detour)} 字节) 中搜索 RC4 密钥：")
    print(f"测试 scr.paz 前 512 字节加密数据")
    print()

    best_ratio = 0.0
    best_key = None
    best_dec = None
    found = []

    count = 0
    for start in range(len(detour) - 3):
        for key_len in range(4, 33):
            if start + key_len > len(detour):
                break
            key = detour[start:start + key_len]
            # Skip all zeros or all same byte
            if len(set(key)) <= 1:
                continue
            dec = try_rc4(test_bytes, key)
            ratio = printable_ratio(dec)
            count += 1

            if ratio > best_ratio:
                best_ratio = ratio
                best_key = key
                best_dec = dec

            if ratio > 0.75:
                found.append((key, ratio, dec[:64], start, key_len))
                print(f"  找到候选: offset=0x{start:x} 长度={key_len} 密钥={key!r} 可读比例={ratio:.2f}")
                print(f"    解密首64: {dec[:64]}")
                if len(found) >= 10:
                    break
        if len(found) >= 10:
            break

    print(f"\n完成：{count:,} 个密钥候选")
    print(f"最佳可读比例：{best_ratio:.4f}")
    if best_key:
        print(f"  最佳密钥: offset 未记录 长度={len(best_key)} {best_key.hex()}")
        print(f"  解密首64: {best_dec[:64]}")

    if found:
        print(f"\n找到 {len(found)} 个高可读比例候选密钥")
    else:
        print("\n未找到可读比例 > 0.75 的密钥")


if __name__ == "__main__":
    main()
