#!/usr/bin/env python3
"""test_strategies.py — 尝试多种策略破解 scr.paz 加密"""

import zipfile
import struct
from pathlib import Path

# Load Blowfish tables from the existing test file
bf_P = [
    0x243f6a88, 0x85a308d3, 0x13198a2e, 0x03707344,
    0xa4093822, 0x299f31d0, 0x082efa98, 0xec4e6c89,
    0x452821e6, 0x38d01377, 0xbe5466cf, 0x34e90c6c,
    0xc0ac29b7, 0xc97c50dd, 0x3f84d5b5, 0xb5470917,
    0x9216d5d9, 0x8979fb1b,
]

# Import SBox from test_blowfish_keys
import sys
sys.path.insert(0, str(Path(__file__).parent))
from test_blowfish_keys import _sbox_flat


class Blowfish:
    def __init__(self):
        self.P = list(bf_P)
        self.S = [[_sbox_flat[s * 256 + j] for j in range(256)] for s in range(4)]

    def set_key(self, key: bytes):
        P = self.P
        S = self.S
        key_len = len(key)
        j = 0
        for i in range(18):
            data = key[j] | (key[(j + 1) % key_len] << 8) | (key[(j + 2) % key_len] << 16) | (key[(j + 3) % key_len] << 24)
            j = (j + 4) % key_len
            P[i] ^= data
        data_l = 0
        data_r = 0
        for i in range(0, 18, 2):
            data_l, data_r = self.encipher(data_l, data_r)
            P[i] = data_l
            P[i + 1] = data_r
        for i in range(4):
            for j in range(0, 256, 2):
                data_l, data_r = self.encipher(data_l, data_r)
                S[i][j] = data_l
                S[i][j + 1] = data_r

    def f_function(self, x: int) -> int:
        S = self.S
        a = x & 0xFF
        b = (x >> 8) & 0xFF
        c = (x >> 16) & 0xFF
        d = (x >> 24) & 0xFF
        t1 = (S[0][a] + S[1][b]) & 0xFFFFFFFF
        t2 = t1 ^ S[2][c]
        return (t2 + S[3][d]) & 0xFFFFFFFF

    def encipher(self, xl: int, xr: int):
        P = self.P
        xl ^= P[0]
        for i in range(1, 17, 2):
            xr ^= self.f_function(xl) ^ P[i]
            xl ^= self.f_function(xr) ^ P[i + 1]
        xr ^= P[17]
        return xr, xl

    def decipher(self, xl: int, xr: int):
        P = self.P
        xl ^= P[17]
        for i in range(16, 0, -2):
            xr ^= self.f_function(xl) ^ P[i]
            xl ^= self.f_function(xr) ^ P[i - 1]
        xr ^= P[0]
        return xr, xl


def decrypt_data(data: bytes, key: bytes) -> bytes:
    bf = Blowfish()
    bf.set_key(key)
    if len(data) % 8 != 0:
        raise ValueError(f"数据长度 {len(data)} 不是8的倍数")
    result = bytearray()
    for i in range(0, len(data), 8):
        xl = struct.unpack_from("<I", data, i)[0]
        xr = struct.unpack_from("<I", data, i + 4)[0]
        xl, xr = bf.decipher(xl, xr)
        result.extend(struct.pack("<I", xl))
        result.extend(struct.pack("<I", xr))
    return bytes(result)


def rc4(data: bytes, key: bytes, drop: int = 0) -> bytes:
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
        k = S[(S[i] + S[j]) & 0xFF]
        if drop > 0:
            drop -= 1
            continue
        out.append(b ^ k)
    return bytes(out)


def printable_ratio(buf):
    if not buf:
        return 0.0
    return sum(1 for b in buf if 32 <= b < 127 or b in (9, 10, 13)) / len(buf)


