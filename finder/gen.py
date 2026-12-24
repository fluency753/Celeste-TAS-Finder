"""早出房走法的生成（第二版）。在出房前一段窗口里做小改动：挪边界、删插帧、换方向、换冲刺方向和种类、改按住长短。
先逐个量单改动：在“人类出房时刻 − 1 帧”那一刻，沿出房方向比人类多走了多少（推进）。再挑推进加起来刚好够早 1 帧的去两两组合，
量过的好组合当新的单改动再加一层。这样找到的多是“刚刚够早”的走法，也就是最像人类的。"""

import itertools, random

D4 = ('L', 'R', 'U', 'D')
DASH = {'X', 'V', 'Z', 'Y', 'T', 'B'}
JK = ('J', 'K', 'C')


def split(k):
    p = k.split(',')[1:]
    return (
        frozenset(x for x in p if x in D4),
        tuple(x for x in p if x not in D4 and not x.startswith('A:')),
        tuple(x for x in p if x.startswith('A:')),
    )


def join(d, o, a=()):
    return ','.join(['1'] + [x for x in D4 if x in d] + list(a) + list(o)) if (d or o or a) else '1'


def segs(F, a, b):
    o = []
    i = a
    while i < b:
        j = i
        while j < b and F[j] == F[i]:
            j += 1
        o.append((i, j, F[i]))
        i = j
    return o


DIRS8 = [frozenset(x) for x in ('R', 'L', 'U', 'D', 'RU', 'RD', 'LU', 'LD')]
SW = {'X': 'Z', 'Z': 'X', 'V': 'Y', 'Y': 'V'}


