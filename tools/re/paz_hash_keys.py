#!/usr/bin/env python3
"""paz_hash_keys.py — 尝试基于哈希的 RC4 密钥。

尝试 MD5/SHA1/SHA256 的常见字符串作为密钥，以及
PE 头部字段派生的密钥。
"""

import hashlib
import itertools
import string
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


def test_key(label: str, key: bytes, enc: bytes) -> float:
    dec = try_rc4(enc[:512], key)
    ratio = printable_ratio(dec)
    if ratio > 0.5:
        print(f"  {label}: key={key.hex()} ({key!r}) 可读比例={ratio:.2f}")
        print(f"    解密首64: {dec[:64]}")
    return ratio


def main() -> None:
    if len(sys.argv) < 2:
        print("用法: python paz_hash_keys.py <scr.paz>")
        sys.exit(2)

    path = Path(sys.argv[1])
    if not path.is_file():
        print(f"错误：{path} 不存在")
        sys.exit(2)

    data = path.read_bytes()
    if data.startswith(SIGNATURE):
        body = data[len(SIGNATURE):]
    else:
        body = data[:2048]

    enc = body[:512]

    # Common strings to hash
    common_strings = [
        "ef_latter", "ef_latter_cn", "ef_latter_en_AA",
        "musica", "NAVEL", "navel", "Navel",
        "scr.paz", "bgm.paz", "sys.paz", "voice.paz",
        "paz", "key", "RC4", "archive",
        "悠久之翼", "ef", "latter", "tale",
        "the latter tale", "ef_latter_tale",
        "password", "secret", "game", "data",
        "script", "scenario",
    ]

    print("尝试哈希派生密钥：")
    found = False
    for s in common_strings:
        for algo in ["md5", "sha1", "sha256"]:
            h = hashlib.new(algo, s.encode("utf-8")).digest()
            ratio = test_key(f"{algo}({s!r})", h, enc)
            if ratio > 0.5:
                found = True
        # Also try the string itself encoded in various ways
        for enc_name in ["utf-8", "gbk", "shift_jis"]:
            try:
                kb = s.encode(enc_name)
                ratio = test_key(f"raw({s!r},{enc_name})", kb, enc)
                if ratio > 0.5:
                    found = True
            except Exception:
                pass

    if not found:
        print("  未找到哈希派生密钥（可读比例 > 0.5）")

    # Try 4-byte windows from .text section of hooked EXE near PAZ code
    # .text: raw_ptr=0x400, raw_size=0x154e00
    hooked_path = Path("/c/steam/steamapps/common/ef - the latter tale/ef_latter_AA_hooked.exe")
    if hooked_path.is_file():
        hdata = hooked_path.read_bytes()
        text_data = hdata[0x400:0x400 + 0x154e00]
        print(f"\n尝试 .text 节 4-8 字节窗口作为 RC4 密钥：")
        best_ratio = 0.0
        best_key = None
        count = 0
        for start in range(0, len(text_data) - 3, 4):  # 4-byte aligned
            for key_len in [4, 5, 6, 8]:
                if start + key_len > len(text_data):
                    continue
                key = text_data[start:start + key_len]
                if len(set(key)) <= 1:
                    continue
                dec = try_rc4(enc[:256], key)
                ratio = printable_ratio(dec)
                count += 1
                if ratio > best_ratio:
                    best_ratio = ratio
                    best_key = key
                if ratio > 0.7:
                    print(f"  找到候选: offset=0x{0x400+start:x} 长度={key_len} {key.hex()} 可读比例={ratio:.2f}")
                    found = True
        print(f"  测试了 {count:,} 个窗口，最佳比例={best_ratio:.4f}")
        if best_key:
            print(f"  最佳密钥: {best_key.hex()}")


if __name__ == "__main__":
    main()
