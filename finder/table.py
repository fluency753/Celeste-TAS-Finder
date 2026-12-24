"""交接表：对人类路线的每个出口，找出早出房的走法，量“照抄人类后文”还差什么。
用法：python3 finder/table.py 章 [--tag 名] [--plan 计划.json --start 起点.json] [--rooms a,b] [--W 90] [--cap 6000] [--pick 4]
输出 work/table_<名>.json（每个出口一条）。先让人类路线走一遍：每个出口的人类原样必须能走到结尾，否则报错停下。"""

import sys, os, argparse, collections, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from clk import runsec
from core import *
import gen
from concurrent.futures import ProcessPoolExecutor

OUT = os.environ.get('HT_OUT', WORK)
AX = {'x': 0, 'y': 1, 'vx': 0, 'vy': 1}
GR = ['x', 'y', 'vx', 'vy', '其余', '时钟']
# 只影响画面或只作记录的字段，不算进“其余”
COS = {
    'framesAlive',
    'StrawberryCollectResetTimer',
    'playFootstepOnLand',
    'flash',
    'hairFlashTimer',
    'windHairTimer',
    'idleTimer',
    'dashTrailTimer',
    'dashTrailCounter',
    'highestAirY',
    'PreviousPosition',
}
NB = 40


def fields(c, h):
    return [k for k in differ(c, h) if k not in COS and k != 'StateMachine.State']


def comp(p, g):
    return (p['Position'][AX[g]], p['movementCounter'][AX[g]]) if g in 'xy' else p['Speed'][AX[g]]


def exitval(p, g):
    i = AX[g]
    return p['Position'][i] + p['movementCounter'][i] if g in 'xy' else p['Speed'][i]


def swap(b, o, keep, F):
    """以人物字段 b 为底，把不在 keep 里的组换成 o 的数值。F：两边不同的“其余”字段名"""
    P, M, V = list(b['Position']), list(b['movementCounter']), list(b['Speed'])
    for g, i in AX.items():
        if g in keep:
            continue
        if g in 'xy':
            P[i], M[i] = o['Position'][i], o['movementCounter'][i]
        else:
            V[i] = o['Speed'][i]
    d = {'Position': P, 'movementCounter': M, 'Speed': V}
    if '其余' not in keep:
        for k in F:
            d[k] = o[k]
    return d


