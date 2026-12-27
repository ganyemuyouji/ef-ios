#!/usr/bin/env python3
"""test_aes_strategies.py — 尝试 AES 算法破解 scr.paz"""

import zipfile
import struct
from pathlib import Path

try:
    from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
    from cryptography.hazmat.backends import default_backend
    HAS_CRYPTO = True
except ImportError:
    HAS_CRYPTO = False
    print("cryptography 库未安装，跳过 AES 测试")


def printable_ratio(buf):
    if not buf:
        return 0.0
    return sum(1 for b in buf if 32 <= b < 127 or b in (9, 10, 13)) / len(buf)


def main():
    if not HAS_CRYPTO:
        return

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
    print("策略: AES-256-ECB 解密 TOC")
    print(f"{'='*60}")
    best_ratio = 0.0
    for name, key in all_keys.items():
        try:
            cipher = Cipher(algorithms.AES(key), modes.ECB(), backend=default_backend())
            decryptor = cipher.decryptor()
            dec = decryptor.update(toc_xored[:1024]) + decryptor.finalize()
            ratio = printable_ratio(dec[:200])
            if ratio > best_ratio:
                best_ratio = ratio
            if ratio > 0.5:
                print(f"  {name}: 可读比例={ratio:.2f} <-- 可能!")
                print(f"    前200字节: {dec[:200]}")
        except Exception as e:
            pass
    print(f"最佳可读比例={best_ratio:.2f}")

    print(f"\n{'='*60}")
    print("策略: AES-256-CBC 解密 TOC (IV=0)")
    print(f"{'='*60}")
    best_ratio = 0.0
    for name, key in all_keys.items():
        try:
            cipher = Cipher(algorithms.AES(key), modes.CBC(b'\x00' * 16), backend=default_backend())
            decryptor = cipher.decryptor()
            dec = decryptor.update(toc_xored[:1024]) + decryptor.finalize()
            ratio = printable_ratio(dec[:200])
            if ratio > best_ratio:
                best_ratio = ratio
            if ratio > 0.5:
                print(f"  {name}: 可读比例={ratio:.2f} <-- 可能!")
                print(f"    前200字节: {dec[:200]}")
        except Exception:
            pass
    print(f"最佳可读比例={best_ratio:.2f}")

    print(f"\n{'='*60}")
    print("策略: AES-256-CTR 解密 TOC (nonce=0)")
    print(f"{'='*60}")
    best_ratio = 0.0
    for name, key in all_keys.items():
        try:
            cipher = Cipher(algorithms.AES(key), modes.CTR(b'\x00' * 16), backend=default_backend())
            decryptor = cipher.decryptor()
            dec = decryptor.update(toc_xored[:1024])
            ratio = printable_ratio(dec[:200])
            if ratio > best_ratio:
                best_ratio = ratio
            if ratio > 0.5:
                print(f"  {name}: 可读比例={ratio:.2f} <-- 可能!")
                print(f"    前200字节: {dec[:200]}")
        except Exception:
            pass
    print(f"最佳可读比例={best_ratio:.2f}")

    print(f"\n{'='*60}")
    print("策略: AES-256-ECB 解密原始 toc_encrypted (不先 XOR)")
    print(f"{'='*60}")
    best_ratio = 0.0
    for name, key in all_keys.items():
        try:
            cipher = Cipher(algorithms.AES(key), modes.ECB(), backend=default_backend())
            decryptor = cipher.decryptor()
            dec = decryptor.update(toc_encrypted[:1024]) + decryptor.finalize()
            ratio = printable_ratio(dec[:200])
            if ratio > best_ratio:
                best_ratio = ratio
            if ratio > 0.5:
                print(f"  {name}: 可读比例={ratio:.2f} <-- 可能!")
                print(f"    前200字节: {dec[:200]}")
        except Exception:
            pass
    print(f"最佳可读比例={best_ratio:.2f}")


if __name__ == "__main__":
    main()
