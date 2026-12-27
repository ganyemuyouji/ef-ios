#!/usr/bin/env python3
"""tests/test_inspect_game.py — inspect_game.py 的单元测试（临时目录，不依赖游戏目录）。"""

import hashlib
import json
import os
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "tools" / "data"))
import inspect_game  # noqa: E402


def write_file(root: Path, rel: str, content: bytes) -> str:
    p = root / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_bytes(content)
    return rel


def test_scan_basic():
    with tempfile.TemporaryDirectory() as td:
        root = Path(td)
        write_file(root, "scr.paz", b"ef_latter_en_AA\0" + b"\x00\x01\x02\x03")
        write_file(root, "bgm.paz", b"\x00\xff" * 10)
        write_file(root, "readme.txt", b"hello ef")

        # 调用 scan 并检查条目
        entries = inspect_game.scan(root)
        names = {e["path"] for e in entries}
        assert names == {"scr.paz", "bgm.paz", "readme.txt"}, names

        scr = [e for e in entries if e["path"] == "scr.paz"][0]
        assert scr["is_paz"] is True
        assert scr["size"] == 20
        assert scr["sha256"] == hashlib.sha256(b"ef_latter_en_AA\0\x00\x01\x02\x03").hexdigest()

        bgm = [e for e in entries if e["path"] == "bgm.paz"][0]
        assert bgm["is_paz"] is True

        readme = [e for e in entries if e["path"] == "readme.txt"][0]
        assert readme["is_paz"] is False
        assert readme["mime"] == "text/plain"


def test_manifest_output():
    with tempfile.TemporaryDirectory() as td:
        root = Path(td)
        out = Path(td) / "manifest.json"
        write_file(root, "a.txt", b"a")
        write_file(root, "b.paz", b"ef_latter_en_AA\0")

        inspect_game.main__ = None  # avoid accidental main
        # 直接调用 scan + 写入，模拟 main
        entries = inspect_game.scan(root)
        manifest = {"root": str(root), "count": len(entries), "files": entries}
        out.write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8")

        data = json.loads(out.read_text(encoding="utf-8"))
        assert data["count"] == 2
        paz = [f for f in data["files"] if f["is_paz"]]
        assert len(paz) == 1
        assert paz[0]["path"] == "b.paz"


if __name__ == "__main__":
    test_scan_basic()
    test_manifest_output()
    print("所有测试通过")