def singles(F, a, b):
    """单个改动 (位置, 名字, 函数)。函数把整段按键换成新的；同一位置之后的下标会因删插变化，所以组合时从后往前做。"""
    S = segs(F, a, b)
    E = []

    def setr(p, q, f):
        return lambda G: G[:p] + [f(k) for k in G[p:q]] + G[q:]

    for n, (p, q, k) in enumerate(S):
        L = q - p
        d, o, an = split(k)
        dash = bool(DASH & set(o))
        for m in (1, 2, 3):
            if m <= L:
                E.append((p, f'删{m}@{p}', (lambda G, p=p, m=m: G[:p] + G[p + m :])))
            E.append((p, f'插{m}@{p}', (lambda G, p=p, m=m: G[:p] + [G[p]] * m + G[p:])))
        if n + 1 < len(S):
            for m in (1, 2, 3, 4):
                if m < L:
                    E.append(
                        (q - m, f'提前{m}@{q}', (lambda G, q=q, m=m, k2=S[n + 1][2]: G[: q - m] + [k2] * m + G[q:]))
                    )
                if m < S[n + 1][1] - q:
                    E.append((q, f'推后{m}@{q}', (lambda G, q=q, m=m, k1=k: G[:q] + [k1] * m + G[q + m :])))
        if an:
            continue
        h = d & {'L', 'R'}
        v = d & {'U', 'D'}
        if dash:
            for d2 in DIRS8:
                if d2 != d:
                    E.append((p, f'冲向{"".join(sorted(d2))}@{p}', setr(p, q, lambda k, d2=d2: join(d2, split(k)[1]))))
            if any(x in SW for x in o):
                E.append(
                    (
                        p,
                        f'换冲刺种类@{p}',
                        setr(p, q, lambda k: join(split(k)[0], tuple(SW.get(x, x) for x in split(k)[1]))),
                    )
                )
        spans = {(p, q)} | {(p, p + m) for m in (1, 2, 3, 4) if m < L} | {(q - m, q) for m in (1, 2, 3, 4) if m < L}
        if L > 8:
            spans |= {(p, p + L // 2), (q - L // 2, q)}
        for s, e in sorted(spans):
            for x in (frozenset(), frozenset('L'), frozenset('R')):
                if x != h:
                    E.append(
                        (
                            s,
                            f'横{"".join(x) or "空"}@{s}-{e}',
                            setr(s, e, lambda k, x=x: join((split(k)[0] - {'L', 'R'}) | x, split(k)[1])),
                        )
                    )
            if True:  # 冲刺段也要：按下那几帧的方向和真正定冲刺方向的那一帧不是同一帧
                for x in (frozenset(), frozenset('D'), frozenset('U')):
                    if x != v:
                        E.append(
                            (
                                s,
                                f'竖{"".join(x) or "空"}@{s}-{e}',
                                setr(s, e, lambda k, x=x: join((split(k)[0] - {'U', 'D'}) | x, split(k)[1])),
                            )
                        )
        jk = tuple(x for x in o if x in JK)
        if jk and n + 1 < len(S) and not (set(JK) & set(split(S[n + 1][2])[1])):
            for m in (1, 2, 3, 4):
                if m < L:
                    E.append(
                        (
                            q - m,
                            f'早松跳{m}@{q}',
                            setr(q - m, q, lambda k: join(split(k)[0], tuple(x for x in split(k)[1] if x not in JK))),
                        )
                    )
                if m <= S[n + 1][1] - q:
                    E.append(
                        (q, f'晚松跳{m}@{q}', setr(q, q + m, lambda k, jk=jk: join(split(k)[0], split(k)[1] + jk)))
                    )
    return E


def search(F, a, b, be, probe, need, cap=24000, seed=1):
    """改动位置在 [a, be)，按键给到 b。probe(list[按键], 要不要摘要) -> [(推进或 None, 早几帧或 None, 停在第几帧, 效果键)]。
    第一层：全部单改动；效果和人类原样相同的扔掉，效果彼此相同的只留一个（单独会死的也留着，配上第二处可能就活了）。
    第二层：留下的两两全试（超过上限才挑：一半按预计推进挑刚刚够早的，一半随机）；其余条数给“有效果 × 没效果”的组合。
    第三层：用剩下的条数，从第二层里“早得最少、或差一点就早”的接着加一处。
    返回 [(名字, 按键, 早几帧, 停在第几帧)]，和试过的条数。"""
    r = random.Random(seed)
    seen = {tuple(F[a:b])}
    early = []
    used = 0

    def run(items, dig=False):
        nonlocal used
        todo = []
        for nm, ops in items:
            G = F
            for p, _, f in sorted(ops, key=lambda z: -z[0]):
                G = f(G)
            t = tuple(G[a:b])
            if t in seen:
                continue
            seen.add(t)
            todo.append((nm, ops, list(t)))
        R = probe([t[2] for t in todo], dig)
        used += len(todo)
        out = []
        for (nm, ops, g), (pr, ld, n, key) in zip(todo, R):
            if ld is not None and ld >= 1:
                early.append((nm, g, ld, n))
            out.append((pr, nm, ops, key, ld))
        return out

    base = probe([F[a:b]], True)[0][3]
    E = singles(F, a, be)
    L1 = run([(e[1], (e,)) for e in E], True)
    D = {}
    Z = []
    for x in L1:
        if x[3] != base and x[3] not in D:
            D[x[3]] = x
        else:
            Z.append(x)  # 单独做没效果，或和别的重复：配上别的可能就有效（取方向的那一帧挪了）
    D = list(D.values())
    od = lambda x, y: (x, y) if x[2][0][0] < y[2][0][0] else (y, x)
    P = [od(x, y) for x, y in itertools.combinations(D, 2) if x[2][0][0] != y[2][0][0]]
    P2 = [od(x, y) for x in D for y in Z if x[2][0][0] != y[2][0][0]]
    left = int(cap * 0.85) - used
    m1 = max(left - len(P2), int(left * 0.6))
    if len(P) > m1:
        S = sorted(
            (z for z in P if z[0][0] is not None and z[1][0] is not None and z[0][0] + z[1][0] >= need - 0.5),
            key=lambda z: z[0][0] + z[1][0],
        )[: m1 // 2]
        ids = {id(z) for z in S}
        Q = [z for z in P if id(z) not in ids]
        P = S + r.sample(Q, min(len(Q), m1 - len(S)))
    P += r.sample(P2, min(len(P2), left - len(P)))
    L2 = run([(x[1] + ' ' + y[1], x[2] + y[2]) for x, y in P])
    left = cap - used
    if left > 50 and L2:
        A = sorted(
            (x for x in L2 if x[0] is not None and x[0] > need - 1.5 and (x[4] or 0) <= 1),
            key=lambda x: abs(x[0] - need),
        )[:120]
        C = []
        for x in A:
            ps = {o[0] for o in x[2]}
            for y in D:
                if y[2][0][0] not in ps:
                    C.append((x[1] + ' ' + y[1], x[2] + y[2]))
        if C:
            run(r.sample(C, min(len(C), left)))
    return early, used
