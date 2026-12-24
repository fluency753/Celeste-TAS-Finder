"""定向攻关：在真模拟器上做进化搜索，找“早 lead 帧出房、交接状态又落在人类后文窗口里”的走法。
起点是人类原样和交接表里最像人类的几份；按出房状态分格子，每格只留最省的一份（防止全挤在一个办法上）。
用法：python3 finder/push.py 章 出口下标 [--sec 280] [--W 110] [--seed 1] [--lead 1] [--plan 计划 --start 起点 --tol 0|1] [--tag 名]
输出 work/out/<名>_<种子>.json（最接近的几份、每一组要到多少）；做成的写进 work/hits/ 并在屏幕上打 HIT。JOB_THREADS 个进程各用一个种子。"""

import sys, os, argparse, time, random, math

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from clk import runsec
from table import *
from functools import lru_cache

D4 = ('L', 'R', 'U', 'D')
PO = os.environ.get('HT_OUT', WORK)


@lru_cache(None)
def parts(k):
    p = k.split(',')[1:]
    return frozenset(x for x in p if x in D4), tuple(x for x in p if x not in D4)


@lru_cache(None)
def mk(d, o):
    return ','.join(['1'] + [x for x in D4 if x in d] + list(o))


@lru_cache(None)
def seth(k, x):
    d, o = parts(k)
    return mk((d - {'L', 'R'}) | set(x), o)


@lru_cache(None)
def setv(k, x):
    d, o = parts(k)
    return mk((d - {'U', 'D'}) | set(x), o)


@lru_cache(None)
def setd(k, x):
    return mk(frozenset(x), parts(k)[1])


@lru_cache(None)
def add(k, c):
    d, o = parts(k)
    return k if c in o else mk(d, o + (c,))


@lru_cache(None)
def rem(k, cs):
    d, o = parts(k)
    return mk(d, tuple(x for x in o if x not in cs))


@lru_cache(None)
def swp(k):
    d, o = parts(k)
    return mk(d, tuple({'X': 'Z', 'Z': 'X', 'Y': 'V', 'V': 'Y'}.get(x, x) for x in o))


def isdash(k):
    return bool({'X', 'Y', 'Z', 'V'} & set(parts(k)[1]))


def isjump(k):
    return bool({'J', 'K'} & set(parts(k)[1]))


def ang(k):
    return next((x for x in parts(k)[1] if x.startswith('A:')), None)


def segs(G, n):
    o = []
    i = 0
    while i < n:
        j = i + 1
        while j < n and G[j] == G[i]:
            j += 1
        o.append((i, j))
        i = j
    return o


OPS = (
    ['shift'] * 22
    + ['del'] * 8
    + ['ins'] * 5
    + ['delins'] * 12
    + ['h'] * 14
    + ['v'] * 8
    + ['dd'] * 8
    + ['dt'] * 2
    + ['jump'] * 7
    + ['grab'] * 4
    + ['mov'] * 10
    + ['cross'] * 8
    + ['ang'] * 6
)
M = [1, 1, 1, 1, 2, 2, 3, 4, 6]
DIR = ['R', 'L', 'U', 'D', 'RU', 'RD', 'LU', 'LD']


