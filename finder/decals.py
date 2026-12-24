"""有几种贴花自带实心块：屋檐、桥柱、坏电梯、木桥。模拟器导出的地图里没写它们，这里从游戏的地图文件里读出来补上，不然轻量模型会让人穿过去。"""

import glob
import os
import re
import struct


def read_bin(path):
    """读游戏的地图文件，返回根节点。每个节点是 dict(n=名字, a=属性, c=子节点)。"""
    with open(path, 'rb') as f:
        data = f.read()
    pos = 0

    def u8():
        nonlocal pos
        pos += 1
        return data[pos - 1]

    def unpack(fmt, size):
        nonlocal pos
        pos += size
        return struct.unpack_from(fmt, data, pos - size)[0]

    def text():
        nonlocal pos
        n = shift = 0
        while True:
            c = u8()
            n |= (c & 127) << shift
            shift += 7
            if c < 128:
                break
        pos += n
        return data[pos - n : pos].decode('utf-8')

    def runs():
        nonlocal pos
        n = unpack('<h', 2)
        q = data[pos : pos + n]
        pos += n
        return ''.join(chr(q[i + 1]) * q[i] for i in range(0, n, 2))

    if text() != 'CELESTE MAP':
        raise ValueError(f'{path} 不是地图文件')
    text()
    names = [text() for _ in range(unpack('<h', 2))]
    kinds = {
        0: lambda: u8() != 0,
        1: u8,
        2: lambda: unpack('<h', 2),
        3: lambda: unpack('<i', 4),
        4: lambda: unpack('<f', 4),
        5: lambda: names[unpack('<h', 2)],
        6: text,
        7: runs,
    }

    def node():
        name = names[unpack('<h', 2)]
        attrs = {}
        for _ in range(u8()):
            key = names[unpack('<h', 2)]
            attrs[key] = kinds[u8()]()
        return dict(n=name, a=attrs, c=[node() for _ in range(unpack('<h', 2))])

    return node()


def solids(decal):
    """一张贴花带的实心块：[(x, y, 宽, 高, 贴花名)]，坐标相对房间。"""
    a = decal['a']
    texture = a.get('texture', '')
    name = re.sub(r'\d+$', '', os.path.splitext(texture)[0].replace('\\', '/')).lower()
    if re.fullmatch(r'3-resort/roofcenter(_[bcd])?', name):
        boxes = [(-8, -4, 16, 8)]
    elif re.fullmatch(r'3-resort/roofedge(_[bcd])?', name):
        boxes = [(0 if a.get('scaleX', 1) < 0 else -8, -4, 8, 8)]
    elif name == '3-resort/bridgecolumntop':
        boxes = [(-8, -8, 16, 8), (-5, 0, 10, 8)]
    elif name == '3-resort/bridgecolumn':
        boxes = [(-5, -8, 10, 16)]
    elif name == '3-resort/brokenelevator':
        boxes = [(-16, -20, 32, 48)]
    elif name == '4-cliffside/bridge_a':
        boxes = [(-24, 0, 48, 8)]
    else:
        boxes = []
    return [(a.get('x', 0) + x, a.get('y', 0) + y, w, h, name) for x, y, w, h in boxes]


def bin_path(maps, sid, side):
    """Celeste/7-Summit 的 A、B、C 面分别是 7-Summit、7H-Summit、7X-Summit。"""
    name = re.sub(r'^(\d+)', r'\1' + {'A': '', 'B': 'H', 'C': 'X'}[side], sid.split('/')[-1]) + '.bin'
    found = glob.glob(os.path.join(maps, '**', name), recursive=True)
    if not found:
        raise OSError(f'{maps} 里没有 {name}')
    return found[0]


def add(level_map, path):
    """给模拟器导出的地图补上贴花的实心块。"""
    root = read_bin(path)
    extra = {}
    for level in next((c['c'] for c in root['c'] if c['n'] == 'levels'), []):
        name = level['a']['name'].removeprefix('lvl_')
        for group in level['c']:
            if group['n'] in ('fgdecals', 'bgdecals'):
                for decal in group['c']:
                    for x, y, w, h, kind in solids(decal):
                        extra.setdefault(name, []).append(
                            dict(
                                type='invisibleBarrier',
                                x=level['a']['x'] + x,
                                y=level['a']['y'] + y,
                                width=w,
                                height=h,
                                decal=kind,
                            )
                        )
    for room in level_map['rooms']:
        room['entities'] = room['entities'] + extra.get(room['name'], [])
    return level_map
