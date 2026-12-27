#!/usr/bin/env python3
"""paz_known_plaintext.py — 已知明文攻击 PAZ 目录表。

思路：PAZ 目录表通常包含文件名（如 "scr.paz", "bgm.paz" 等，或脚本文件名）。
如果目录表中某处出现已知文件名，可以将其与加密数据异或，恢复 RC4 密钥流。
然后利用密钥流片段尝试推导更多目录表内容，或直接验证 RC4 密钥。

用法：python paz_known_plaintext.py <paz文件>
"""

import sys
from pathlib import Path

SIGNATURE = b"ef_latter_en_AA\0"


def load_body(path: Path) -> bytes:
    data = path.read_bytes()
    if data.startswith(SIGNATURE):
        return data[len(SIGNATURE):]
    return data[:2048]


def xor(a: bytes, b: bytes) -> bytes:
    return bytes(x ^ y for x, y in zip(a, b))


def try_known_plaintext(enc: bytes, offset: int, known: bytes) -> bytes:
    """在 enc[offset:] 处应用已知明文 known，返回推导的密钥流片段。"""
    if offset + len(known) > len(enc):
        return b""
    return xor(enc[offset:offset + len(known)], known)


def printable_ratio(buf: bytes) -> float:
    if not buf:
        return 0.0
    return sum(1 for b in buf if 32 <= b < 127 or b in (9, 10, 13)) / len(buf)


def main() -> None:
    if len(sys.argv) < 2:
        print("用法: python paz_known_plaintext.py <paz文件>")
        sys.exit(2)

    path = Path(sys.argv[1])
    if not path.is_file():
        print(f"错误：{path} 不存在")
        sys.exit(2)

    enc = load_body(path)
    print(f"文件：{path}  加密数据长度：{len(enc)} 字节")
    print(f"前 64 字节加密数据：{enc[:64].hex()}")

    # PAZ 目录表可能包含的已知文件名
    known_names = [
        b"scr.paz", b"bgm.paz", b"sys.paz", b"se.paz", b"st.paz",
        b"voice.paz", b"mov.paz", b"bg.paz",
        b"opening.scr", b"chapter1.scr", b"chapter2.scr",
        b"system.scr", b"menu.scr", b"title.scr",
        b"config.scr", b"save.scr", b"load.scr",
        b".scr", b".png", b".ogg", b".wav",
        b"scr", b"bgm", b"sys", b"voice",
    ]

    print("\n尝试已知明文攻击（在各偏移处异或已知文件名，查看是否产生可读的密钥流）：")
    found_any = False
    for offset in range(0, min(len(enc), 512)):
        for name in known_names:
            keystream = try_known_plaintext(enc, offset, name)
            if not keystream:
                continue
            # 如果密钥流片段看起来有规律（重复、低熵等），可能是对的
            ratio = printable_ratio(keystream)
            if ratio > 0.6:
                print(f"  偏移 0x{offset:x} 明文 {name!r} -> 密钥流 {keystream.hex()} (可读比例={ratio:.2f})")
                found_any = True

    if not found_any:
        print("  未发现明显的已知明文匹配")

    # 也尝试：如果目录表以文件计数开头（4字节整数），尝试常见计数值
    print("\n尝试目录表以文件计数开头的情形：")
    for count in [1, 2, 3, 4, 5, 8, 10, 16, 32, 64, 100]:
        count_bytes = count.to_bytes(4, "little")
        keystream = xor(enc[:4], count_bytes)
        ratio = printable_ratio(keystream)
        if ratio > 0.5:
            print(f"  计数={count} -> 密钥流前4字节: {keystream.hex()} (可读比例={ratio:.2f})")

    # 尝试简单变换：异或签名、异或位置等
    print("\n尝试简单变换（无密钥）：")
    sig_repeat = (SIGNATURE * ((len(enc) // len(SIGNATURE)) + 1))[:len(enc)]
    dec_sig = xor(enc[:256], sig_repeat[:256])
    print(f"  异或签名重复：可读比例={printable_ratio(dec_sig):.2f}")
    print(f"    首64: {dec_sig[:64]}")

    dec_pos = bytes(b ^ (i & 0xFF) for i, b in enumerate(enc[:256]))
    print(f"  异或位置：可读比例={printable_ratio(dec_pos):.2f}")
    print(f"    首64: {dec_pos[:64]}")

    dec_sub = bytes((b - (i & 0xFF)) & 0xFF for i, b in enumerate(enc[:256]))
    print(f"  减去位置：可读比例={printable_ratio(dec_sub):.2f}")
    print(f"    首64: {dec_sub[:64]}")


if __name__ == "__main__":
    main()
