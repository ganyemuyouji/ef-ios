#!/usr/bin/env python3
"""paz_bruteforce.py — 对短 RC4 密钥进行暴力破解。

对 4 字符小写字母密钥 (26^4 ≈ 45.7万) 进行穷举，检查解密后首 256 字节的可读比例。
若找到高可读比例的密钥，输出并尝试解密完整 scr.paz 目录表。

用法：python paz_bruteforce.py <paz文件> [密钥长度]
"""

import itertools
import string
import sys
import time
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
    if len(sys.argv) < 2:
        print("用法: python paz_bruteforce.py <paz文件> [密钥长度=4]")
        sys.exit(2)

    path = Path(sys.argv[1])
    keylen = int(sys.argv[2]) if len(sys.argv) > 2 else 4

    if not path.is_file():
        print(f"错误：{path} 不存在")
        sys.exit(2)

    data = path.read_bytes()
    if data.startswith(SIGNATURE):
        body = data[len(SIGNATURE):]
    else:
        body = data[:2048]

    test_bytes = body[:256]
    charset = string.ascii_lowercase
    total = len(charset) ** keylen
    print(f"暴力破解 {keylen} 字符小写字母 RC4 密钥，共 {total:,} 个候选")
    print(f"测试数据：scr.paz 前 256 字节加密数据")
    print()

    start = time.time()
    best_ratio = 0.0
    best_key = None
    best_dec = None
    found = []

    count = 0
    for combo in itertools.product(charset, repeat=keylen):
        key = "".join(combo).encode("ascii")
        dec = try_rc4(test_bytes, key)
        ratio = printable_ratio(dec)
        count += 1

        if ratio > best_ratio:
            best_ratio = ratio
            best_key = key
            best_dec = dec

        if ratio > 0.75:
            found.append((key, ratio, dec[:64]))
            print(f"  找到候选密钥: {key!r} 可读比例={ratio:.2f}")
            print(f"    解密首64: {dec[:64]}")
            if len(found) >= 10:
                break

        if count % 100000 == 0:
            elapsed = time.time() - start
            rate = count / elapsed if elapsed > 0 else 0
            print(f"  进度：{count:,}/{total:,} ({count/total*100:.1f}%)，最佳比例={best_ratio:.2f} ({best_key!r})，速度={rate:.0f} key/s")

    elapsed = time.time() - start
    print(f"\n完成：{count:,} 个密钥，耗时 {elapsed:.1f} 秒")
    print(f"最佳可读比例：{best_ratio:.2f} (密钥: {best_key!r})")
    if best_dec:
        print(f"  解密首64: {best_dec[:64]}")

    if found:
        print(f"\n找到 {len(found)} 个高可读比例候选密钥：")
        for key, ratio, preview in found:
            print(f"  {key!r}: 可读比例={ratio:.2f} 首64: {preview}")
    else:
        print("\n未找到可读比例 > 0.75 的密钥")


if __name__ == "__main__":
    main()
