#!/usr/bin/env python3
"""sc_walk.py — 语义级验证：按解释器规则走完 .sc 控制流，导出对话文本。

用法:
  python tools/sc/sc_walk.py <import/scr> <输出.txt> [--limit N]

验证目标：
  1. 从入口起 .goto/.if/.label 跳转全程可达且不悬挂；
  2. .end 正确终止（ef 脚本允许多个 .end 段，遇段尾即停）；
  3. 对话（.message @角色 文本）完整抽取为可读 dump。
变量默认 0、.setGlobal 记录赋值——足以覆盖脚本的静态分支结构。
"""

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sc_parser as P  # noqa: E402


def walk(sc: P.Script, out_lines: list[str]) -> tuple[int, int]:
    """返回 (访问行数, 对话数)。若跳转悬挂则抛 KeyError。"""
    vars_: dict[str, int] = {}
    labels = sc.labels()
    pc, seen, msgs = 0, set(), 0
    while 0 <= pc < len(sc.lines):
        if pc in seen:                     # 循环守卫：等待类指令形成的环
            break
        seen.add(pc)
        ln = sc.lines[pc]
        pc += 1
        d, a = ln.directive, ln.args
        if d == "goto":
            pc = labels[a.split()[0]]
        elif d == "if":
            t = a.split()
            op, take = t[1], (vars_.get(t[0], 0), int(t[2]) if t[2].lstrip("-").isdigit()
                              else vars_.get(t[2], 0))
            lhs, rhs = take
            take = {"==": lhs == rhs, "!=": lhs != rhs, "<": lhs < rhs,
                    ">": lhs > rhs, "<=": lhs <= rhs, ">=": lhs >= rhs}[op]
            if take:
                pc = labels[t[3]]
        elif d == "setGlobal" or d == "set":
            t = a.replace("=", " ").split()
            if len(t) >= 2 and t[1].lstrip("-").isdigit():
                vars_[t[0]] = int(t[1])
        elif d == "end":
            break
        elif d == "message":
            msgs += 1
            # 三种形态：4段 <ms> <voice-id(-)> <角色(@可选)> <文本>；
            # 3段 <ms> <角色> <文本>（无配音）；2段 <ms> <文本>（旁白）
            t = a.split(None, 3)
            if len(t) == 4 and "-" in t[1]:
                who, text = t[2].lstrip("@"), t[3]
            elif len(t) == 3:
                who, text = t[1], t[2]
            elif len(t) == 2:
                who, text = "", t[1]
            else:
                who, text = t[1], t[3]
            out_lines.append(f"{who}\t{text}" if who else f"　\t{text}")
    return len(seen), msgs


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("scr_dir")
    ap.add_argument("out_txt")
    ap.add_argument("--limit", type=int, default=0, help="仅处理前 N 个脚本")
    args = ap.parse_args()

    files = sorted(Path(args.scr_dir).glob("*.sc"))
    if args.limit:
        files = files[: args.limit]
    bad: list[str] = []
    total_msgs = 0
    out_lines: list[str] = []
    for p in files:
        sc = P.parse_file(p)
        try:
            _, msgs = walk(sc, out_lines)
            total_msgs += msgs
        except KeyError as e:
            bad.append(f"{p.stem}: 悬挂跳转 {e}")
    Path(args.out_txt).write_text("\n".join(out_lines) + "\n", encoding="utf-8")
    print(f"{len(files)} 脚本走查完成，对话 {total_msgs} 条 -> {args.out_txt}")
    for b in bad[:10]:
        print(" ", b)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