def mutate(G, n, r, other):
    """G：窗口按键，n：出房帧数；只改 [0,n)。返回同样长的新按键"""
    N = len(G)
    G = G[:]
    for _ in range(r.choices((1, 2, 3, 5), (50, 30, 15, 5))[0]):
        S = segs(G, n)
        op = r.choice(OPS)
        i = r.randrange(len(S))
        p, q = S[i]
        k = G[p]
        m = r.choice(M)

        def span():
            L = q - p
            t = r.random()
            if t < 0.25 or L == 1:
                return p, q
            l = min(L, r.choice((1, 1, 2, 2, 3, 4, 5, 8)))
            if t < 0.5:
                return p, p + l
            if t < 0.75:
                return q - l, q
            z = r.randrange(p, q - l + 1)
            return z, z + l

        if op == 'shift' and i + 1 < len(S):
            if r.random() < 0.5:
                m = min(m, q - p)
                G[q - m : q] = [G[q]] * m
            else:
                m = min(m, S[i + 1][1] - q)
                G[q : q + m] = [k] * m
        elif op == 'del':
            z = r.choice((p, p, r.randrange(n)))
            del G[z : z + min(m, 3)]
        elif op == 'ins':
            z = r.choice((p, p, r.randrange(n)))
            G[z:z] = [G[z]] * min(m, 3)
        elif op == 'delins':
            z, w = r.choice(S)[0], p
            m = min(m, 3)
            x = [G[w]] * m
            if z < w:
                G[w:w] = x
                del G[z : z + m]
            else:
                del G[z : z + m]
                G[w:w] = x
        elif op == 'mov':
            m = min(m, 3)
            if r.random() < 0.5 and i:
                G[p:p] = [G[p - 1]] * m
                del G[q + m : q + 2 * m]
            elif i and p - m > 0:
                del G[p - m : p]
                G[q - m : q - m] = [G[q - m] if q - m < len(G) else k] * m
        elif op == 'h':
            s, e = span()
            x = r.choice([y for y in ('', 'L', 'R') if set(y) != parts(k)[0] & {'L', 'R'}])
            G[s:e] = [seth(y, x) for y in G[s:e]]
        elif op == 'v':
            s, e = span()
            x = r.choice([y for y in ('', 'U', 'D') if set(y) != parts(k)[0] & {'U', 'D'}])
            G[s:e] = [setv(y, x) for y in G[s:e]]
        elif op in ('dd', 'dt'):
            Z = [j for j, (a, b) in enumerate(S) if isdash(G[a])]
            if Z:
                p, q = S[r.choice(Z)]
                k = G[p]
                if op == 'dt':
                    G[p:q] = [swp(y) for y in G[p:q]]
                else:
                    s, e = (p, min(n, q + r.choice((0, 0, 2, 4)))) if r.random() < 0.6 else span()
                    x = r.choice(DIR)
                    G[s:e] = [setd(y, x) for y in G[s:e]]
        elif op == 'jump':
            if isjump(k):
                s, e = span()
                G[s:e] = [rem(y, ('J', 'K', 'C')) for y in G[s:e]]
            else:
                z = r.randrange(n)
                e = min(n, z + r.choice((1, 2, 3, 5, 9, 12)))
                near = set(parts(G[max(0, z - 1)])[1]) | set(parts(G[min(N - 1, e)])[1])
                c = 'K' if 'J' in near else 'J'
                G[z:e] = [add(rem(y, ('J', 'K', 'C')), c) for y in G[z:e]]
        elif op == 'grab':
            s, e = span()
            G[s:e] = [rem(y, ('G',)) for y in G[s:e]] if 'G' in parts(k)[1] else [add(y, 'G') for y in G[s:e]]
        elif op == 'cross' and other:
            O = r.choice(other)[1]
            t = r.randrange(3, max(4, n - 2))
            G = G[:t] + O[max(0, t + r.choice((-2, -1, -1, 0, 0, 0, 1, 1, 2))) :]
        elif op == 'ang' and ang(k):
            s, e = span()
            d = r.choice((-20, -8, -4, -2, -1, -0.4, 0.4, 1, 2, 4, 8, 20))
            a = f'A:{(float(ang(k)[2:]) + d) % 360:g}'
            G[s:e] = [k.replace(ang(k), a)] * (e - s)
        if len(G) < N:
            G += [G[-1]] * (N - len(G))
        G = G[:N]
        n = min(n, N)
    return G


