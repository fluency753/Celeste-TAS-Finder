"""拿在手里的东西（水母、西奥）、浮空块、星星块、闪电、冲刺开关、太空房：这些要从模拟器里录什么、怎么写进窗口。ext.py 只在几处各调一行。
fields 往各类要录的字段后面接几个；take 录完马上把接上去的取走、把行还原成原来那么长，别处的下标都不用动。"""

import math, re, json

_me = {}
from paths import DATA

GLF = [
    'Hold.Holder',
    'bubble',
    'destroyed',
    'movementCounter',
    'Speed',
    'Hold.cannotHoldTimer',
    'Hold.gravityTimer',
    'noGravityTimer',
    'highFrictionTimer',
    'prevLiftSpeed',
    'currentLiftSpeed',
    'lastLiftSpeed',
    'liftSpeedTimer',
    'platformSine.counter',
    'startPos',
]  # 水母
ANI = [
    'Sprite.CurrentAnimationID',
    'Sprite.CurrentAnimationFrame',
    'Sprite.animationTimer',
    'Sprite.Scale',
]  # 抱着东西时跑步、站着的动作图：决定东西举多高
_n = {}


def mapent(ch):
    """地图上每个实体的原位：(房间, 编号) → (x, y)"""
    if ch not in _me:
        _me[ch] = {
            (r['name'], e['id']): (float(e['x']), float(e['y']))
            for r in json.load(open(f'{DATA}/{ch}.map'))['rooms']
            for e in r.get('entities') or []
            if 'id' in e
        }
    return _me[ch]


def fields(ch, D):
    c = ch[0]
    A = {}
    if c in '59':
        A['Player'] = ANI + ['Inventory.Dashes'] * (c == '9')
    if c == '8':
        A['Player'] = ['Scene.InSpace', 'Scene.Camera.Top']
    if c == '5':
        A['Seeker'] = ['Speed']
    if c in '58':
        A['DashSwitch'] = ['pressed', 'speedY', 'movementCounter']
    if c == '9':
        A.update(
            Glider=GLF,
            Lightning=['Collidable', 'disappearing', 'Width', 'Height'],
            FloatySpaceBlock=[
                'Collidable',
                'movementCounter',
                'MasterOfGroup',
                'yLerp',
                'sinkTimer',
                'sineWave',
                'dashEase',
                'dashDirection',
            ],
        )
    if c == '8':
        A['StarJumpBlock'] = ['Collidable', 'movementCounter', 'sinks', 'yLerp', 'sinkTimer']
    _n.clear()
    for t, f in A.items():
        _n[t] = 3 + len(D.get(t, []))
        D[t] = D.get(t, []) + f
    return D


def runs(v, f0, z):
    """每帧一个值 → [起, 止, 值…]，只记变化"""
    L = []
    for q in v:
        i = q[0] - f0
        u = z(q)
        if u is None:
            continue
        if L and L[-1][1] == i - 1 and L[-1][2:] == u:
            L[-1] = (L[-1][0], i) + u
        else:
            L.append((i, i) + u)
    return L


def read(X, ch, t, k, v, f0):
    """一个实体的全部行：归这里管的读完返回 None，别的把接上去的字段去掉再还回去"""
    if t not in _n:
        return v
    n = _n[t]
    m = re.match(r'.*@(.*)#(\d+)$', k)
    b = m and mapent(ch).get((m[1], int(m[2])))
    mv = lambda z: z or (0, 0)
    if t == 'Player':
        for q in v:
            i = q[0] - f0
            z = q[n:]
            if ch[0] == '8':
                if z[0]:
                    X['spc'][i] = round(z[1])  # 太空房：镜头上沿
            elif len(z) > 4 and z[4] == 1:
                X['mdl'][i] = 1  # 第 9 章：冲刺上限已经变成 1
            if ch[0] != '8':
                X['ani'][i] = (
                    dict(runSlow_carry=1, idle_carry=2, jumpSlow_carry=3, fallSlow_carry=4).get(z[0], 5),
                    z[1] or 0,
                    z[2] or 0,
                    (z[3] or [1, 1])[1],
                )
    elif t == 'Seeker':
        X['skd'][k] = {q[0] - f0: ((q[n] or [0])[0] > 0) - ((q[n] or [0])[0] < 0) for q in v}  # 追踪怪往哪边冲
    elif t == 'FloatySpaceBlock':  # 浮空块自己算：每块记离原位多少，组长再记状态
        if b:
            X['fg'][k] = (
                *b,
                {
                    q[0]
                    - f0: (
                        *((*q[n + 3 : n + 7], *map(round, mv(q[n + 7]))) if q[n + 2] else [0] * 6),
                        round(q[1] - b[0]),
                        round(q[2] - b[1]),
                        *mv(q[n + 1]),
                    )
                    for q in v
                },
            )
            return
    elif t == 'StarJumpBlock':  # 星星块：会沉的那种也自己算
        if b and v and v[0][n + 2]:
            X['fg'][k] = (
                *b,
                {
                    q[0] - f0: (q[n + 3], q[n + 4], 0, 0, 0, 0, round(q[1] - b[0]), round(q[2] - b[1]), *mv(q[n + 1]))
                    for q in v
                },
            )
            return
    elif t == 'Glider':
        X['gl'][k] = {q[0] - f0: q[1:] for q in v}
        return
    elif t == 'Lightning':
        X['lt'][k] = (v[0][5], v[0][6], runs(v, f0, lambda q: (q[1] + 1, q[2] + 1) if q[3] and not q[4] else None))
        return  # 有效的那几段，框比画的四边各小 1 像素
    elif t == 'DashSwitch':
        if b:
            X['ds'][(k, *b)] = {q[0] - f0: (1 if q[3] else 0, q[2] + mv(q[5])[1] - b[1], q[4] or 0) for q in v}
        return
    return [q[:n] for q in v]