class Basis:
    """量“最少补哪几组”的一个底。kind='H'：人类进房那一刻，反过来塞走法的数值；kind='C'：走法自己进房那一刻，换成人类的数值。"""

    def __init__(s, E, u, kind):
        s.E, s.u, s.kind = E, u, kind
        s.F = fields(u['p'], E.ph)
        s.own = False
        if kind == 'H':
            s.sim = E.simh
        else:
            s.sim = Sim(ckpt(E.st, E.H[: E.a] + u['fr'] + E.H[E.ih + 1 : E.eh + 1], f'{E.tmp}/c{E.k}.json'))
            s.own = True
        L = [g for g in ('x', 'y', 'vx', 'vy') if comp(u['p'], g) != comp(E.ph, g)] + (['其余'] if s.F else [])
        if abs(u['clock']['TimeActive'] - E.h['clock']['TimeActive']) > 1e-4:
            L.append('时钟')
        a, b = u['p']['StateMachine.State'], E.ph['StateMachine.State']
        if kind == 'C' and a != b and b in (0, 1) and a in (0, 1, 2):
            L.append('动作')
        s.L = L
        s.extra = ['底'] if kind == 'H' and not u['same'] else []

    def close(s):
        if s.own:
            s.sim.close()

    def build(s, S, over=None, keepf=None):
        """补 S 里的组。over={g: 整数值}：把这一项改成指定值。keepf：“其余”里只补这些字段"""
        E, u = s.E, s.u
        F = s.F
        if s.kind == 'H':
            d = swap(E.ph, u['p'], S, F)
            if keepf is not None:
                for k in F:
                    if k not in keepf:
                        d[k] = u['p'][k]
            ck = None if '时钟' in S else u['clock']
            ref = ck
        else:
            d = swap(u['p'], E.ph, [g for g in GR if g not in S], F)
            if keepf is not None:
                for k in F:
                    d[k] = E.ph[k] if k in keepf else u['p'][k]
            if '动作' in S:
                d['StateMachine.State'] = E.ph['StateMachine.State']
            ck = E.h['clock'] if '时钟' in S else None
            ref = None if '时钟' in S else u['clock']
        for g, z in (over or {}).items():
            i = AX[g]
            if g in 'xy':
                d['Position'][i] = float(z)
                d['movementCounter'][i] = 0.0
            else:
                d['Speed'][i] = float(z)
        return d, ck, ref

    def test(s, L):
        return s.E.test(s.sim, L)

    def need(s, full=False, nmax=9):
        got = []
        for n in range(min(len(s.L), nmax) + 1):
            subs = [S for S in itertools.combinations(s.L, n) if not any(set(g) <= set(S) for g in got)]
            if not subs:
                break
            got += [S for S, g in zip(subs, s.test([s.build(S) for S in subs])) if g]
            if got and not full:
                break
        return [list(S) for S in got]

    def window(s, S, g):
        """g 这一项哪些整数能通（S 里别的项用人类的值，S 以外用走法的值）"""
        E, u = s.E, s.u
        i = AX[g]
        f = 'Position' if g in 'xy' else 'Speed'
        c, h = u['p'][f][i], E.ph[f][i]
        w = 8 if g in 'xy' else 24
        zs = list(range(int(min(c, h)) - w, int(max(c, h)) + w + 1))
        if len(zs) > 260:
            zs = sorted(set(range(int(h) - 60, int(h) + 61)) | {int(c)})
        return [z for z, k in zip(zs, s.test([s.build(S, {g: z}) for z in zs])) if k]

    def which(s, S):
        keep = list(s.F)
        hot = (
            'DashDir',
            'dashCooldownTimer',
            'dashAttackTimer',
            'varJumpTimer',
            'dashRefillCooldownTimer',
            'Stamina',
            'Dashes',
            'Ducking',
        )
        for k in sorted(s.F, key=lambda k: (k in hot, k)):
            t = [x for x in keep if x != k]
            if s.test([s.build(S, keepf=t)])[0]:
                keep = t
        return keep

    def gain(s, S):
        return s.E.full(s.sim, [s.build(S)[:2]], s.u['lead'])[0]['gain']


