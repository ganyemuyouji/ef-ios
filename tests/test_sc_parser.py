#!/usr/bin/env python3
"""test_sc_parser.py — 参考解析器对真实 scr.paz 资产的回归测试。

用法: python tests/test_sc_parser.py [import/scr]
通过标准: 全部 .sc 零解析错误、零未知指令、零未定义标签引用。
（已知豁免：无——.pwanel 已按宽容策略收录词表）
"""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools" / "sc"))
import sc_parser as P  # noqa: E402


def main() -> None:
    src = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("import/scr")
    files = sorted(src.glob("*.sc"))
    assert files, f"未找到 .sc：{src}"

    total_lines = 0
    problems: list[str] = []
    for p in files:
        sc = P.parse_file(p)
        total_lines += len(sc.lines)
        problems += sc.errors + P.check_flow(sc)

    print(f"{len(files)} 个脚本, {total_lines} 行, {len(problems)} 个问题")
    for q in problems[:20]:
        print(" ", q)
    sys.exit(1 if problems else 0)


if __name__ == "__main__":
    main()
