"""大堂经理（AngryOshiro，第 3 章）：他跟着镜头和人走，出了屏幕或者被踩了以后从那一刻重新数，冲过来离人近时还会放慢时间。所以不照底稿那一遍的表走，模型自己推（cpp/osh.inc）。
这里录下他每帧的样子，把进房、窗口起点那两刻的写进窗口。用法和 seek.py 一样：fields 接字段，take 录完取走，extra 往窗口里写。"""

import re

FL = [
    'Collidable',
    'state.State',
    'Collider.Position',
    'Sprite.CurrentAnimationID',
    'attackSpeed',
    'cameraXOffset',
    'yApproachSpeed',
    'doRespawnAnim',
    'Visible',
    'attackIndex',
    'Sprite.CurrentAnimationFrame',
    'Sprite.animationTimer',
    'state.currentCoroutine.waitTimer',
    'leaving',
]
ty = lambda k: re.split('[@$~]', k.split('.')[-1])[0]


def fields(ch, d):
    return dict(d, AngryOshiro=FL, OshiroTrigger=['State', 'Width', 'Height']) if ch[0] == '3' else d


def row(q):
    """一帧 → osh.hpp 里 osRow 要的那一行"""
    f, x, y, col, st, pos, an, spd, off, yap, dr, vis, ai, af, at, wt, lv = q[:17]
    ph = (2 if an == 'charge' else 1) if st == 0 else (0 if not wt else 1) if st == 1 else 0
    return [
        x,
        y,
        (pos or [3, 4])[0],
        st,
        spd,
        off,
        yap,
        wt if st < 2 else 0,
        ph,
        ai,
        1 | 2 * bool(vis) | 4 * bool(col) | 8 * bool(dr) | 16 * (an == 'respawn') | 32 * bool(lv),
        at if an == 'respawn' else 0,
        af if an == 'respawn' else 0,
    ]


def take(ch, r):
    if ch[0] != '3':
        return {}
    f0 = r['frames'][0][0]
    X = dict(osr={}, ost=[], osm=int(ch[1:2] == 'A'))
    K = [(v[0][0], k, v) for k, v in (r.get('tracked') or {}).items() if v]
    for _, k, v in sorted(K, key=lambda z: z[:2]):  # 换房那几十帧新旧两个都在：后来的算
        if ty(k) == 'AngryOshiro':
            X['osr'].update({q[0] - f0: row(q) for q in v})
        elif ty(k) == 'OshiroTrigger' and v[0][3]:
            X['ost'].append((v[0][0] - f0, v[-1][0] - f0, [v[0][1], v[0][2], v[0][4], v[0][5]]))
    return X


def extra(X, idx, J, pr, fu):
    R = X.get('osr')
    al = list(pr) + list(idx)
    if not R or not any(i in R for i in al):
        return
    ta = lambda i: X['ta'].get(i) or 0
    J['osh'] = dict(
        m=X['osm'], a=R.get(idx[0]) or [], e=R.get(al[0]) or [], ta=[ta(al[0]), ta(idx[0])], tc=[ta(i) for i in fu]
    )
    g = next((z for a, b, z in X['ost'] if a <= idx[0] <= b), None)
    if g and idx[0] not in R:
        J['osh']['tg'] = g
