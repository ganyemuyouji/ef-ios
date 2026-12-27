#!/usr/bin/env python3
"""paz_pe_keys.py — 尝试基于 PE 头部字段的 RC4 密钥，以及多字节重复 XOR。"""

import struct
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


def xor_repeat(data: bytes, key: bytes) -> bytes:
    return bytes(b ^ key[i % len(key)] for i, b in enumerate(data))


def printable_ratio(buf: bytes) -> float:
    if not buf:
        return 0.0
    return sum(1 for b in buf if 32 <= b < 127 or b in (9, 10, 13)) / len(buf)


def main() -> None:
    if len(sys.argv) < 2:
        print("用法: python paz_pe_keys.py <scr.paz> [pe文件]")
        sys.exit(2)

    paz_path = Path(sys.argv[1])
    pe_path = Path(sys.argv[2]) if len(sys.argv) > 2 else Path(
        "/c/steam/steamapps/common/ef - the latter tale/ef_latter_AA.exe"
    )

    if not paz_path.is_file():
        print(f"错误：{paz_path} 不存在")
        sys.exit(2)

    data = paz_path.read_bytes()
    if data.startswith(SIGNATURE):
        body = data[len(SIGNATURE):]
    else:
        body = data[:2048]

    enc = body[:256]

    # PE-derived keys
    pe_keys = []
    if pe_path.is_file():
        pdata = pe_path.read_bytes()
        e_lfanew = struct.unpack_from("<I", pdata, 0x3c)[0]
        # Optional header fields
        magic = struct.unpack_from("<H", pdata, e_lfanew + 24)[0]
        if magic == 0x10b:  # PE32
            image_base = struct.unpack_from("<I", pdata, e_lfanew + 28)[0]
            entry_point = struct.unpack_from("<I", pdata, e_lfanew + 40)[0]
            pe_keys.append(("ImageBase", struct.pack("<I", image_base)))
            pe_keys.append(("EntryPoint", struct.pack("<I", entry_point)))
            # TimeDateStamp
            timestamp = struct.unpack_from("<I", pdata, e_lfanew + 20)[0]
            pe_keys.append(("TimeDateStamp", struct.pack("<I", timestamp)))
            # SizeOfCode, SizeOfInitializedData, etc.
            sizeof_code = struct.unpack_from("<I", pdata, e_lfanew + 56)[0]
            pe_keys.append(("SizeOfCode", struct.pack("<I", sizeof_code)))
        # DOS header fields
        e_magic = struct.unpack_from("<H", pdata, 0)[0]
        pe_keys.append(("e_magic", struct.pack("<H", e_magic)))
        e_lfanew_bytes = struct.pack("<I", e_lfanew)
        pe_keys.append(("e_lfanew", e_lfanew_bytes))

    print("尝试基于 PE 头部的 RC4 密钥：")
    found = False
    for label, key in pe_keys:
        dec = try_rc4(enc, key)
        ratio = printable_ratio(dec)
        if ratio > 0.5:
            print(f"  {label}: key={key.hex()} 可读比例={ratio:.2f}")
            print(f"    解密首64: {dec[:64]}")
            found = True

    if not found:
        print("  未找到 PE 头部密钥")

    # Multi-byte repeating XOR (not RC4)
    print("\n尝试多字节重复 XOR（非 RC4）：")
    # Try keys derived from header string
    header = b"ef_latter_en_AA"
    for key_len in range(1, 17):
        key = header[:key_len]
        dec = xor_repeat(enc, key)
        ratio = printable_ratio(dec)
        if ratio > 0.5:
            print(f"  头部前{key_len}字节 XOR: key={key!r} 可读比例={ratio:.2f}")
            print(f"    解密首64: {dec[:64]}")
            found = True

    # Try single byte XOR at various positions
    for key_byte in range(256):
        dec = xor_repeat(enc, bytes([key_byte]))
        ratio = printable_ratio(dec)
        if ratio > 0.6:
            print(f"  单字节 XOR 0x{key_byte:02x}: 可读比例={ratio:.2f}")
            print(f"    解密首64: {dec[:64]}")
            found = True

    if not found:
        print("  未找到 XOR 密钥")


if __name__ == "__main__":
    main()
