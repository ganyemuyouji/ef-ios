#!/usr/bin/env python3
"""sc_parser.py — ef (minori) .sc 文本指令脚本的参考解析器。

行语法（GBK 编码，CRLF）：
  [label]                    行首标签，供 .goto/.if 跳转
  [label].directive args     标签与指令同行
  .directive args            引擎指令（.  开头）
  空行 / 纯注释               忽略

指令词表共 34 种（见 progress.md）。核心控制流：.if <var> <op> <val> <label>、
.goto <label>、.label <label>、.end。对话：.message <ms> <voice-id> <@角色名> <文本…>。
"""

from __future__ import annotations

from dataclasses import dataclass, field
from pathlib import Path

KNOWN_DIRECTIVES = {
    "message", "stage", "transition", "panel", "playBGM", "playSE", "playSE2",
    "playVoice", "wait", "screen", "overlay", "effect", "chain", "endScroll",
    "label", "if", "end", "goto", "setGlobal", "set", "pragma", "movie",
    "shakeScreen", "hscroll", "vscroll", "rotateFG", "cutin", "HSVfilter",
    "scroll", "select", "deleteVar",
    "pwanel",  # 游戏脚本自带拼写错误（406_01:115，应为 panel）；引擎宽容跳过，照录
}


@dataclass
class Line:
    no: int                      # 1-based 行号
    labels: list[str] = field(default_factory=list)
    directive: str | None = None
    args: str = ""
    raw: str = ""


@dataclass
class Script:
    name: str
    lines: list[Line] = field(default_factory=list)
    errors: list[str] = field(default_factory=list)

    def labels(self) -> dict[str, int]:
        out = {lb: i for i, ln in enumerate(self.lines) for lb in ln.labels}
        for i, ln in enumerate(self.lines):   # .label X 也是定义点
            if ln.directive == "label" and ln.args.split():
                out.setdefault(ln.args.split()[0], i)
        return out


def parse_line(no: int, raw: str) -> Line:
    ln = Line(no=no, raw=raw)
    s = raw.strip()
    while s.startswith("["):              # 支持理论上连续多个标签
        end = s.find("]")
        if end < 0:
            break
        ln.labels.append(s[1:end])
        s = s[end + 1:]
    if s.startswith("#"):                 # 预处理：#include <file.sc>
        t = s[1:].split(None, 1)
        ln.directive = "#" + t[0] if t else "#"
        ln.args = t[1] if len(t) > 1 else ""
    elif s.startswith("."):
        parts = s[1:].split(None, 1)
        ln.directive = parts[0]
        ln.args = parts[1] if len(parts) > 1 else ""
    elif s:
        ln.directive = None
        ln.args = s                       # 无法识别的裸文本 → 上层记错
    return ln


def decode_text(data: bytes) -> str:
    """UTF-8 优先（解包管线已转码），失败回退 GBK（原始 .sc）。"""
    try:
        return data.decode("utf-8")
    except UnicodeDecodeError:
        return data.decode("gbk", errors="replace")


def parse_bytes(data: bytes, name: str = "") -> Script:
    sc = Script(name=name)
    for no, raw in enumerate(decode_text(data).splitlines(), 1):
        if not raw.strip():
            continue
        ln = parse_line(no, raw)
        if ln.directive is None and not ln.labels:
            sc.errors.append(f"{name}:{no} 裸文本行: {raw[:60]}")
        elif (ln.directive is not None
              and not ln.directive.startswith("#")
              and ln.directive not in KNOWN_DIRECTIVES):
            sc.errors.append(f"{name}:{no} 未知指令 .{ln.directive}")
        sc.lines.append(ln)
    return sc


def parse_file(path: Path) -> Script:
    return parse_bytes(path.read_bytes(), path.stem)


def check_flow(sc: Script) -> list[str]:
    """校验 .goto/.if 引用的标签都已定义；返回问题列表。"""
    defined = sc.labels()
    refs: list[tuple[str, int]] = []
    for ln in sc.lines:
        if ln.directive == "goto" and ln.args.split():
            refs.append((ln.args.split()[0], ln.no))
        elif ln.directive == "if":
            t = ln.args.split()
            if len(t) >= 4:
                refs.append((t[3], ln.no))
            else:
                sc.errors.append(f"{sc.name}:{ln.no} .if 参数不足: {ln.args}")
    return [f"{sc.name}:{no} 未定义标签 '{lb}'" for lb, no in refs
            if lb not in defined]