class Exit:
    def __init__(s, ch, st, H, rh, mh, k, tol, tmp):
        s.ch, s.st, s.H, s.k, s.tol, s.tmp = ch, st, H, k, tol, tmp
        s.ih, s.room, s.eh, s.th, s.teh = mh[k][0], mh[k][1], mh[k][2], mh[k][3], mh[k][4]
        s.prev = mh[k - 1][2] if k else 0
        s.end = [rh['stop'], rh['detail']]
        s.T = rh['times']
        s.F = rh['times'][-1]
        s.cut = mh[k + 2][2] + 3 if k + 2 < len(mh) and mh[k + 2][2] else None  # 截断点：后面第二次进房再过 3 帧
        s.tail = H[s.eh + 1 :] if s.eh is not None else []
        s.sim = Sim(st)
        s.err = collections.Counter()
        re = [e[0] - rh['frames'][0][0] for e in rh.get('events') or [] if e[1] == 'reenter']
        s.tolq = tol and bool(re) and (s.eh or 0) < max(re)  # 保存退出已经过去的，后文里一死就停，不用放到章末

    def q(s, fr, **k):
        d = req(fr, s.ch, **k)
        d['stop_on_death'] = not s.tolq
        return d

    def ask(s, sim, L):
        o = []
        for a in range(0, len(L), NB):
            r = sim.ask({'batch': L[a : a + NB]})
            o += r.get('results') or [{'ok': False, 'error': str(r)[:300]}] * len(L[a : a + NB])
        return o

    def loadH(s):
        s.h = state_at(s.sim, s.H, s.eh)
        s.ph = s.h['player']
        s.dwh = s.h.get('digestWorld')
        s.simh = Sim(ckpt(s.st, s.H[: s.eh + 1], f'{s.tmp}/h{s.k}.json'))
        s.ref = {}
        r = s.full(s.simh, [(None, None)])[0]
        if not (r['ok'] and r['gain'] == 0):
            raise RuntimeError(f'人类原样从进房处放不到结尾 {r}')
        s.dig0 = (
            s.ask(s.simh, [s.q(s.tail[: s.cut - s.eh], rows='last', digest=True)])[0].get('digest') if s.cut else None
        )

    def full(s, sim, L, lead=0):
        Q = []
        for d, ck in L:
            q = s.q(s.tail, rows='last', death_cause=True)
            if d:
                q['set'] = d
            if ck:
                q['set_clock'] = ck
            Q.append(q)
        o = []
        for r in s.ask(sim, Q):
            j = judge(r, s.end)
            j['gain'] = round((s.F - s.T[s.eh] - (r.get('time') or 0)) / T) + lead if j['ok'] else None
            o.append(j)
        return o

    def clockref(s, ck):
        """人类原样、只把时钟换成 ck：能不能走到结尾；截断处的摘要"""
        key = round(ck['TimeActive'], 3)
        if key not in s.ref:
            j = s.full(s.simh, [(None, ck)])[0]
            dg = None
            if s.cut:
                r = s.ask(s.simh, [dict(s.q(s.tail[: s.cut - s.eh], rows='last', digest=True), set_clock=ck)])[0]
                dg = r.get('digest') if r.get('stop') == 'done' else None
            s.ref[key] = (j, dg)
        return s.ref[key]

    def test(s, sim, L):
        """L = [(换哪些字段, 换时钟, 参照用的时钟)]。先放到截断处；活着且摘要和参照相同就用参照的结论，否则放到底"""
        if not L:
            return []
        if not s.cut:
            return [j['ok'] for j in s.full(sim, [(d, ck) for d, ck, _ in L])]
        Q = []
        for d, ck, _ in L:
            q = s.q(s.tail[: s.cut - s.eh], rows='last', digest=True)
            if d:
                q['set'] = d
            if ck:
                q['set_clock'] = ck
            Q.append(q)
        out = [False] * len(L)
        more = []
        for i, r in enumerate(s.ask(sim, Q)):
            if r.get('ok') is False or r.get('error'):
                s.err[str(r.get('error'))[:80]] += 1
                continue
            if r.get('stop') != 'done' or any(e[1] == 'death' for e in r.get('events') or []):
                continue
            rf = L[i][2]
            dg, ok = (s.dig0, True) if not rf else (s.clockref(rf)[1], s.clockref(rf)[0]['ok'])
            if dg and r.get('digest') == dg:
                out[i] = ok
            else:
                more.append(i)
        if more:
            for i, j in zip(more, s.full(sim, [L[i][:2] for i in more])):
                out[i] = j['ok']
        return out

    # ---- 找早出房的走法 ----
    def early(s, W, cap, extra=()):
        a = max(s.prev, s.ih - W)
        b = min(len(s.H), s.ih + 14)
        s.a = a
        n = s.ih - a
        sw = s.sw = Sim(ckpt(s.st, s.H[:a], f'{s.tmp}/w{s.k}.json') if a else s.st)
        hu = sw.ask(req(s.H[a:b], s.ch, stop_on_room=True))
        if not (hu['stop'] == 'room' and hu['detail'] == s.room and len(hu['frames']) == n + 1):
            raise RuntimeError(f'人类在窗口里没出房 {hu["stop"]} {hu.get("detail")} {len(hu["frames"])} {n + 1}')
        th = hu['times'][-1]
        fx, fe = hu['frames'][-1], (s.ph['Position'] if s.eh is not None else hu['frames'][-1][1:3])
        dx, dy = fe[0] - fx[1], fe[1] - fx[2]
        if s.eh is None:
            dx, dy = fx[1] - hu['frames'][-2][1], fx[2] - hu['frames'][-2][2]
        ax, sg = (1, 1 if dx > 0 else -1) if abs(dx) >= abs(dy) else (2, 1 if dy > 0 else -1)
        s.dir = ('x' if ax == 1 else 'y', sg)
        j0 = max([i for i, q in enumerate(hu['times']) if q <= th - T] or [0])
        ref = hu['frames'][j0][ax] * sg
        need = fx[ax] * sg - ref
        w0 = max(0, n - 10)

        def probe(L, dig=False):
            od = sorted(range(len(L)), key=lambda i: L[i])
            o = [None] * len(L)  # 前缀相同的放一批，模拟器只推一次公共前缀
            for i in range(0, len(od), 800):
                r = sw.ask(
                    {
                        'batch': [
                            dict(req(L[q], s.ch, stop_on_room=True, stop_on_death=True, rows=w0), digest=dig)
                            for q in od[i : i + 800]
                        ]
                    }
                )
                for q, x in zip(od[i : i + 800], r['results']):
                    st, tm = x.get('stop'), x.get('times') or []
                    z = [f for f, v in zip(x.get('frames') or [], tm) if v <= th - T and f[1] is not None]
                    pr = z[-1][ax] * sg - ref if z else None
                    key = (st, x.get('detail'), x.get('count'), x.get('digest')) if dig else None
                    if st == 'room' and x.get('detail') == s.room:
                        ld = round((th - x['time']) / T)
                        o[q] = (need * ld + 0.01 if ld >= 1 else pr, ld, x['count'], key)
                    elif st == 'done':
                        o[q] = (pr, None, None, key)
                    else:
                        o[q] = (None, None, None, key)
            return o

        E0, s.nvar = gen.search(s.H, a, b, s.ih, probe, need, cap) if n >= 2 else ([], 0)
        E = [(ld, c, nm, g) for nm, g, ld, c in E0]
        for nm, g in extra:
            q = probe([g])[0]
            if q[1] and q[1] >= 1:
                E.append((q[1], q[2], nm, g))
        s.nearly = len(E)
        s.leads = dict(collections.Counter(e[0] for e in E))
        s.other = 0
        if s.eh is None:
            return E
        E.sort(key=lambda e: e[0])
        U = {}
        trans = s.H[s.ih + 1 : s.eh + 1]
        for i in range(0, len(E), NB):
            part = E[i : i + NB]
            r = sw.ask(
                {
                    'batch': [
                        dict(
                            req(g[:c] + trans, s.ch, stop_on_death=True, rows='last'),
                            player=True,
                            clock=True,
                            digest=True,
                        )
                        for _, c, _, g in part
                    ]
                }
            )
            for (ld, c, nm, g), x in zip(part, r['results']):
                if not x.get('player') or x.get('stop') != 'done' or x.get('transitioning') or x.get('room') != s.room:
                    s.other += 1
                    continue
                key = (ld, x['digestPlayer'], x['digestWorld'])
                if key not in U:
                    U[key] = dict(
                        lead=ld, name=nm, n=c, fr=g[:c], p=x['player'], clock=x['clock'], dw=x['digestWorld'], times=1
                    )
                else:
                    U[key]['times'] += 1
        U = list(U.values())
        for i in range(0, len(U), NB):
            r = sw.ask(
                {
                    'batch': [
                        dict(req(u['fr'], s.ch, stop_on_death=True, rows='last'), player=True) for u in U[i : i + NB]
                    ]
                }
            )
            for u, x in zip(U[i : i + NB], r['results']):
                u['ex'] = x['player']
        for u in U:
            u['same'] = (
                u['dw'] == s.dwh
                and u['p']['StateMachine.State'] == s.ph['StateMachine.State']
                and u['p']['StateMachine.State'] != 2
            )
        x = sw.ask(dict(req(s.H[a : s.ih + 1], s.ch, rows='last'), player=True))
        s.hx = x['player']
        return U

    def direct(s, U):
        """真按键（从窗口起点放：走法 + 人类后文），返回能走到结尾的"""
        ok = []
        e = s.cut + 1 if s.cut else len(s.H)
        more = []  # 和 clockref 放到同一帧，摘要才对得上
        R = (
            s.ask(s.sw, [s.q(u['fr'] + s.H[s.ih + 1 : e], rows='last', digest=True, death_cause=True) for u in U])
            if s.cut
            else [None] * len(U)
        )
        for u, r in zip(U, R):
            u['direct'] = False
            if r is None:
                more.append(u)
                continue
            u['live'] = 1.0 if r.get('stop') == 'done' else (r.get('count') or 0) / max(1, len(u['fr']) + e - s.ih - 1)
            if r.get('stop') != 'done' or any(q[1] == 'death' for q in r.get('events') or []):
                u['why'] = (r.get('deathCauses') or [[None, r.get('stop'), r.get('detail'), None]])[0][1:4]
                continue
            j, dg = s.clockref(u['clock'])
            if dg and r.get('digest') == dg:
                u['direct'] = j['ok']
                u['dgain'] = u['lead'] if j['ok'] else None
                u['why'] = j.get('cause')
            else:
                more.append(u)
        t0 = (s.T[s.a - 1] if s.a else 0) - getattr(s, 'shift', 0) * T
        for u, r in zip(
            more, s.ask(s.sw, [s.q(u['fr'] + s.H[s.ih + 1 :], rows='last', death_cause=True) for u in more])
        ):
            j = judge(r, s.end)
            u['direct'] = j['ok']
            u['dgain'] = round((s.F - t0 - (r.get('time') or 0)) / T) if j['ok'] else None
            u['why'] = j.get('cause') or j.get('stop')
        return [u for u in U if u['direct']]


