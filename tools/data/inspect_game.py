#!/usr/bin/env python3
"""inspect_game.py — 只读扫描游戏目录，生成 PAZ 目录、文件类型/大小/哈希清单。

只读：不修改 Steam 原目录，不执行任何二进制。
输出：manifest.json（每条：path, size, sha256, mime, is_paz）
"""

import hashlib
import json
import sys
from pathlib import Path

CHUNK = 1 << 20  # 1 MiB


def sha256_of(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(CHUNK), b""):
            h.update(block)
    return h.hexdigest()


def mime_of(path: Path) -> str:
    suf = path.suffix.lower()
    table = {
        ".paz": "application/x-musica-paz",
        ".exe": "application/x-dos-executable",
        ".dll": "application/x-dos-executable",
        ".png": "image/png",
        ".ogg": "audio/ogg",
        ".wav": "audio/wav",
        ".mp3": "audio/mpeg",
        ".mov": "video/quicktime",
        ".txt": "text/plain",
        ".json": "application/json",
        ".scr": "application/octet-stream",
        ".anl": "application/octet-stream",
        ".sqz": "application/octet-stream",
        ".ani": "application/octet-stream",
    }
    return table.get(suf, "application/octet-stream")


def scan(root: Path) -> list[dict]:
    entries = []
    for p in sorted(root.rglob("*")):
        if p.is_file():
            rel = p.relative_to(root).as_posix()
            entries.append({
                "path": rel,
                "size": p.stat().st_size,
                "sha256": sha256_of(p),
                "mime": mime_of(p),
                "is_paz": p.name.lower().endswith(".paz"),
            })
    return entries


def main() -> None:
    if len(sys.argv) != 3:
        print("用法: python inspect_game.py <游戏目录> <输出manifest.json>")
        sys.exit(2)
    root = Path(sys.argv[1])
    out = Path(sys.argv[2])
    if not root.is_dir():
        print(f"错误：{root} 不是目录")
        sys.exit(2)
    entries = scan(root)
    manifest = {"root": str(root), "count": len(entries), "files": entries}
    out.write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8")
    paz = [e for e in entries if e["is_paz"]]
    print(f"扫描完成：{len(entries)} 个文件，其中 {len(paz)} 个 PAZ")
    for e in paz:
        print(f"  PAZ: {e['path']} ({e['size']:,} 字节)")


if __name__ == "__main__":
    main()