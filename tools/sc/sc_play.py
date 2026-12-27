#!/usr/bin/env python3
"""sc_play.py — ef .sc 脚本交互式试玩器（Windows/macOS/Linux 均可运行，无需编译器）。

用法:
  python tools/sc/sc_play.py import/scr/300_01.sc

操作:
  回车：推进对话（.message 暂停后继续）
  数字：选择对应选项（遇 .select 时）
  q: 退出
"""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sc_parser as P


def parse_message(args: str):
    """返回 (speaker, content)。
    三种形态：4段 <ms> <voice-id(-)> <@角色> <文本>；
              3段 <ms> <角色> <文本>；
              2段 <ms> <文本>（旁白）。"""
    t = args.split(None, 3)
    if len(t) == 4 and "-" in t[1]:
        return t[2].lstrip("@"), t[3]
    if len(t) == 3:
        return t[1], t[2]
    if len(t) == 2:
        return "", t[1]
    return "", args


def parse_select(args: str):
    """返回 [(text, label), ...]。输入形如 "吻她:label1 放弃:label2"。"""
    choices = []
    for token in args.split():
        if ":" in token:
            text, label = token.split(":", 1)
            choices.append((text, label))
        else:
            choices.append((token, ""))
    return choices


def main():
    if len(sys.argv) < 2:
        print("用法: python sc_play.py <file.sc>")
        return 1
    path = Path(sys.argv[1])
    sc = P.parse_file(path)
    labels = sc.labels()
    vars_ = {}
    pc = 0
    line_shown = False          # .message 翻转：首次显示+暂停，重试放行
    total = len(sc.lines)

    print(f"=== 试玩 {path.name}（共 {total} 行）===")
    print("操作：回车=推进，数字=选择选项，q=退出\n")

    while 0 <= pc < total:
        ln = sc.lines[pc]
        d, a = ln.directive, ln.args

        if d == "message":
            if not line_shown:
                speaker, content = parse_message(a)
                prefix = f"[{speaker}] " if speaker else ""
                print(f"{prefix}{content}")
                line_shown = True
                cmd = input("> ").strip()
                if cmd == "q":
                    print("已退出。")
                    return 0
                # 回车：下次 advance 放行本行
            else:
                line_shown = False
                pc += 1
        elif d == "select":
            choices = parse_select(a)
            for i, (text, label) in enumerate(choices):
                print(f"  {i}. {text}  -> {label or '(无标签)'}")
            cmd = input("> ").strip()
            if cmd == "q":
                print("已退出。")
                return 0
            try:
                idx = int(cmd)
                if 0 <= idx < len(choices):
                    _, label = choices[idx]
                    if label:
                        pc = labels[label]
                        continue
                    print("选项无跳转标签，继续下一行。")
                else:
                    print("索引越界，继续下一行。")
            except ValueError:
                print("请输入数字，继续下一行。")
            pc += 1
        elif d == "goto":
            pc = labels[a.split()[0]]
        elif d == "if":
            t = a.split()
            var, op, val, target = t[0], t[1], t[2], t[3]
            lhs = vars_.get(var, 0)
            try:
                rhs = int(val)
            except ValueError:
                rhs = vars_.get(val, 0)
            cmp_ = {"==": lhs == rhs, "!=": lhs != rhs, "<": lhs < rhs,
                    ">": lhs > rhs, "<=": lhs <= rhs, ">=": lhs >= rhs}[op]
            pc = labels[target] if cmp_ else pc + 1
        elif d in ("setGlobal", "set"):
            t = a.replace("=", " ").split()
            if len(t) >= 2 and t[1].lstrip("-").isdigit():
                vars_[t[0]] = int(t[1])
            pc += 1
        elif d == "end":
            break
        elif d in ("label", "pragma"):
            pc += 1
        else:
            if d:
                print(f"(跳过指令 .{d} {a[:40]})")
            pc += 1

    print("=== 剧本结束 ===")
    return 0


if __name__ == "__main__":
    sys.exit(main())