def gapof(E, u, S, W):
    """差几帧：位置 ÷ 每帧走的像素，横速 ÷ 10.83，竖速 ÷ 15，其他每样 3 帧"""
    t = 0
    D = {}
    for g in S:
        if g not in AX:
            t += 3
            continue
        i = AX[g]
        z = exitval(u['ex'], g)
        f = 'Position' if g in 'xy' else 'Speed'
        pe = u['p'][f][i]
        ws = W.get(g) if W.get(g) else [int(E.ph[f][i])]
        near = min(ws, key=lambda w: abs(w - z))
        d = max(0.0, abs(near - z) - 0.5)
        if pe in ws:
            d = 0.0
        elif abs(pe - z) > 0.51 or d == 0:
            d = float(min(abs(w - pe) for w in ws))  # 这一轴换房时另有规则（进房时被摆到边上、竖速被改写），用进房值
        sp = max(1.0, abs(exitval(u['ex'], 'v' + g)) / 60) if g in 'xy' else 10.83 if g == 'vx' else 15.0
        D[g] = dict(cand=z, entry=pe, human=exitval(E.ph, g), hexit=exitval(E.hx, g), ok=ws, gap=d, frames=d / sp)
        t += d / sp
    return t, D


def one(a):
    ch, st, H, k, tol, W, cap, npick, extra = a
    t0 = runsec()
    o = dict(ch=ch, k=k)
    try:
        with tempfile.TemporaryDirectory(dir='/tmp') as tmp:
            with Sim(st) as s0:
                rh = s0.ask(dict(req(H, ch), stop_on_death=not tol))
            mh = rooms(rh)
            s = Exit(ch, st, H, rh, mh, k, tol, tmp)
            o.update(
                room_from=mh[k - 1][1] if k else None,
                room=s.room,
                i=s.ih,
                e=s.eh,
                igt=s.th,
                igt_entry=s.teh,
                prev=s.prev,
                left=len(mh) - 1 - k,
            )
            if s.eh is None:
                E = s.early(W, cap, extra)
                o.update(nvar=s.nvar, nearly=len(E), leads=s.leads, nuniq=len(E), a=s.a, dir=s.dir, last=True)
                t9 = s.T[s.a - 1] if s.a else 0
                D = []
                for (ld, c, nm, g), r in zip(
                    E, s.ask(s.sw, [s.q(g[:c] + H[s.ih + 1 :], rows='last', death_cause=True) for _, c, _, g in E])
                ):
                    if judge(r, s.end)['ok']:
                        D.append(dict(lead=ld, gain=round((s.F - t9 - r['time']) / T), name=nm, n=c, fr=pack(g[:c])))
                o['ndirect'] = len(D)
                o['direct'] = sorted(D, key=lambda d: -d['gain'])[:5]
                o['sec'] = round(runsec() - t0, 1)
                s.sw.close()
                s.sim.close()
                return o
            s.loadH()
            U = s.early(W, cap, extra)
            o.update(nvar=s.nvar, nearly=s.nearly, leads=s.leads, nuniq=len(U), a=s.a, dir=s.dir)
            o['human'] = dict(
                exit=[exitval(s.hx, v) for v in AX],
                entry=[s.ph['Position'], s.ph['Speed'], s.ph['StateMachine.State'], s.ph['Dashes']],
            )
            if U:
                D = s.direct(U)
                o['ndirect'] = len(D)
                o['direct'] = [
                    dict(lead=u['lead'], gain=u.get('dgain'), name=u['name'], n=u['n'], fr=pack(u['fr'])) for u in D[:5]
                ]
                o['why'] = collections.Counter(str(u.get('why')) for u in U if not u['direct']).most_common(4)
                o['clock'] = {}
                for u in sorted(U, key=lambda u: u['lead']):
                    o['clock'].setdefault(str(u['lead']), s.clockref(u['clock'])[0]['ok'])

                def rough(u):
                    S = (
                        [g for g in AX if comp(u['p'], g) != comp(s.ph, g)]
                        + (['其余'] if fields(u['p'], s.ph) else [])
                        + ([] if u['same'] else ['底'])
                    )
                    return len(S), gapof(s, u, S, {})[0]

                C = sorted([u for u in U if not u['direct']], key=rough)
                A, B = [u for u in C if u['same']], [u for u in C if not u['same']]
                pick = A[: npick * 3] + B[:npick]
                seen = {u['lead'] for u in pick}
                for u in C:
                    if u['lead'] not in seen and len(seen) < 6:
                        pick.append(u)
                        seen.add(u['lead'])
                best = []
                for u in pick:
                    b = Basis(s, u, 'H')
                    N = b.need()
                    if not u['same']:
                        c = Basis(s, u, 'C')
                        Nc = c.need(nmax=len(N[0]) + 1 if N else 9)  # 底真的必要吗：从走法自己那一刻再量
                        if Nc:
                            b, N = c, Nc
                        else:
                            c.close()
                    for S in N:
                        best.append((len(S) + len(b.extra), gapof(s, u, S + b.extra, {})[0], S, u, b))
                best.sort(key=lambda z: (z[0], z[1]))
                R = []
                for n, g0, S, u, b in best[:npick]:
                    Wn = {g: b.window(S, g) for g in S if g in AX}
                    g1, D1 = gapof(s, u, S + b.extra, Wn)
                    r = dict(
                        lead=u['lead'],
                        groups=b.extra + S,
                        n=n,
                        frames=round(g1, 3),
                        vars=D1,
                        name=u['name'],
                        cn=u['n'],
                        fr=pack(u['fr']),
                        basis=b.kind,
                        state=[u['p']['StateMachine.State'], s.ph['StateMachine.State']],
                        entry=[u['p']['Position'], u['p']['Speed'], u['p']['Dashes']],
                        exit=[exitval(u['ex'], v) for v in AX],
                        times=u['times'],
                    )
                    if '其余' in S:
                        r['other'] = {x: [u['p'][x], s.ph[x]] for x in b.which(S)}
                    if b.extra or '动作' in S:
                        r['base'] = dict(
                            world=u['dw'] != s.dwh,
                            action=u['p']['StateMachine.State'] != s.ph['StateMachine.State']
                            or u['p']['StateMachine.State'] == 2,
                        )
                    r['gain'] = b.gain(S)
                    R.append(r)
                R.sort(key=lambda r: (r['n'], r['frames']))
                o['rows'] = R
                for *_, b in best:
                    b.close()
            if s.err:
                o['errs'] = dict(s.err)
            s.sw.close()
            s.simh.close()
            s.sim.close()
    except Exception as e:
        import traceback

        o['bad'] = repr(e)[:300]
        o['trace'] = traceback.format_exc()[-900:]
    o['sec'] = round(runsec() - t0, 1)
    return o


