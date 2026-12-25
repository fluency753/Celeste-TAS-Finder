"""把 .tas 变成模拟器的按键。

flatten(文件)：把 Read、Repeat 都摊开成一份，返回一行一行的文字。
convert(文件, 起始行, 摇杆模式)：从某一行起换算成按键表，例如 ["12,R", "1,R,J,C"]。逐帧的换算规则在 tas.py。
"""

import os
import re
import tempfile

import tas

KEEP = re.compile(r'^(StunPause|EndStunPause|StunPauseMode|SkipInput|SkipAutoInput|SaveAndQuitReenter)\b', re.I)
ANALOG = re.compile(r'^Analog(?:ue)?Mode\b[\s,]*(\w*)', re.I)
TIME = re.compile(r'^(ChapterTime|FileTime)\s*:\s*([0-9:.]+)\s*\((\d+)\)\s*$', re.I)
FRAME = re.compile(r'^\d+\s*(,.*)?$')
MENU = re.compile(r'^\s*1\s*,\s*J\s*,\s*F\s*,\s*180\s*$', re.I)  # 摇杆朝下加跳：在菜单里往下选


def read_lines(path):
    with open(path, encoding='utf-8-sig', errors='replace') as f:
        return f.read().replace('\r\n', '\n').replace('\r', '\n').split('\n')


def command(text):
    """命令名和参数。第一个分隔符是逗号就按逗号分，否则按空白分，和 CelesteTAS 相同。"""
    s = text.strip()
    m = re.search(r'(\s*,\s*)|(\s+)', s)
    if not m:
        return s, []
    name, rest = s[: m.start()], s[m.end() :]
    return name, ([a.strip() for a in rest.split(',')] if ',' in m.group(0) else rest.split())


def find_label(lines, arg):
    arg = arg.strip()
    if re.fullmatch(r'-?\d+', arg):
        return int(arg)
    pat = re.compile(r'^#\s*' + re.escape(arg) + r'$')
    return next((n for n, line in enumerate(lines, 1) if pat.match(line.strip())), None)


def read_target(folder, name):
    """Read 引用的是哪个文件：先找同名的，再找名字以它开头的。"""
    names = sorted(n for n in os.listdir(folder) if n.lower().endswith('.tas'))
    want = (name if name.lower().endswith('.tas') else name + '.tas').lower()
    for n in names:
        if n.lower() == want:
            return os.path.join(folder, n)
    for n in names:
        if n.lower().startswith(name.lower()):
            return os.path.join(folder, n)
    return None


def flatten(path, start=1, end=None, stack=()):
    """摊开以后别的行原样保留；换算不认的命令写成 "#! 原文" 注释，占一行。"""
    lines = read_lines(path)
    end = len(lines) if end is None else min(end, len(lines))
    out, i = [], start
    while i <= end:
        raw = lines[i - 1].rstrip()
        s = raw.strip()
        i += 1
        if not s or s.startswith('#') or any(p.match(s) for p in (FRAME, KEEP, ANALOG, TIME)):
            out.append(raw)
            continue
        name, args = command(s)
        if name.lower() == 'read' and args:
            target = read_target(os.path.dirname(os.path.abspath(path)), args[0])
            if target is None:
                raise ValueError(f'{path} 第 {i - 1} 行：找不到 Read 引用的文件 {args[0]}')
            tl = read_lines(target)
            a = find_label(tl, args[1]) if len(args) > 1 and args[1] else 1
            b = find_label(tl, args[2]) if len(args) > 2 and args[2] else len(tl)
            if a is None or b is None:
                raise ValueError(f'{path} 第 {i - 1} 行：找不到标签 {s}')
            key = (target, a, b)
            if key in stack:
                raise ValueError(f'{path} 第 {i - 1} 行：Read 绕回了自己')
            out.append(f'#>> {s}   （取自 {os.path.basename(target)} 第 {a}～{b} 行）')
            out += flatten(target, a, b, stack + (key,))
            out.append('#<< Read 结束')
        elif name.lower() == 'repeat':
            depth, close = 0, None
            for j in range(i, end + 1):
                t = lines[j - 1].strip()
                if not t or t.startswith('#') or FRAME.match(t):
                    continue
                other = command(t)[0].lower()
                if other == 'repeat':
                    depth += 1
                elif other == 'endrepeat':
                    if depth == 0:
                        close = j
                        break
                    depth -= 1
            if close is None or not args or not args[0].isdigit():
                raise ValueError(f'{path} 第 {i - 1} 行：Repeat 不完整')
            body = flatten(path, i, close - 1, stack)
            out.append(f'#>> Repeat,{args[0]} 展开')
            for k in range(1, int(args[0]) + 1):
                out.append(f'#   第 {k}/{args[0]} 遍')
                out += body
            out.append('#<< Repeat 结束')
            i = close + 1
        else:
            out.append('#! ' + s)
    return out


def _menu_fix(lines, start):
    """保存退出之前用“摇杆朝下加跳”选菜单的那一帧，模拟器认不出来，拆成两帧。起始行以前的不动，行号不变。"""
    out = lines[: start - 1]
    for n in range(start - 1, len(lines)):
        if MENU.match(lines[n]):
            after = next((x.strip() for x in lines[n + 1 :] if x.strip() and not x.strip().startswith('#')), '')
            if after.lower().startswith('saveandquitreenter'):
                out += ['   1,F,180', '   1,D,J']
                continue
        out.append(lines[n])
    return out


def _mode_at(lines, start, end, mode):
    """第 start 行时摇杆模式是 mode，走到第 end 行时是什么"""
    for s in lines[start - 1 : end - 1]:
        m = ANALOG.match(s.strip())
        if m and m[1]:
            mode = m[1].capitalize()
    return mode


def convert(path, start_line, analog='Ignore'):
    """从摊开以后的第 start_line 行换算到底，analog 是那一行时的摇杆模式。遇到保存退出重进，就接着换算后面的，各段连成一份。"""
    parts, offset = [], 0
    with tempfile.TemporaryDirectory() as d:
        flat = os.path.join(d, os.path.basename(path))
        lines = _menu_fix(flatten(path), start_line)
        with open(flat, 'w', encoding='utf-8') as f:
            f.write('\n'.join(lines) + '\n')
        for _ in range(20):
            plan = tas.window(tas.load(flat, start_line, None, analog), offset, 1000000, 'celeste_ai')
            parts += plan['inputs']
            source = plan['input_source']
            after = source.get('following_location')
            if not source.get('save_quit_reenter') or not after:
                break
            analog = _mode_at(lines, start_line, after[0], analog)
            start_line, offset = after
    return parts
