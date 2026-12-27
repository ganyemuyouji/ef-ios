#!/usr/bin/env python3
"""prepare_game_data.py — 用 fuckpaz.exe（序号 6）把游戏 .paz 解包为明文资产。

实证结论（2026-12-26，见 progress.md）：本机简体中文版全部 .paz 统一使用
ef - the latter tale (en steam) 密钥，即 fuckpaz 游戏序号 6。
fuckpaz 只读输入文件、把解出内容写入当前工作目录，因此无需复制原始 .paz。

用法:
  python prepare_game_data.py <游戏目录> <导入目标目录> [--only scr,se]

输出结构: <导入目标>/<bg|bgm|mov|scr|se|st|sys|voice>/...；每个成功解包的
目录写入 .done 标记，重跑自动跳过（断点续跑）。汇总写入 import_manifest.json。
"""

import argparse
import json
import subprocess
import sys
from pathlib import Path

GAME_INDEX = "6"  # ef - the latter tale (en steam)；中文版实测全部匹配
ARCHIVES = ["scr", "se", "sys", "st", "bgm", "voice", "mov", "bg"]
DEFAULT_TOOL = Path(__file__).resolve().parent.parent / "bin" / "fuckpaz.exe"


def transcode_scr_utf8(out_dir: Path) -> int:
    """scr 档案的 .sc 为 GBK 文本，iOS 端只吃 UTF-8：原位转码，返回文件数。"""
    n = 0
    for p in out_dir.rglob("*.sc"):
        raw = p.read_bytes()
        try:
            raw.decode("utf-8")
        except UnicodeDecodeError:
            p.write_bytes(raw.decode("gbk", errors="replace")
                          .encode("utf-8", errors="replace"))
        n += 1
    return n


def unpack_one(tool: Path, paz: Path, out_dir: Path) -> tuple[int, str]:
    out_dir.mkdir(parents=True, exist_ok=True)
    proc = subprocess.run(
        [str(tool), str(paz), GAME_INDEX],
        cwd=out_dir, capture_output=True, text=True,
        errors="replace", timeout=3600,
    )
    n = sum(1 for p in out_dir.rglob("*") if p.is_file())
    msg = (proc.stdout + proc.stderr).strip().splitlines()[:2]
    return n, " | ".join(msg)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("game_dir")
    ap.add_argument("dest_dir")
    ap.add_argument("--tool", type=Path, default=DEFAULT_TOOL)
    ap.add_argument("--only", default="",
                    help="逗号分隔，仅处理这些档案（默认全部）")
    args = ap.parse_args()

    src, dst = Path(args.game_dir), Path(args.dest_dir)
    tool = args.tool.resolve()
    if not tool.is_file():
        print(f"错误：找不到 fuckpaz：{tool}")
        sys.exit(2)
    if not src.is_dir():
        print(f"错误：{src} 不是目录")
        sys.exit(2)

    wanted = args.only.split(",") if args.only else ARCHIVES
    dst.mkdir(parents=True, exist_ok=True)
    manifest_path = dst / "import_manifest.json"
    manifest = {"tool": str(tool), "game_index": GAME_INDEX,
                "source": str(src), "archives": {}}
    failed = []

    for name in ARCHIVES:
        if name not in wanted:
            continue
        paz = src / f"{name}.paz"
        out_dir = dst / name
        if not paz.is_file():
            print(f"[跳过] 缺少 {paz}")
            failed.append(f"{name}:missing")
            continue
        if (out_dir / ".done").is_file():
            print(f"[跳过] {name} 已解包（.done 存在）")
            continue
        print(f"[解包] {name}.paz -> {out_dir} ...", flush=True)
        n, msg = unpack_one(tool, paz, out_dir)
        if n == 0:
            print(f"[失败] {name}: 0 个文件 {msg}")
            failed.append(f"{name}:{msg}")
            continue
        (out_dir / ".done").write_text(f"{n}\n", encoding="utf-8")
        if name == "scr":
            print(f"[转码] scr: {transcode_scr_utf8(out_dir)} 个 .sc → UTF-8")
        manifest["archives"][name] = {"files": n, "out": str(out_dir)}
        manifest_path.write_text(
            json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8")
        print(f"[完成] {name}: {n} 个文件")

    if failed:
        print("失败项：", "; ".join(failed))
        sys.exit(1)
    print(f"全部完成，清单：{manifest_path}")


if __name__ == "__main__":
    main()
