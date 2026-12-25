"""神庙门、追踪怪、慢动作：模型照规则自己算（cpp/seek.inc），这里只管从模拟器里多录什么、把进房和窗口起点那两刻的状态写进窗口。
用法和 held.py 一样：fields 往各类要录的字段后面接几个，take 录完马上把接上去的取走。ext.py 只在几处各调一行。"""

import json, os, re, struct
from held import mapent
from paths import DATA

f32 = lambda x: struct.unpack('f', struct.pack('f', x))[0]
_n = {}
_nd = {}
_lk = {}
_sb = {}
DT = f32(0.0166667)
GT = [
    'Collider.height',
    'open',
    'lockState',
    'drawHeight',
    'drawHeightMoveSpeed',
    'holdingWaitTimer',
    'ClaimedByASwitch',
    'actualDepth',
]
SK = [
    'lastSpottedAt',
    'spotted',
    'lastPathFound',
    'pathIndex',
    'patrolWaitTimer',
    'spottedLosePlayerTimer',
    'attackSpeed',
    'attackWindUp',
    'strongSkid',
    'idleSineX.counter',
    'idleSineY.counter',
    'State.currentCoroutine.waitTimer',
    'State.currentCoroutine.Active',
    'actualDepth',
    'dead',
]
DS = ['pressed', 'speedY', 'movementCounter', 'actualDepth']


def nodes(ch):
    """地图上每个实体的路点：(房间, 编号) → [(x, y)…]"""
    if ch not in _nd:
        _nd[ch] = {
            (r['name'], e['id']): [(float(a), float(b)) for a, b in e.get('nodes') or []]
            for r in json.load(open(f'{DATA}/{ch}.map'))['rooms']
            for e in r.get('entities') or []
            if 'id' in e
        }
    return _nd[ch]


def fields(ch, D):
    """接在 held.fields 后面调"""
    _n.clear()
    for t, f in dict(
        **(
            dict(
                LockBlock=['opening'],
                Key=['sprite.CurrentAnimationFrame', 'sprite.animationTimer', 'StartedUsing', 'follower.HasLeader'],
                **(dict(ClutterSwitch=['pressed']) if ch[0] == '3' else {}),
            )
            if ch[0] in '357'
            else dict(HeartGemDoor=['Counter']) if ch[0] == '8' else {}
        ),
        **(dict(TempleGate=GT, DashSwitch=DS, TempleCrackedBlock=[]) if ch[0] in '579' else {}),
        **(dict(Seeker=SK, SeekerEffectsController=['actualDepth']) if ch[0] == '5' else {}),
    ).items():
        _n[t] = 3 + len(D.get(t, []))
        D[t] = D.get(t, []) + f
    return D


