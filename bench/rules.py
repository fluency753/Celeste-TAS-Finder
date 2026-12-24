"""圈外动没动。

一份稿子放完的记录里有：按键（从起点那一帧开始，["12,R", …]）、房间（[开始换房是第几帧, 房间名, 进房是第几帧]，起点那间排第 0）。
"""

import difflib


def frames(z):
    out = []
    for s in z['按键']:
        n, _, k = s.partition(',')
        out += [k] * int(n)
    return out


def span(z, names):
    """可以动的那几间，在这份稿子里是第几间到第几间。"""
    rooms = [x[1] for x in z['房间']]
    if names[0] not in rooms:
        return None
    i = j = rooms.index(names[0])
    while j + 1 < len(rooms) and rooms[j + 1] in names:
        j += 1
    return i, j


def moved(a, b):
    """两串逐帧按键，b 比 a 多等了几帧、动了几帧别的。只多出不按键的帧，或者把旁边那一行拉长，都算多等。"""

    def runs(keys):
        out = []
        for k in keys:
            if out and out[-1][1] == k:
                out[-1][0] += 1
            else:
                out.append([1, k])
        return [tuple(x) for x in out]

    def flat(r):
        return [k for n, k in r for _ in range(n)]

    ra, rb = runs(a), runs(b)
    wait = other = 0
    for op, i1, i2, j1, j2 in difflib.SequenceMatcher(None, ra, rb, autojunk=False).get_opcodes():
        if op == 'equal':
            continue
        x, y = flat(ra[i1:i2]), flat(rb[j1:j2])
        i, extra, only_waits = 0, 0, True
        for n, k in enumerate(y):
            if i < len(x) and k == x[i]:
                i += 1
                continue
            extra += 1
            only_waits &= k == '' or (n > 0 and y[n - 1] == k) or (i < len(x) and x[i] == k)
        if only_waits and i == len(x):
            wait += extra
        else:
            other += max(len(x), len(y))
    return wait, other


def outside(old, new, names):
    """前面必须照抄，后面只许补等。范围从开始换进第一间那一帧算起，到开始换出最后一间为止。"""
    a, b = span(old, names), span(new, names)
    if not b:
        return {'前面': '没走到 ' + names[0]}
    fo, fn = frames(old), frames(new)
    out = {'前面改了几帧': sum(moved(fo[: old['房间'][a[0]][0]], fn[: new['房间'][b[0]][0]]))}
    if a[1] + 1 < len(old['房间']) and b[1] + 1 < len(new['房间']):
        left, right = old['房间'][a[1] + 1], new['房间'][b[1] + 1]
        if left[1] != right[1]:
            out['出去进的是'] = right[1]
        out['后面多了几帧'], out['后面少了或换了几帧'] = moved(fo[left[0] :], fn[right[0] :])
    return out


def broken(result):
    """哪几条不合规矩。"""
    return [k for k in ('前面', '前面改了几帧', '出去进的是', '后面少了或换了几帧') if result.get(k)]
