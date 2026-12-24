"""节拍块（CassetteBlock）：钟连冻结帧一起走，多冲一次（多 3 帧冻结），按计时它就早 3 帧翻。所以不照人类那一遍的表走，模型自己推（cpp/lite2.hpp 里 cas 开头的几段）。
这里录下每帧的钟和块，把进房、窗口起点那两刻的样子写进窗口。用法和 seek.py 一样：fields 接字段，take 录完取走，extra 往窗口里写。"""

import re

MG = ['beatTimer', 'beatIndex', 'currentIndex', 'tempoMult', 'maxBeat', 'actualDepth', 'isLevelMusic']
BK = ['Activated', 'Index', 'blockHeight', 'groupLeader']
ty = lambda k: re.split('[@$~]', k.split('.')[-1])[0]


def fields(ch, D):
    D['CassetteBlockManager'] = list(MG)
    D['CassetteBlock'] = D.get('CassetteBlock', []) + BK
    return D


def take(ch, r):
    """每帧的钟 ck：帧 → (拍内计时, 第几拍, 该实哪种颜色, 记号, 几种颜色, 快慢)，记号 1 还没更新过、2 比人物先更新；每块 cb：(x, 没错开时的 y, 宽, 高, 颜色, 是不是组长, [起, 止, 样子]…)"""
    T = r.get('tracked') or {}
    f0 = r['frames'][0][0]
    tm = r['times']
    ck, cb = {}, {}
    pd = {q[0] - f0: q[-1] for k, v in T.items() if ty(k) == 'Player' for q in v if len(q) > 9 and q[-1] is not None}
    for k, v in T.items():
        if ty(k) != 'CassetteBlockManager' or not v:
            continue
        i0 = v[0][0] - f0
        # p：钟头一次更新在哪一帧。那一次只建声音、不走，所以是走起来之前的那个有效帧；头一帧就冲刺的，那一帧只补了冻结的时长（0.05 的倍数）
        i1, z = next(((q[0] - f0, q[3] + q[4] / 6) for q in v if q[3] or q[4]), (1 << 30, 0))
        if v[0][9]:
            p = -1
        elif z and abs(z - round(z * 20) / 20) < 1e-4:
            p = i1
        else:
            p = max((j for j in range(max(i0, 1), min(i1, len(tm))) if tm[j] > tm[j - 1]), default=i0)
        for q in v:
            i = q[0] - f0
            ck[i] = (q[3], q[4], q[5], (1 if i < p else 0) | (2 if (q[8] or 0) > pd.get(i, 0) else 0), q[7], q[6])
    if not ck:
        return {}
    for k in [k for k in T if ty(k) == 'CassetteBlock']:
        v = T.pop(k)
        L = []
        n = len(v[0]) - len(BK)
        for q in v:
            i = q[0] - f0
            of = 2 - int(q[n + 2])
            z = (1 if q[3] else 0) | of << 1 | (8 if q[3] and q[8] != -10 else 0) | (32 if q[3] and q[8] > 10 else 0)
            if L and L[-1][1] == i - 1 and L[-1][2] == z:
                L[-1][1] = i
            else:
                L.append([i, i, z])
        cb[k] = (
            int(v[0][1]),
            int(v[0][2]) - 2 + int(v[0][n + 2]),
            int(v[0][5]),
            int(v[0][6]),
            int(v[0][n + 1]),
            bool(v[0][n + 3]),
            L,
        )
    return dict(ck=ck, cb=cb)


def groups(B):
    """同色、挨着（左右或上下贴住）的算一组：CassetteBlock.FindInGroup"""
    g = {}
    n = 0

    def hit(a, b):
        return a[0] < b[0] + b[2] and b[0] < a[0] + a[2] and a[1] < b[1] + b[3] and b[1] < a[1] + a[3]

    for k in B:
        if k in g:
            continue
        g[k] = n
        q = [k]
        while q:
            x, y, w, h, c = B[q.pop()][:5]
            for j in B:
                if j not in g and B[j][4] == c and (hit(B[j], (x - 1, y, w + 2, h)) or hit(B[j], (x, y - 1, w, h + 2))):
                    g[j] = n
                    q.append(j)
        n += 1
    return g


def look(L, i):
    """这块第 i 帧什么样：1 实 2、4 往下错开几像素 8 下一帧比人物先更新（人在它下面，或者刚实、深度还没改过来的 32） 16 刚实（组长）"""
    p = next((z for z in L if z[0] <= i <= z[1]), L[0] if i < L[0][0] else L[-1])
    return p[2]


def extra(X, idx, J, path, pr=()):
    ck, cb = X.get('ck'), X.get('cb')
    al = list(pr) + list(idx)
    if not ck or not cb or idx[0] not in ck:
        return
    B = {k: v for k, v in cb.items() if v[6][0][0] <= idx[-1] and v[6][-1][1] >= idx[0]}
    P = [X['xy'][i] for i in al if X['xy'].get(i)][::3]
    if not B or not P:
        return
    d = {
        k: min(max(abs(x - (v[0] + v[2] / 2)) - v[2] / 2, abs(y - 6 - (v[1] + v[3] / 2)) - v[3] / 2) for x, y in P)
        for k, v in B.items()
    }
    near = sorted((k for k in B if d[k] < 200), key=lambda k: d[k])[:12]
    if not near:
        return
    g = groups(B)
    n = {}
    first = min(ck)

    def st(i):
        i = max(i, first)
        c = ck.get(i) or ck[first]
        return [
            c[0],
            c[1],
            c[2],
            c[3],
            [
                look(B[k][6], i)
                | (16 if B[k][5] and look(B[k][6], i) & 1 and i > first and not look(B[k][6], i - 1) & 1 else 0)
                for k in near
            ],
        ]

    J['cas'] = dict(
        m=ck[idx[0]][4],
        t=ck[idx[0]][5],
        b=[[*B[k][:5], n.setdefault(g[k], len(n)), 1 if B[k][5] else 0] for k in near],
        a=st(idx[0]),
        e=st(al[0]),
        off=len(pr),
        f=path + 'c',
    )
    with open(path + 'c', 'w') as f:  # 只给检查用（CASCMP=1）
        for i in al:
            z = st(i)
            f.write('{:.9g} {} {} {} {}\n'.format(*z[:4], ' '.join(map(str, z[4]))))