def main():
    zip_path = Path(r"C:\Users\xj\Downloads\脚本、解包相关.zip")
    paz_path = Path(r"C:\steam\steamapps\common\ef - the latter tale/scr.paz")

    with zipfile.ZipFile(zip_path, "r") as z:
        keys_dir = "脚本、解包相关/日曜日专用解包器/key/"
        key_files = sorted([n for n in z.namelist() if n.startswith(keys_dir) and n.endswith(('.datKey', '.topKey'))])
        all_keys = {}
        for n in key_files:
            data = z.read(n)
            name = n.split('/')[-1]
            all_keys[name] = data

    data = paz_path.read_bytes()
    sig = b"ef_latter_en_AA\0"
    body = data[len(sig):]

    header = data[:36]
    toc_len = struct.unpack_from("<I", header, 32)[0]
    simple_key = (toc_len >> 24) & 0xFF
    print(f"toc_len = {toc_len}, simple_key = {simple_key}")

    toc_encrypted = data[36:36 + toc_len]
    toc_xored = bytes(b ^ simple_key for b in toc_encrypted)

    print(f"\n{'='*60}")
    print("策略 1: 所有 13 个密钥作为 RC4 密钥 (含 drop 变体)")
    print(f"{'='*60}")
    best_ratio = 0.0
    best_key = None
    for name, key in all_keys.items():
        for drop in [0, 256, 768]:
            dec = rc4(toc_xored[:1024], key, drop=drop)
            ratio = printable_ratio(dec[:200])
            if ratio > best_ratio:
                best_ratio = ratio
                best_key = f"{name} (drop={drop})"
            if ratio > 0.5:
                print(f"  {name} (drop={drop}): 可读比例={ratio:.2f} <-- 可能!")
                print(f"    前200字节: {dec[:200]}")
    print(f"最佳: {best_key}, 可读比例={best_ratio:.2f}")

    print(f"\n{'='*60}")
    print("策略 2: 所有 13 个密钥作为简单重复 XOR 密钥")
    print(f"{'='*60}")
    best_ratio = 0.0
    for name, key in all_keys.items():
        dec = bytes(b ^ key[i % len(key)] for i, b in enumerate(toc_xored[:1024]))
        ratio = printable_ratio(dec[:200])
        if ratio > best_ratio:
            best_ratio = ratio
        if ratio > 0.5:
            print(f"  {name}: 可读比例={ratio:.2f} <-- 可能!")
            print(f"    前200字节: {dec[:200]}")
    print(f"最佳可读比例={best_ratio:.2f}")

    print(f"\n{'='*60}")
    print("策略 3: 双重 Blowfish (先 A 再 B)")
    print(f"{'='*60}")
    best_ratio = 0.0
    keys_list = list(all_keys.items())
    for i in range(len(keys_list)):
        for j in range(len(keys_list)):
            name1, k1 = keys_list[i]
            name2, k2 = keys_list[j]
            try:
                dec1 = decrypt_data(toc_xored[:1024], k1)
                dec2 = decrypt_data(dec1, k2)
                ratio = printable_ratio(dec2[:200])
                if ratio > best_ratio:
                    best_ratio = ratio
                if ratio > 0.5:
                    print(f"  {name1} -> {name2}: 可读比例={ratio:.2f} <-- 可能!")
                    print(f"    前200字节: {dec2[:200]}")
            except Exception:
                pass
    print(f"最佳可读比例={best_ratio:.2f}")

    print(f"\n{'='*60}")
    print("策略 4: Blowfish 加密 + XOR 简单密钥 (先 Blowfish 解密再 XOR)")
    print(f"{'='*60}")
    best_ratio = 0.0
    for name, key in all_keys.items():
        try:
            dec_bf = decrypt_data(toc_xored[:1024], key)
            # Then XOR with same key
            dec_xor = bytes(b ^ key[i % len(key)] for i, b in enumerate(dec_bf[:200]))
            ratio = printable_ratio(dec_xor)
            if ratio > best_ratio:
                best_ratio = ratio
            if ratio > 0.5:
                print(f"  Blowfish({name}) -> XOR({name}): 可读比例={ratio:.2f} <-- 可能!")
                print(f"    前200字节: {dec_xor[:200]}")
        except Exception:
            pass
    print(f"最佳可读比例={best_ratio:.2f}")

    print(f"\n{'='*60}")
    print("策略 5: XOR 简单密钥 + Blowfish (先 XOR 再 Blowfish)")
    print(f"{'='*60}")
    best_ratio = 0.0
    for name, key in all_keys.items():
        try:
            dec_xor = bytes(b ^ key[i % len(key)] for i, b in enumerate(toc_xored[:1024]))
            dec_bf = decrypt_data(dec_xor, key)
            ratio = printable_ratio(dec_bf[:200])
            if ratio > best_ratio:
                best_ratio = ratio
            if ratio > 0.5:
                print(f"  XOR({name}) -> Blowfish({name}): 可读比例={ratio:.2f} <-- 可能!")
                print(f"    前200字节: {dec_bf[:200]}")
        except Exception:
            pass
    print(f"最佳可读比例={best_ratio:.2f}")


if __name__ == "__main__":
    main()