def line(o):
    b = (o.get('rows') or [None])[0]
    h = f"{o['k']:3d} {o.get('room_from')}->{o.get('room')} igt {o.get('igt')} 试{o.get('nvar')} 早出{o.get('nearly')} 不同{o.get('nuniq')} 直通{o.get('ndirect')} | "
    if 'bad' in o:
        return h + '坏 ' + o['bad']
    if not b:
        return h + '没有' + f" | {o['sec']}s"
    ot = ' 其余:' + ','.join(b['other']) if b.get('other') else ''
    return (
        h
        + f"早{b['lead']} 补{'+'.join(b['groups']) or '无'} 差{b['frames']}帧 "
        + ' '.join(f"{g}:{v['gap']:.3f}" for g, v in b['vars'].items())
        + ot
        + f" 快{b['gain']} | {o['sec']}s"
    )


def main():
    p = argparse.ArgumentParser()
    p.add_argument('ch')
    p.add_argument('--tag')
    p.add_argument('--plan')
    p.add_argument('--start')
    p.add_argument('--rooms')
    p.add_argument('--W', type=int, default=90)
    p.add_argument('--cap', type=int, default=24000)
    p.add_argument('--pick', type=int, default=4)
    p.add_argument('--tol', type=int, default=None)
    p.add_argument('--version', default='')
    z = p.parse_args()
    st = z.start or CH[z.ch]['start']
    H = expand(json.load(open(z.plan))['inputs']) if z.plan else human(z.ch)
    tol = z.ch in TOL if z.tol is None else bool(z.tol)
    tag = z.tag or z.ch
    with Sim(st) as s:
        r = s.ask(dict(req(H, z.ch), stop_on_death=not tol))
    m = rooms(r)
    assert tol or not any(e[1] == 'death' for e in r.get('events') or []), '人类路线中途死亡'
    ks = [k for k in range(len(m)) if (not z.rooms or (m[k - 1][1] if k else '@') in z.rooms.split(','))]
    head = dict(
        tag=tag,
        ch=z.ch,
        version=z.version,
        sha=hashlib.sha1('\n'.join(H).encode()).hexdigest()[:12],
        final=round(r['times'][-1] / T),
        end=[r['stop'], r['detail']],
        exits=len(m),
        sim=SIM,
        args=vars(z),
    )
    print(json.dumps(head, ensure_ascii=False), flush=True)
    R = []
    with ProcessPoolExecutor(int(os.environ.get('JOB_THREADS', 2))) as ex:
        for o in ex.map(one, [(z.ch, st, H, k, tol, z.W, z.cap, z.pick, ()) for k in ks]):
            R.append(o)
            print(line(o), flush=True)
            json.dump(dict(head=head, rows=R), open(f'{OUT}/table_{tag}.json', 'w'), ensure_ascii=False)


if __name__ == '__main__':
    main()