class Push:
    def __init__(s, E, W, seed, want, seeds=()):
        s.E, s.r, s.want = E, random.Random(seed), want
        s.a = E.a = max(E.prev, E.ih - W)
        a, b = s.a, min(len(E.H), E.ih + 6)
        n = E.ih - a
        s.N = b - a
        s.sw = E.sw = Sim(ckpt(E.st, E.H[:a], f'{E.tmp}/w{E.k}.json') if a else E.st)
        hu = s.sw.ask(req(E.H[a:b], E.ch, stop_on_room=True))
        assert hu['stop'] == 'room' and hu['detail'] == E.room and len(hu['frames']) == n + 1, '人类在窗口里没出房'
        s.th = hu['times'][-1]
        fx, fe = hu['frames'][-1], E.ph['Position']
        dx, dy = fe[0] - fx[1], fe[1] - fx[2]
        s.ax, s.sg = (1, 1 if dx > 0 else -1) if abs(dx) >= abs(dy) else (2, 1 if dy > 0 else -1)
        j0 = max([i for i, q in enumerate(hu['times']) if q <= s.th - want * T] or [0])
        s.ref = hu['frames'][j0][s.ax] * s.sg
        s.need = fx[s.ax] * s.sg - s.ref
        s.step = max(0.5, abs(fx[s.ax + 2]) / 60)
        s.w0 = max(0, n - 12)
        x = s.sw.ask(dict(req(E.H[a : E.ih + 1], E.ch, rows='last'), player=True))
        s.hx = E.hx = x['player']
        s.trans = E.H[E.ih + 1 : E.eh + 1]
        # 每个量单独换（其余全用人类的）时哪些整数能通
        s.ok = {}
        s.spec = {}
        s.scale = {
            g: max(1.0, abs(exitval(s.hx, 'v' + g)) / 60) if g in 'xy' else 10.83 if g == 'vx' else 15.0 for g in AX
        }
        for g, i in AX.items():
            f = 'Position' if g in 'xy' else 'Speed'
            h = int(E.ph[f][i])
            s.spec[g] = abs(exitval(s.hx, g) - h) > 0.51
            zs = (
                list(range(h - 12, h + 13))
                if g in 'xy'
                else list(range(h - 60, h + 61)) + [h + d * q for d in (75, 90, 120, 160, 220) for q in (-1, 1)]
            )
            L = []
            for z in zs:
                d = {
                    'Position': list(E.ph['Position']),
                    'movementCounter': list(E.ph['movementCounter']),
                    'Speed': list(E.ph['Speed']),
                }
                d[f][i] = float(z)
                if g in 'xy':
                    d['movementCounter'][i] = 0.0
                L.append((d, None, None))
            s.ok[g] = sorted({z for z, k in zip(zs, E.test(E.simh, L)) if k} | {h})
        s.sens = {}
        s.badw = set()
        s.A = {}
        s.seen = set()
        s.tested = {}
        s.hits = []
        s.quick = set()
        s.nev = 0
        s.near = {}
        s.eval([E.H[a:b]] + [(g + [g[-1]] * s.N)[: s.N] for g in seeds])

    def axgap(s, g, z, e=None):
        w = min(s.ok[g], key=lambda w: abs(w - (e if s.spec[g] and e is not None else z)))
        if s.spec[g]:
            return 0.0 if e is None else abs(w - e) / s.scale[g]
        return max(0.0, abs(w - z) - 0.5) / s.scale[g]

    def other(s, u):
        """“其余”里已知要紧的字段差多少"""
        t = 0.0
        h = s.E.ph
        for k in fields(u['p'], h):
            if k not in s.sens:
                continue
            a, b = u['p'][k], h[k]
            if isinstance(a, (int, float)) and not isinstance(a, bool) and isinstance(b, (int, float)):
                t += (
                    min(3.0, abs(a - b) * 60)
                    if 'Timer' in k or 'timer' in k
                    else min(6.0, abs(a - b) / 10.83) if 'peed' in k else 3.0
                )
            else:
                t += 3.0
        return (
            t
            + (3.0 if u['dw'] in s.badw else 0)
            + (3.0 if u['p']['StateMachine.State'] != h['StateMachine.State'] else 0)
        )

    def eval(s, L):
        new = []
        for g in L:
            t = tuple(g)
            if t not in s.seen:
                s.seen.add(t)
                new.append(g)
        new.sort()
        C = []
        for i in range(0, len(new), 800):
            R = s.sw.ask(
                {'batch': [req(v, s.E.ch, stop_on_room=True, stop_on_death=True, rows=s.w0) for v in new[i : i + 800]]}
            )['results']
            for g, x in zip(new[i : i + 800], R):
                if x.get('stop') != 'room' or x.get('detail') != s.E.room or not x.get('frames'):
                    continue
                f = x['frames'][-1]
                ld = round((s.th - x['time']) / T)
                if ld >= s.want:
                    sh = 0.0
                else:
                    z = [q for q, v in zip(x['frames'], x['times']) if v <= s.th - s.want * T and q[1] is not None]
                    if not z:
                        continue
                    sh = max(0.01, (s.need - z[-1][s.ax] * s.sg + s.ref) / s.step)
                gp = sum(s.axgap(v, z) for v, z in zip(AX, f[1:5]))
                C.append([2 * sh + gp, sh, gp, ld, x['count'], g, f])
        s.nev += len(new)
        P = []
        for c in C:
            key = s.cell(c)
            if key not in s.A or c[0] < s.A[key][0] - 1e-9 or c[1] == 0 and s.fresh(c):
                if c[1] == 0:
                    P.append(c)
                else:
                    s.A[key] = c[:6]
        if P:
            s.second(P)

    def fresh(s, c):
        if c[2] > 0.25 or len(s.quick) > 400000:
            return False
        q = (c[3],) + tuple(round(v, 3) if isinstance(v, float) else v for v in c[6][1:7])
        r = q not in s.quick
        s.quick.add(q)
        return r

    def cell(s, c):
        f = c[6]
        h = [exitval(s.hx, g) for g in AX]
        lat = 2 if s.ax == 1 else 1
        return (math.ceil(c[1] / 0.25), round(f[lat]), round((f[3] - h[2]) / 10), round((f[4] - h[3]) / 15), f[5], f[6])

    def second(s, P):
        """早出房的：放完换房动画拿真的进房状态，重算差距；够近的直接照抄人类后文放一遍"""
        P.sort(key=lambda c: c[0])
        P = P[:240]
        E = s.E
        U = []
        for i in range(0, len(P), NB):
            R = s.sw.ask(
                {
                    'batch': [
                        dict(
                            req(c[5][: c[4]] + s.trans, E.ch, stop_on_death=True, rows='last'),
                            player=True,
                            clock=True,
                            digest=True,
                        )
                        for c in P[i : i + NB]
                    ]
                }
            )['results']
            for c, x in zip(P[i : i + NB], R):
                if not x.get('player') or x.get('stop') != 'done' or x.get('transitioning') or x.get('room') != E.room:
                    continue
                u = dict(
                    lead=c[3],
                    name='p',
                    n=c[4],
                    fr=c[5][: c[4]],
                    p=x['player'],
                    clock=x['clock'],
                    dw=x['digestWorld'],
                    dig=x['digest'],
                    c=c,
                )
                u['same'] = (
                    u['dw'] == E.dwh
                    and u['p']['StateMachine.State'] == E.ph['StateMachine.State']
                    and u['p']['StateMachine.State'] != 2
                )
                gp = 0.0
                for v, z in zip(AX, c[6][1:5]):
                    gp += s.axgap(v, z, x['player']['Position' if v in 'xy' else 'Speed'][AX[v]])
                u['ax'] = gp
                c[2] = u['gap'] = gp + s.other(u)
                c[0] = c[2]
                key = s.cell(c) + (tuple(x['player']['DashDir']) != tuple(E.ph['DashDir']), u['dw'] == E.dwh)
                if key not in s.A or c[0] < s.A[key][0] - 1e-9:
                    s.A[key] = c
                    s.near[key] = u
                elif u['gap'] > 0.25:
                    continue
                if (u['lead'], u['dig']) not in s.tested:
                    U.append(u)
        U = sorted((u for u in U if u['ax'] <= 2.0), key=lambda u: u['gap'])[:24]
        if not U:
            return
        for u in U:
            s.tested[(u['lead'], u['dig'])] = 0
        for u in E.direct(U):
            if (u.get('dgain') or 0) >= 1:
                s.hit(u)
        for u in U:  # 四个量都对却走不通：按走了多远给分，走得越远越省
            if not u['direct']:
                u['c'][0] = max(u['c'][0], 0.02 + 0.8 * (1 - u.get('live', 0)))
        for u in U:
            if not u['direct'] and u['ax'] == 0:
                s.learn(u)

    def learn(s, u):
        """四个量都在窗口里却走不通：量出是哪个“其余”字段或世界不同惹的，记下来当罚分"""
        if len(s.sens) + len(s.badw) > 25:
            return
        b = Basis(s.E, u, 'H')
        N = b.need(nmax=3)
        if not N:
            if u['dw'] != s.E.dwh:
                s.badw.add(u['dw'])
            return
        for S in N[:1]:
            if '其余' in S:
                for k in b.which(S):
                    s.sens[k] = s.sens.get(k, 0) + 1
            elif not S and u['dw'] != s.E.dwh:
                s.badw.add(u['dw'])

    def hit(s, u):
        E = s.E
        fr = getattr(s, 'pre', E.H[: s.a]) + u['fr'] + E.H[E.ih + 1 :]
        r = E.sim.ask(dict(req(fr, E.ch, rows='last', death_cause=True), stop_on_death=not E.tol))
        j = judge(r, E.end)
        g = round((E.F - r.get('time', 0)) / T) if j['ok'] else None
        s.hits.append(dict(gain=g, lead=u['lead'], fr=pack(fr), win=pack(u['fr']), a=s.a))
        if g and g >= 1:
            p = f'{PO}/hits/{E.ch}_{E.k}_{E.room}_{g}_{hashlib.sha1(chr(10).join(fr).encode()).hexdigest()[:8]}.json'
            json.dump(
                dict(ch=E.ch, k=E.k, gain=g, inputs=pack(fr), window=pack(u['fr']), a=s.a, n=u['n']), open(p, 'w')
            )
            print(f'HIT {E.ch} {E.k} ->{E.room} 整章快 {g} 帧（从章首真按键回放） {p}', flush=True)

    def run(s, sec, say=30, batch=400):
        t0 = runsec()
        t1 = t0
        while runsec() - t0 < sec:
            V = sorted(s.A.values(), key=lambda c: c[0])
            n = len(V)
            best = V[0][0]
            near = [c for c in V if c[0] <= best + 3]
            el = [(c[0], c[5]) for c in V[:60]]
            L = []
            for _ in range(batch):
                t = s.r.random()
                c = (
                    V[min(n - 1, int(s.r.expovariate(1 / 25)))]
                    if t < 0.5
                    else s.r.choice(near) if t < 0.8 else s.r.choice(V)
                )
                L.append(mutate(c[5], c[4] - 1, s.r, el))
            s.eval(L)
            if len(s.seen) > 3000000:
                s.seen.clear()
            if len(s.A) > 6000:  # 只留最省的一半
                K = sorted(s.A, key=lambda k: s.A[k][0])[:3000]
                s.A = {k: s.A[k] for k in K}
                s.near = {k: v for k, v in s.near.items() if k in s.A}
            if runsec() - t1 > say:
                t1 = runsec()
                u = min(s.near.values(), key=lambda u: u['gap']) if s.near else None
                print(
                    f'  {t1 - t0:.0f}s 试{s.nev} 格{len(s.A)} 早的{len(s.near)} 最近 '
                    + (
                        f"{u['gap']:.3f} 帧 早{u['lead']} {[round(z, 3) for z in u['c'][6][1:5]]}"
                        if u
                        else f'没有早的，还短 {best / 2:.3f} 帧'
                    )
                    + f' 要紧字段{list(s.sens)[:6]} 做成{len(s.hits)}',
                    flush=True,
                )
        return s