def take(ch, r):
    """在 held.take 之前调。门、裂开的墙整条取走（不再当“照人类时间走的实心块”），开关和怪把接上去的那几样取走"""
    X = {k: {} for k in ('tg', 'sk9', 'crk', 'dsp', 'ctl', 'tsw', 'trg', 'key', 'cls')}
    X['tgon'] = ch[0] in '579'
    if not _n:
        return X
    f0 = r['frames'][0][0]
    T = r.get('tracked') or {}
    o = {}
    pl = {q[0] - f0: q[6] for k, v in T.items() if ty(k) == 'Player' for q in v if len(q) > 6 and q[6] is not None}
    sk = (
        sorted((k for k in T if ty(k) == 'Seeker'), key=lambda k: -(T[k][0][_n['Seeker'] + 13] or 0))
        if 'Seeker' in _n
        else []
    )  # 先更新的排前面
    for k in [k for k in T if ty(k) != 'Seeker'] + sk:
        v, t = T[k], ty(k)
        m = re.match(r'.*@(.*)#(\d+)$', k)
        if t == 'TouchSwitch' and v and m:
            X['tsw'][k] = (
                v[0][1],
                v[0][2],
                next((q[0] - f0 for q in v if q[3]), 1 << 30),
                m[1],
            )  # 位置、哪一帧亮的、哪间房
        if t not in _n:
            o[k] = v
            continue
        n = _n[t]
        b = m and mapent(ch).get((m[1], int(m[2])))
        if t == 'Key':
            X['key'][k] = {q[0] - f0: q[n : n + 4] + [q[1], q[2]] for q in v}
            continue  # 动画第几张、计时、开始用了没有、跟着人没有、在哪
        if t == 'ClutterSwitch':  # 杂物开关：没按下时在哪、哪一帧按下、是哪间房
            i = next((q[0] - f0 for q in v if q[n]), None)
            o[k] = [q[:n] for q in v]
            if i is not None and m and not v[0][n]:
                X['cls'][k] = (v[0][1], v[0][2], i, m[1])
            continue
        if t in ('LockBlock', 'HeartGemDoor'):  # 人走近了才开始开的：记下位置、哪一帧开始、是哪间房
            i = next((q[0] - f0 for q in v if q[n]), None)
            o[k] = [q[:n] for q in v]
            if i is not None and m:
                X['trg'][k] = (
                    (1, v[0][1] + 16, v[0][2] + 16, i, m[1]) if t == 'LockBlock' else (2, v[0][1], v[0][2], i, m[1])
                )
            continue
        if t == 'TempleGate':
            b and X['tg'].update({k: (*b, m[1], v[0][7], {q[0] - f0: q[n:] for q in v})})
            continue
        if t == 'TempleCrackedBlock':
            z = [q[0] - f0 for q in v if q[3]]
            b and X['crk'].update({k: [*b, z[0], z[-1]] if z else [*b, 1 << 30, -1]})
            continue
        if t == 'SeekerEffectsController':
            X['ctl'].update({q[0] - f0: q[n] for q in v})
            continue
        if t == 'DashSwitch':
            if b:
                X['dsp'][k] = (
                    *b,
                    m[1],
                    {
                        q[0] - f0: (1 if q[n] else 0, q[2] + (q[n + 2] or (0, 0))[1] - b[1], q[n + 1] or 0, q[n + 3])
                        for q in v
                    },
                )
            if n > 3:
                o[k] = [q[:n] for q in v]
            continue
        if t == 'Seeker':
            X['sk9'][k] = (nodes(ch).get((m[1], int(m[2])), []) if m else [], m[1] if m else '', walk(v, n, f0))
            o[k] = [q[:n] for q in v]
    X['keys'] = [
        r9['name']
        for r9 in json.load(open(f'{DATA}/{ch}.map'))['rooms']
        if any(e['type'] == 'key' for e in r9.get('entities') or [])
    ]
    gates(X, pl)
    r['tracked'] = o
    return X


def ty(k):
    return re.split('[@$~]', k.split('.')[-1])[0]


def walk(v, n, f0):
    """每帧：录到的 16 样，加上协程走到第几步、挑过几次巡逻点、最近一次找路在哪一帧"""
    o = {}
    p = None
    for q in v:  # q：帧, x, y, 有碰撞, 状态, 速度, 零头, …, 接上去的
        i = q[0] - f0
        z = q[n:]
        st = q[4]
        w = z[11] or 0
        pw = z[4] or 0
        if p is None or p[0] != i - 1:
            ph, rn, fd = (2 if st == 0 and not z[12] else 0 if w <= 0 else 1), 0, -1  # 刚进房
        else:
            c = (p[2] != 1 and st == 1) or (p[2] == 1 and p[4] > 0 and pw <= 0)
            rn += c  # 挑了一个巡逻点
            if c or z[0] != p[3]:
                fd = i  # 这一帧重新找过路
            if st != p[2]:
                ph = 0 if w <= 0 else 1
            elif w > p[1] + 1e-4:
                ph += 1
            if st == 0 and not z[12]:
                ph = 2
            if st == 3 and not z[7]:
                ph = 2
            if st == 5 and z[8]:
                ph = 2
        o[i] = (q[1], q[2], q[6] or (0, 0), q[5] or (0, 0), st, 1 if q[3] else 0, z, ph, rn, fd)
        p = (i, w, st, z[0], pw)
    return o


