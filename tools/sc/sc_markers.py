#!/usr/bin/env python3
"""sc_markers.py — 统计所有 .sc 脚本中 .message 行内的内联标记（~ # &），按标记分组输出原文，便于推断语义。

用法:
  python tools/sc/sc_markers.py import/scr [marker]
  marker: ~ / # / & （不传则三者都统计）
"""

import sys
import re
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sc_parser as P


def main():
    scr_dir = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("import/scr")
    want = sys.argv[2] if len(sys.argv) > 2 else None
    # 支持半角 ~ 和全角 ～
    pat = re.compile(r"[~～#&]") if want is None else re.compile(re.escape(want))

    total_msg = 0
    marked = 0
    groups = {}  # marker -> list of (script, lineno, raw)

    for sc_path in sorted(scr_dir.glob("*.sc")):
        sc = P.parse_file(sc_path)
        for ln in sc.lines:
            if ln.directive != "message":
                continue
            total_msg += 1
            for m in pat.finditer(ln.args):
                ch = m.group(0)
                if want and ch != want:
                    continue
                groups.setdefault(ch, []).append((sc_path.name, ln.no, ln.args))
                marked += 1
                break  # 每行只记一次，避免重复

    print(f".message 总行数: {total_msg}, 含标记行数: {marked}")
    for ch in sorted(groups):
        print(f"\n========== 标记 '{ch}' 共 {len(groups[ch])} 行 ==========")
        for name, no, args in groups[ch][:60]:
            print(f"  {name}:{no}  {args[:120]}")
        if len(groups[ch]) > 60:
            print(f"  ... 仍余 {len(groups[ch]) - 60} 行")


if __name__ == "__main__":
    main()