def work(a):
    ch, st, H, k, tol, W, sec, seed, want, seeds, tag = a
    with tempfile.TemporaryDirectory(dir='/tmp') as tmp:
        with Sim(st) as s0:
            rh = s0.ask(dict(req(H, ch), stop_on_death=not tol))
        mh = rooms(rh)
        E = Exit(ch, st, H, rh, mh, k, tol, tmp)
        E.loadH()
        s = Push(E, W, seed, want, seeds)
        if seed == 1:
            print(
                f'{ch} {k} {mh[k - 1][1] if k else "章首"}->{E.room} 计时{E.th} 窗口[{s.a},{E.ih}] 还差的推进 {s.need:.2f}px（一帧 {s.step:.2f}px） 能通的整数 '
                + ' '.join(f"{g}{'(特)' if s.spec[g] else ''}:{lst(v)}" for g, v in s.ok.items())
                + f' 人类出房 {[round(exitval(s.hx, g), 3) for g in AX]}',
                flush=True,
            )
        s.run(sec)
        N = sorted(s.near.values(), key=lambda u: u['gap'])[:12]
        o = dict(
            ch=ch,
            k=k,
            room=E.room,
            room_from=mh[k - 1][1] if k else None,
            seed=seed,
            nev=s.nev,
            cells=len(s.A),
            nearly=len(s.near),
            sens=s.sens,
            ok=s.ok,
            spec=s.spec,
            human=[exitval(s.hx, g) for g in AX],
            a=s.a,
            hits=[dict(gain=h['gain'], lead=h['lead'], win=h['win'], a=h['a']) for h in s.hits],
            best=[
                dict(
                    gap=u['gap'],
                    ax=u['ax'],
                    lead=u['lead'],
                    exit=u['c'][6],
                    entry=[
                        u['p']['Position'],
                        u['p']['Speed'],
                        u['p']['StateMachine.State'],
                        u['p']['Dashes'],
                        u['p']['DashDir'],
                    ],
                    fr=pack(u['fr']),
                )
                for u in N
            ],
            short=min((c[0] for c in s.A.values()), default=None),
        )
        json.dump(o, open(f'{PO}/out/{tag}_{seed}.json', 'w'), ensure_ascii=False)
        s.sw.close()
        E.simh.close()
        E.sim.close()
        return o