def gates(X, pl):
    """正在打开的门：哪一帧被开关认领、到这一帧走了多少（0.2 + 0.2 秒，每帧减的是当时一帧多长）。等触碰开关全亮的门：亮齐那一帧起 0.5 + 0.2 秒"""
    X['tgp'] = {}

    def dt(j):
        d = pl[j - 1] - pl[j] if j in pl and j - 1 in pl else DT
        return 0.0 if abs(d) < 1e-9 else d if 0.3 * DT < d < 0.9995 * DT else DT

    for k, (x, y, rm, tp, R) in X['tg'].items():
        if tp == 'TouchSwitches':
            i = max([z[2] for z in X['tsw'].values() if z[3] == rm], default=1 << 30)
            ph, t, h, j = 1, f32(0.5), {i: (1, f32(0.5))}, i + 1
            while j in R and not R[j][1] and j < i + 400:
                d = dt(j)
                if d and t > 0:
                    t = f32(t - d)
                elif d and ph == 1:
                    ph, t = 2, f32(0.2)
                h[j] = (ph, t)
                j += 1
            X['tgp'][k] = h if i in R and not R[i][1] else {}
            continue
        for i in sorted(R):
            if not (R[i][6] and i - 1 in R and not R[i - 1][6]) or R[i][1]:
                continue
            q = next((j for j in range(i, i + 400) if j in R and R[j][1]), None)
            best = None
            for late in (0, 1):
                ph, t, j, h = 1, f32(0.2), i + late, {i: (1, f32(0.2))} if late else {}
                while j in R and j < i + 400:
                    d = dt(j)
                    t = f32(t - d)
                    if d and t <= 0:
                        if ph == 2:
                            break
                        ph, t = 2, f32(0.2)
                    h[j] = (ph, t)
                    j += 1
                if best is None or q is not None and abs(j - q) < abs(best[0] - q):
                    best = (j, h)
            X['tgp'].setdefault(k, {}).update(best[1])


def grow(X, i):
    """那一刻每扇门的样子"""
    o = []
    for k, (x, y, rm, tp, R) in X['tg'].items():
        if i not in R:
            continue
        h, op, lk, dh, dv, hw, cl, _ = R[i]
        ph, t = X['tgp'].get(k, {}).get(i, (0, 0.0))
        if tp not in ('NearestSwitch', 'TouchSwitches', 'HoldingTheo'):
            ph = 1 if op else 0
        elif op:
            ph = 3
        o.append([x, y, 0, h or 0, 1 if op else 0, 1 if lk else 0, dh or 4, dv or 0, max(0, hw or 0), ph, t])
    return o


def srow(X, k, i, ends):
    """那一刻一只怪的样子（seek.hpp 的 skRow 照这个次序读）"""
    R = X['sk9'][k][2]
    if i not in R:
        return []
    x, y, m, v, st, co, z, ph, rn, fd = R[i]
    g = R.get(fd - 1) or R.get(fd) if fd >= 0 else None
    return [
        x,
        y,
        *m,
        *v,
        st,
        co,
        *(z[0] or (0, 0)),
        1 if z[1] else 0,
        1 if z[2] and g else 0,
        z[3] or 0,
        (z[4] if st == 1 else z[5] if st == 2 else z[6] if st == 3 else 0) or 0,
        1 if z[7] else 0,
        1 if z[8] else 0,
        max(0, z[11] or 0),
        ph,
        rn,
        z[9] or 0,
        z[10] or 0,
        *((g[0], g[1]) if g else (0, 0)),
        [[q[0], q[1], q[4][fd - 1][0] or 0] for q in X['tg'].values() if fd - 1 in q[4]],
        [[q[0], q[1]] for q in X['dsp'].values() if fd in q[3] and q[3][fd][0]],
        [[q[0], q[1]] for q in X['crk'].values() if q[2] <= fd <= q[3]],
    ]


def keywait(fr, tm):
    """开锁：钥匙先飞 1 秒（动画从 1 倍速加到 3 倍速），再等它自己的动画（14 张，每张 0.1 秒）转到第 4 张。从触发那一帧的动画状态算起，要等几帧"""
    rate, TL, w = 1.0, 1.0, 0
    while True:
        tm = f32(tm + f32(DT * rate))
        if tm >= 0.1:
            fr, tm = (fr + 1) % 14, f32(tm - 0.1)
        if TL > 0:
            TL = f32(TL - DT)
            q = f32(1 - max(0, TL)) - 1
            rate = f32(1 + f32(q * q * q + 1) * 2)
        elif fr == 4 or w > 60:
            return w + 1
        else:
            w += 1


def lockshift(X, al, t0, i0, n=60):
    """比人类早（晚）几帧走近锁，开锁那一刻就早（晚）几帧，再加上等动画的差。返回第 t0 - n … t0 + n 行走近时，表要提前几帧"""
    R = next((v for v in X['key'].values() if i0 in v and v[i0][2] and not (v.get(i0 - 1) or [0, 0, 1])[2]), None)
    if R is None:
        return [n - k for k in range(2 * n + 1)]
    w0 = keywait(*R[i0][:2])
    o = []
    fr, tm = R[i0][:2]
    for t in range(t0 - n, t0 + n + 1):
        if t > t0:
            tm = f32(tm + DT)
            fr, tm = ((fr + 1) % 14, f32(tm - 0.1)) if tm >= 0.1 else (fr, tm)
        z = R.get(al[max(0, t)]) if t < t0 else (fr, tm)
        o.append(t0 - t + (w0 - keywait(*z[:2]) if z and z[0] is not None else 0))
    return o