def take(ch, r):
    """录完马上调一次：接上去的字段全部取走，r 还原成没加过的样子；返回要并进 X 的那些"""
    X = {k: {} for k in ('ani', 'gl', 'spc', 'ds', 'fg', 'lt', 'skd', 'mdl')}
    f0 = r['frames'][0][0]
    o = {}
    for k, v in (r.get('tracked') or {}).items():
        v = read(X, ch, re.split('[@$~]', k.split('.')[-1])[0], k, v, f0)
        if v is not None:
            o[k] = v
    r['tracked'] = o
    return X


def glrow(X, i):
    """那一刻房里的水母，按进场先后：[状态, x, y, 余数, 速度, 四个计时, 上次台速, 台速三项, 正弦]"""
    o = []
    for v in X.get('gl', {}).values():
        if i not in v or v[i][4]:
            continue
        z = v[i]
        b = i
        while b - 1 in v:
            b -= 1
        p = lambda k: list(z[k] or [0, 0])
        ph = 2 if z[2] else 3 if z[3] else 1
        o.append(
            (
                b,
                [
                    ph,
                    z[0],
                    z[1],
                    *p(5),
                    *p(6),
                    *(float(z[k] or 0) for k in (7, 8, 9, 10)),
                    *(p(16) if ph == 3 else p(11)),
                    *p(12),
                    *p(13),
                    float(z[14] or 0),
                    float(z[15] or 0),
                    0,
                ],
            )
        )
    return [v for _, v in sorted(o, key=lambda q: q[0])]


def fgrow(x, y, v, i):
    if i:
        return [x, y, *v[i]]
    sw = v[0][2] - 0.0166667
    q = 4 * math.sin(sw)
    return (
        [x, y, 0, 0, sw, 0, 0, 0, 0, round(q), 0, q - round(q)] if v[0][2] else [x, y, *v[0]]
    )  # 章首：录下来的第 0 行是走完第一帧的，往回推一帧


def extra(X, idx, J, path, pr):
    """往窗口里加：al 是从进房起每个计时帧对应的人类帧下标，窗口起点是第 ho 行"""
    al = list(pr) + list(idx)
    a, e = idx[0], al[0]
    J['ho'] = len(pr)
    if J.get('maxd', 1) > 1 and X['mdl']:
        J['mdl'] = [X['mdl'].get(i, 0) for i in (e, a)]
    L = [k for k, v in X.get('sk', {}).items() if e in v or a in v]
    if L:
        open(path + 'kd', 'w').write(
            '\n'.join(' '.join(str(X['skd'].get(k, {}).get(i, 0)) for k in L) for i in al) + '\n'
        )
        J['skd'] = path + 'kd'
    O = [[] for _ in al]
    for w, h, L in X['lt'].values():
        k = 0
        for t, i in enumerate(al):
            while k < len(L) and L[k][1] < i:
                k += 1
            if k < len(L) and L[k][0] <= i:
                O[t].append(f'{L[k][2]:.4f} {L[k][3]:.4f} {w:g} {h:g}')
    if any(O):
        open(path + 'l', 'w').write('\n'.join(' '.join(o) for o in O) + '\n')
        J['lt'] = path + 'l'
    z = [[fgrow(x, y, v, i) for x, y, v in X['fg'].values() if i in v] for i in (e, a)]
    if any(z):
        J['fg'] = z
    z = [
        [k[1], k[2], *v[a]] for k, v in X['ds'].items() if a in v and (v[a][0] or abs(v[a][1]) > 1e-3)
    ]  # 冲刺开关：窗口起点已经按下的、陷下去一点的
    if z:
        J['ds'] = z
    z = [glrow(X, i) for i in (e, a)]
    if any(z):
        J['gld'] = z
    if (any(z) or X.get('theo', {}).get(a)) and X['ani']:
        J['ani'] = [list(X['ani'].get(i, (5, 0, 0, 1))) for i in (e, a)]
    if any(i in X['spc'] for i in idx):
        z = [X['spc'].get(i) for i in al]
        c = next(v for v in z if v is not None)
        J['spc'] = [c if v is None else v for v in z]
