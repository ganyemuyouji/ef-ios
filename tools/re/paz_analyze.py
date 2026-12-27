#!/usr/bin/env python3
"""paz_analyze.py — Musica PAZ 变体结构分析与密钥测试框架。

已知（本机 scr.paz）：
  - 偏移 0x00：签名 "ef_latter_en_AA" + 0x00（16 字节）
  - 偏移 0x10 起：高熵数据，疑似 RC4/Blowfish 加密的目录表
  - 文件大小：665,028 字节
  - DLL/EXE 中出现 RC4、XOR、key、PaZ 片段，但未找到明文完整密钥

本工具只读，不修改任何游戏文件。用于：
  1.  dump 完整头部/目录表原始字节；
  2.  尝试候选 RC4 密钥解密目录表，并校验结果是否为可读的文件名列表。
"""

import sys
from pathlib import Path

SIGNATURE = b"ef_latter_en_AA\0"


def read_paz(path: Path) -> bytes:
    return path.read_bytes()


def split_signature(data: bytes):
    if data.startswith(SIGNATURE):
        return SIGNATURE, data[len(SIGNATURE):]
    return b"", data


def try_rc4(data: bytes, key: bytes) -> bytes:
    """RC4 PRGA，用于测试候选密钥。"""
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


def is_printable_names_table(buf: bytes) -> bool:
    """粗略判断解密后是否为可读的文件名/目录表。"""
    if not buf:
        return False
    printable = sum(1 for b in buf if 32 <= b < 127 or b in (9, 10, 13))
    return printable / len(buf) > 0.75


def main() -> None:
    if len(sys.argv) < 2:
        print("用法: python paz_analyze.py <paz文件> [候选密钥1] [候选密钥2] ...")
        sys.exit(2)
    path = Path(sys.argv[1])
    if not path.is_file():
        print(f"错误：{path} 不存在")
        sys.exit(2)
    data = read_paz(path)
    sig, body = split_signature(data)
    print(f"文件：{path}  大小：{len(data)} 字节")
    print(f"签名：{sig!r}  长度：{len(sig)}")
    print(f"正文（签名后）长度：{len(body)} 字节")
    print("正文前 64 字节 hex:", body[:64].hex())

    keys = sys.argv[2:]
    if keys:
        print(f"\n尝试 {len(keys)} 个候选 RC4 密钥：")
        for k in keys:
            kb = k.encode("utf-8")
            dec = try_rc4(body[:512], kb)
            ok = is_printable_names_table(dec)
            print(f"  密钥 {k!r}: 可读比例 {'是' if ok else '否'}  首32字节: {dec[:32]!r}")
    else:
        print("\n未提供候选密钥。示例：python paz_analyze.py scr.paz mykey ef_latter")


if __name__ == "__main__":
    main()