def lst(v):
    """整数表写成区间"""
    o = []
    v = sorted(v)
    for z in v:
        if o and z == o[-1][1] + 1:
            o[-1][1] = z
        else:
            o.append([z, z])
    return ','.join(str(a) if a == b else f'{a}~{b}' for a, b in o)


def main():
    p = argparse.ArgumentParser()
    p.add_argument('ch')
    p.add_argument('k', type=int)
    p.add_argument('--sec', type=float, default=280)
    p.add_argument('--W', type=int, default=110)
    p.add_argument('--seed', type=int, default=1)
    p.add_argument('--lead', type=int, default=1)
    p.add_argument('--plan')
    p.add_argument('--start')
    p.add_argument('--tol', type=int)
    p.add_argument('--tag')
    p.add_argument('--table')
    z = p.parse_args()
    st = z.start or CH[z.ch]['start']
    H = expand(json.load(open(z.plan))['inputs']) if z.plan else human(z.ch)
    tol = z.ch in TOL if z.tol is None else bool(z.tol)
    tag = z.tag or f'{z.ch}_{z.k}'
    seeds = []
    t = z.table or f'{WORK}/table_{z.ch}.json'
    if os.path.exists(t) and not z.plan:
        for o in json.load(open(t))['rows']:
            if o['k'] == z.k:
                seeds = [
                    H[max(o['prev'], o['i'] - z.W) : o['a']] + expand(r['fr'])
                    for r in o.get('rows') or []
                    if o['a'] >= max(o['prev'], o['i'] - z.W)
                ]
    nt = int(os.environ.get('JOB_THREADS', 2))
    with ProcessPoolExecutor(nt) as ex:
        R = list(ex.map(work, [(z.ch, st, H, z.k, tol, z.W, z.sec, z.seed + i, z.lead, seeds, tag) for i in range(nt)]))
    b = [
        (u['gap'], o['seed'], u['lead'], [round(v, 3) if isinstance(v, float) else v for v in u['exit'][1:]])
        for o in R
        for u in o['best']
    ]
    print('试过', sum(o['nev'] for o in R), '做成', sum(len(o['hits']) for o in R), '最近的：')
    [print('  ', *x) for x in sorted(b, key=lambda x: x[0])[:6]]


if __name__ == '__main__':
    main()