def doorrest(X, al, J, key, y, more=60):
    """大门的表只录到人类出房为止，早到的人要看到更后面几行：照规则接着算 60 行（1 秒开完，位置按 p³ 走）"""
    m = re.match(r'.*@(.*)#(\d+)$', key)
    nd = nodes(X.get('ch') or os.path.basename(J['map'])[:-4]).get((m[1], int(m[2])))
    D = abs(nd[0][1] - y) if nd else 32.0
    f = J['xs']['f']
    last = open(f).read().splitlines()[-1].split()
    n = len(J['xs']['dy'])
    tm = X['tm']
    W9 = []
    for q in range(n):
        z = last[7 * q : 7 * q + 7]
        L = next(
            (
                L
                for k, (w, L) in X['xs'].items()
                if ty(k) == 'Solid'
                and any(v[0] <= al[-1] <= v[1] and str(v[6]) == z[0] and str(v[7]) == z[1] for v in L)
            ),
            None,
        )
        if not L or len(L) < 2:
            return
        W9.append(
            (z, float(L[0][7]), D if L[0][7] == y else -D, len(al) - 1 + round((tm[L[0][1]] - tm[al[-1]]) / 170000))
        )
    with open(f, 'a') as o:
        for r in range(len(al), len(al) + more):
            v = []
            for z, y0, d, rs in W9:
                p = lambda i: min(1.0, max(0, i - rs) * DT)
                c = lambda i: f32(y0 + f32(d * f32(p(i) ** 3)))
                v.append(f'{z[0]} {round(c(r))} 0 {c(r) - c(r - 1):.9g} {z[4]} 1 {z[6]}')
            o.write(' '.join(v) + '\n')


def lkon(ch):
    """这一章有没有锁或者杂物开关：有的要多录几样"""
    if ch not in _lk:
        t = open(f'{DATA}/{ch}.map', 'rb').read()
        _lk[ch] = b'"lockBlock"' in t or b'"colorSwitch"' in t or b'"clutterSwitch"' in t
    return _lk[ch]


def snowon(ch):
    """这一章有没有雪球：有的要多录几样"""
    if ch not in _sb:
        _sb[ch] = b'"windAttackTrigger"' in open(f'{DATA}/{ch}.map', 'rb').read()
    return _sb[ch]


def trig(X, al, J):
    """锁着的方块（带着钥匙走近 60 像素）、水晶之心大门（走近 80 像素）、杂物开关（往下冲着踩上去）：开始以后走法是定死的，人早几帧就整张表提前几帧。只管这一间里除了它没有别的东西在变。
    trg：[1 锁 2 大门 3 杂物开关, x, y, 底稿第几行触发, 早几帧触发表要提前几帧, 锁：钥匙就在这一间的 [x, y, 第几行碰到]；开关：[人进剧情状态几帧]]"""
    C = [z for z in X.get('cls', {}).values() if al[0] < z[2] <= al[-1]]
    if (
        len(C) == 1
        and J.get('xs', {}).get('dy')
        and not any(k in J for k in ('boss', 'bb', 'os'))
        and not any(al[0] < z[3] <= al[-1] for z in X['trg'].values())
    ):
        T = {
            ty(k)
            for k, (w, L) in X['xs'].items()
            if w and any(z[1] >= al[0] and z[0] <= al[-1] and (z[0] > al[0] + 2 or z[1] < al[-1]) for z in L)
        }
        x, y, i0, _ = C[0]
        t = next(t for t, i in enumerate(al) if i >= i0)
        d = 0
        i = i0
        st = X.get('st') or {}
        tm = X['tm']
        while st.get(i) == 11:
            i += 1
        d = (
            round((tm[i] - tm[i0]) / 170000) if i > i0 and i in st else 91
        )  # 剧情状态多少帧（1.5 秒，加上开头结尾各一下，是 91）
        if T <= {'ClutterBlockBase', 'ClutterSwitch'} and t > 2 and 80 < d < 100:
            J['trg'] = [3, x, y, t, [], [d]]  # 杂物块深度 8999，表里它提前一行：没按下时最多看到第 t - 2 行
        return
    if not X.get('trg'):
        return
    Z = [z for z in X['trg'].values() if al[0] < z[3] <= al[-1]]
    T = {
        ty(k)
        for k, (w, L) in X['xs'].items()
        if w and any(z[1] >= al[0] and z[0] <= al[-1] and (z[0] > al[0] + 2 or z[1] < al[-1]) for z in L)
    }
    if (
        len(Z) == 1
        and T <= {'LockBlock' if Z[0][0] == 1 else 'Solid'}
        and J.get('xs', {}).get('dy')
        and not any(k in J for k in ('boss', 'bb', 'os'))
    ):
        k, x, y, i0, _ = Z[0]
        t = (
            next(t for t, i in enumerate(al) if i >= i0)
            if k == 1
            else next((t for t, i in enumerate(al) if i in X['xy'] and x - 80 < X['xy'][i][0] < x), 0)
        )  # 大门排在人物前面还是后面更新都行：只要人类和自己用同一把尺
        if t > 0:
            J['trg'] = [k, x, y, t]
        if t > 0 and k == 1:
            J['trg'].append(lockshift(X, al, t, i0))
            R = next(
                (v for v in X['key'].values() if i0 in v and v[i0][2] and not (v.get(i0 - 1) or [0, 0, 1])[2]), None
            )
            h = R and R.get(al[0])
            if h is None and R or h and not h[3]:  # 进房时还没拿着：钥匙就在这一间，要先碰到它
                q = next((t for t, i in enumerate(al) if i in R and R[i][3]), None)
                p = R.get(al[max(0, (q or 1) - 1)])
                if q and p and q <= t:
                    J['trg'].append([p[4], p[5], q])
                else:
                    del J['trg']
                    return
        elif t > 0:
            doorrest(X, al, J, next(q for q, z in X['trg'].items() if z is Z[0]), y)


def extra(X, idx, J, path, pr):
    al = list(pr) + list(idx)
    trig(X, al, J)
    if not X.get('tgon'):
        return
    a, e = idx[0], al[0]
    J['tg'] = [grow(X, e), grow(X, a)]
    for n, i in (('dba', a), ('dbe', e)):
        J[n] = J.get(n, []) + [[q[0], q[1]] for q in X['crk'].values() if q[2] <= i <= q[3]]
    z = [[q[0], q[1], next(t for t, i in enumerate(al) if i > q[3])] for q in X['crk'].values() if e <= q[3] < al[-1]]
    if z:
        J['dbt'] = z
    if 'ds' not in J:  # 第 7、9 章：窗口起点已经按下的冲刺开关
        z = [
            [q[0], q[1], *q[3][a][:3]]
            for q in X['dsp'].values()
            if a in q[3] and (q[3][a][0] or abs(q[3][a][1]) > 1e-3)
        ]
        if z:
            J['ds'] = z
    z = [[q[0], q[1]] for q in X['tsw'].values() if q[2] <= a]  # 窗口起点已经亮着的触碰开关（直接装入真状态时要）
    if z:
        J['swa'] = z
    K = [k for k, v in X['sk9'].items() if e in v[2] or a in v[2]]
    if K and len(K) <= 8:
        J['sk9'] = dict(
            p=[X['sk9'][k][0] for k in K],
            seed=sum(map(ord, X['sk9'][K[0]][1])),
            pre=int((X['ctl'].get(a) or 0) > X['pd'].get(a, -1)),
            ta=[X['ta'].get(e) or 0, X['ta'].get(a) or 0],
            e=[srow(X, k, e, al) for k in K],
            a=[srow(X, k, a, al) for k in K],
        )


THF = {
    'TheoCrystal': [
        'Speed',
        'Hold.Holder',
        'Hold.cannotHoldTimer',
        'noGravityTimer',
        'movementCounter',
        'prevLiftSpeed',
        'LiftSpeed',
        'liftSpeedTimer',
        'Hold.gravityTimer',
        'OnPedestal',
    ]
}


def theoat(r):
    """放完一串按键以后西奥的样子（连间搜索的起点用），和 ext.py 里 theo 一行同样的 15 个数；没有西奥就是 None"""
    o = None
    L = [(v[-1][0], v[-1]) for k, v in (r.get('tracked') or {}).items() if '.TheoCrystal' in k and v]
    e = max([i for i, _ in L] or [0])
    for i, q in L:
        if i < e or q[12]:
            continue
        z = (
            [1 if q[4] else 0, q[1], q[2]]
            + list(q[3] or [0, 0])
            + [q[5] or 0, q[6] or 0]
            + list(q[7] or [0, 0])
            + list(q[8] or [0, 0])
            + list(q[9] or [0, 0])
            + [q[10] or 0, q[11] or 0]
        )
        if o is None or z[0]:
            o = z
    return o
