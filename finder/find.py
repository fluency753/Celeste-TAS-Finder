"""找帧程序（一条命令）：给一份能放完的稿子，放开全部或一段，限时找更快的改法，凑在一起，从头重放核对。
用法：python3 finder/find.py 章 --out 目录 --min 分钟 [--plan 稿子.json | --tas 稿子.tas] [--start 起点.json] [--rooms 3-7,9,b-02 | --frames 起-止] [--threads 7] [--all] [--seed 0]
  稿子不给就用 data/章.json（prepare.py 从官方稿子换算来的）；--frames 是稿子展开成一帧一行以后的下标，前闭后开，只许改这一段；--all 连平时不碰的几间也搜。
断了不要紧：同一条命令再跑一遍，做过的窗口会跳过（记在 做完.jsonl，原稿和程序都没变才认）。
输出（都在 --out 里）：结果.json（原稿多快、改稿多快、改在哪、核对、花了多少）、改稿.json（能直接再喂给本程序）、改动.txt（逐处新旧按键）。
怎么找：沿稿子的路线每隔 60 帧开一个 330 帧的窗口，用轻量模型（只算人物和常见机关）在稿子路线两边十几像素（wide 那一步放宽到三四十）里大批试走法，找“某一刻和稿子晚几帧的状态几乎一样”的，
每个候选都放回完整模拟器，照抄稿子后文放到结尾才算数。只在后面被“每 3 帧查一次”的刺卡住的，记作局部省帧，最后拿来凑 3 的倍数。"""

import sys, os, argparse, time, json, glob, signal, subprocess, hashlib, itertools, collections, re

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from clk import runsec

TBEG = runsec()


def cli():
    p = argparse.ArgumentParser()
    p.add_argument('ch')
    p.add_argument('--plan')
    p.add_argument('--tas')
    p.add_argument('--line', type=int)
    p.add_argument('--start')
    p.add_argument('--rooms')
    p.add_argument('--frames')
    p.add_argument('--min', type=float, default=60)
    p.add_argument('--threads', type=int, default=7)
    p.add_argument('--out', required=True)
    p.add_argument('--all', action='store_true')
    p.add_argument('--seed', type=int, default=0)
    p.add_argument('--stages', default='win,reset,chain,cut,cross,fine,wide,near,seed')
    p.add_argument('--no-gate', action='store_true')
    p.add_argument('--no-climb', action='store_true')
    p.add_argument('--id', default='')
    p.add_argument('--数', '--count', dest='dry', action='store_true')
    p.add_argument('--own', action='store_true')
    z = p.parse_args()  # --数：只数还要做多少个任务，不搜。--own：多做 own 这一步
    S = z.stages.split(',')
    if z.own and 'own' not in S:
        S.insert(S.index('wide') + 1 if 'wide' in S else len(S), 'own')
    z.stages = ','.join(S)
    return z


ZZ = cli()
ODIR = os.path.abspath(ZZ.out)
os.environ['HT_OUT'] = ODIR + '/work'
for d in ('hits', 'scan', 'local', 'chain'):
    os.makedirs(f'{ODIR}/work/{d}', exist_ok=True)
import scan
import tasfile
from scan import *
from concurrent.futures import wait, FIRST_COMPLETED

CLSEED = tuple(
    int(x) for x in os.environ.get('CLSEED', '1,5').split(',')
)  # 接着磨用哪几个种子。以前用“第几份改好的稿子”，同一份稿子每次磨的都不一样
BASIC = ['--stride', '60', '--hor', '330', '--width', '40000', '--sec', '400', '--mout', '500', '--M', '8', '--B', '18']
FINE = [
    '--stride',
    '60',
    '--hor',
    '330',
    '--width',
    '70000',
    '--sec',
    '900',
    '--mout',
    '500',
    '--M',
    '8',
    '--B',
    '18',
    '--x',
    'cx=.25,cy=.25,cvx=2.5,cvy=3.75',
]
NEAR = [
    '--stride',
    '10',
    '--hor',
    '160',
    '--width',
    '400000',
    '--sec',
    '1200',
    '--mout',
    '900',
    '--M',
    '8',
    '--B',
    '10',
    '--x',
    'cx=.5,cy=.5,cvx=2.5,cvy=3.75,mc=3,mv=20,mcs=.8,W2=100000,tw=35',
]  # 离底稿近的短窗：每 10 帧开一个，看 160 帧，只离底稿十来像素。头 35 帧多留、名额按大格子平分，先吃亏几十帧再赚回来的走法才不会被挤掉
NEAR2 = ['200000' if q == '400000' else q for q in NEAR[:-1]] + [
    NEAR[-1].replace(',W2=100000,tw=35', '') + (',off=' + os.environ['NEAR2OFF'] if os.environ.get('NEAR2OFF') else '')
]  # 近搜第二遍：从头到尾每层 20 万。起点再错开几帧用环境变量 NEAR2OFF，量过没多找到
WIDE = [
    '--stride',
    '60',
    '--hor',
    '330',
    '--width',
    '300000',
    '--sec',
    '2400',
    '--mout',
    '900',
    '--M',
    '8',
    '--B',
    '45',
    '--x',
    'cx=.5,cy=.5,strat=1',
]  # 宽管道：离稿子远到三四十像素的走法也留，能找到一部分换走法；一个进程 0.5～1 GB

OWN = [
    '--stride',
    '60',
    '--hor',
    '330',
    '--width',
    '150000',
    '--sec',
    '2400',
    '--mout',
    '900',
    '--M',
    '8',
    '--B',
    '45',
    '--x',
    'cx=.5,cy=.5,strat=1,trk=1,trks=.6,trkb=20,trkc=48',
]  # 各自对帧的宽搜：每个状态自己记着现在相当于底稿第几帧，前面大段落后、后面才追回来的走法也留得住


def init():
    os.setpgrp()


def job(a):  # 一间房（scan）或几间连搜（chain）
    kind, args, extra = a
    t = runsec()
    if kind in ('chain', 'cut'):
        r = subprocess.run(
            ['python3', os.path.join(HERE, kind + '.py')] + args, capture_output=True, text=True, cwd=ROOT
        )
        return a, r.returncode, runsec() - t, (r.stdout or '')[-300:]
    j, o, sec = scan.scan_room(extra)
    rest()
    s = next((w for w in o if w.get('sum')), None)
    return (
        a,
        0 if s and not gone(o) else 7,
        runsec() - t,
        (
            f"窗口{s['win']} 不合{s['err']} "
            + (f"底稿横速太快跳过{s['太快']} " if s.get('太快') else '')
            + f"做成{[h[0] for h in s['hits']]}"
            if s
            else str([w.get('bad') for w in o])[:200]
        ),
    )


def load_tas(path, ch, line, st, tol):
    """任何一份 .tas：先按平时的起始行换算，放不到结尾就往前后一行一行挪着试，直到能从起点放到和人类同一个结尾"""
    src = open(path, encoding='utf-8-sig', errors='replace').read().replace('\r', '').split('\n')
    p = f'{ODIR}/原稿展开.tas'
    open(p, 'w', encoding='utf-8').write('\n'.join(tasfile.flatten(path)) + '\n')
    hd = re.search(r'(?:ChapterTime|FileTime)\D*[\d:.]+\((\d+)', '\n'.join(src))
    l0 = line or int(CH[ch]['line'])
    n = len(open(p, encoding='utf-8').read().split('\n'))
    with Sim(st) as s:
        r = play(s, expand(json.load(open(f'{DATA}/{ch}.json'))['inputs']), ch, tol, rows='last')
        end = [r['stop'], r['detail']]
        near = None
        for l in [l0] + ([x for d in range(1, 90) for x in (l0 + d, l0 - d) if 1 <= x <= n] if not line else []):
            F = tasplan(p, ch, l)
            if not F or len(F) < 60:
                continue
            y = play(s, F, ch, tol, rows='last')
            t = round((y.get('time') or 0) / T)
            if [y.get('stop'), y.get('detail')] == end:
                print(
                    f'{os.path.basename(path)}：从第 {l} 行起，{len(F)} 帧按键，计时 {t}'
                    + (f'，文件里写的是 {hd[1]}' if hd else ''),
                    flush=True,
                )
                return F
            if near is None or t > near[1]:
                near = (l, t, y.get('stop'), y.get('detail'))
    sys.exit(
        f'这份稿子放不到 {end}；最远的一次是从第 {near and near[0]} 行起，走到 {near and near[1:]}。用 --line 指定起始行，或 --start 指定起点'
    )


def play(s, fr, ch, tol, **k):
    return s.ask(dict(req(fr, ch, death_cause=True, **k), stop_on_death=not tol))


def okrun(y, base):
    return [y.get('stop'), y.get('detail')] == base['end'] and sum(
        v[1] == 'death' for v in y.get('events') or []
    ) <= base['deaths']


_BH = {}


def baseof(p):
    if p not in _BH:
        o = json.load(open(p))
        _BH[p] = expand(o['inputs'] if isinstance(o, dict) else o)
    return _BH[p]


def cutout(H, F):
    """整份 F 和原稿 H 不同的那一段：原稿下标 [a, b) 换成 w"""
    u = v = 0
    n = min(len(H), len(F))
    while u < n and H[u] == F[u]:
        u += 1
    while v < n - u and H[len(H) - 1 - v] == F[len(F) - 1 - v]:
        v += 1
    return u, len(H) - v, F[u : len(F) - v]


def piece(f, H, plan, G0):
    """搜出来的一个文件 → 相对原稿的一段替换。底稿可能是原稿，也可能是已经改过一处的稿子（接着磨）；G0：各底稿比原稿快几帧"""
    o = json.load(open(f))
    src = o.get('plan') or o.get('src') or plan
    src = src if str(src).endswith('.json') and os.path.exists(src) else plan
    B = baseof(src)
    F = expand(o['inputs']) if 'gain' in o else B[: o['a']] + expand(o['window']) + B[o['tail'] + 1 :]
    a, b, w = cutout(H, F)
    return dict(
        a=a,
        b=b,
        w=w,
        g=(o.get('gain') or o.get('lead')) + G0.get(src, 0),
        full='gain' in o,
        f=os.path.basename(f),
        k=o.get('k', o.get('j')),
    )


def pieces(H, lo, hi, plan, G0):
    """这次搜到的整章省帧和局部省帧 → 稿子下标上的一段段替换；重叠的归一处，每处每种帧数留 3 份"""
    L = []
    seen = set()
    for f in sorted(glob.glob(f'{ODIR}/work/hits/*.json') + glob.glob(f'{ODIR}/work/local/*.json')):
        try:
            q = piece(f, H, plan, G0)
        except Exception:
            continue
        k = (q['a'], q['b'], tuple(q['w']))
        if k in seen or q['a'] < lo or q['b'] > hi:
            continue
        seen.add(k)
        L.append(q)
    # 原来把前后有重叠的归成一处、每处只用一份：中间有一份跨两间的改法，就会把两边本来能一起用的连成一处，少算帧。
    # 现在一份算一处，只要互不重叠就能一起用；同一段、同样早几帧的留最短的 3 份，太多时先留整章省帧的、早得多的
    K = {}
    for o in L:
        K.setdefault((o['a'], o['b'], o['g'], o['full']), []).append(o)
    L = [o for v in K.values() for o in sorted(v, key=lambda o: len(o['w']))[:3]]
    L.sort(key=lambda o: (not o['full'], -o['g'], len(o['w'])))
    L = L[:120]
    L.sort(key=lambda o: (o['a'], o['b'], -o['g']))
    return [[o] for o in L]


def stops(ch, st, H, tol, Tm, nm, lo, hi):
    """稿子里靠连停躲刺的地方（几次暂停，中间只隔几帧）：给出整组往前往后挪、少停头一次或最后一次的写法。早 1、2 帧到这里时拍子变了，常常挪一挪就过得去"""
    X = ext.load(ch, st, H, tol, 'f')
    PZ = ext.pauses(X, Tm)
    B = []
    i = 0
    n = min(len(H), len(Tm))
    act = lambda i: i in PZ or 'P' in H[i].split(',')[1:]
    while i < n:
        if act(i):
            j = i
            while j + 1 < n and act(j + 1) and 'P' not in H[j + 1].split(',')[1:]:
                j += 1
            if 'P' in H[i].split(',')[1:] and j - i >= 5:
                B.append((i, j + 1))
            i = j + 1
        else:
            i += 1
    G = []
    for b in B:
        if G and b[0] - G[-1][-1][1] <= 5:
            G[-1].append(b)
        else:
            G.append([b])
    o = []
    for g in G:
        if len(g) < 2 or (not ZZ.all and nm(g[0][0]) in SKIP.get(ch, set())):
            continue
        a, e = g[0][0] - 3, g[-1][1] + 3
        if a < max(lo, 1) or e > min(hi, n):
            continue
        A = []
        pos = []
        k = a
        ei = 0
        while k < e:  # 拆成不停的路线和停的位置
            if ei < len(g) and k == g[ei][0]:
                pos.append((len(A), H[k : g[ei][1]]))
                k = g[ei][1]
                ei += 1
            else:
                A.append(H[k])
                k += 1
        V = []
        for d in (0, -1, 1, -2, 2, -3, 3):
            for cut in (None, 0, -1):
                if d == 0 and cut is None:
                    continue
                P = [(p + d, w) for p, w in pos]
                P = P if cut is None else P[1:] if cut == 0 else P[:-1]
                w = []
                it = dict(P)
                for k in range(len(A) + 1):
                    w += it.get(k, [])
                    if k < len(A):
                        w.append(A[k])
                V.append(
                    dict(
                        a=a,
                        b=e,
                        w=w,
                        g=0 if cut is None else len(pos[0][1] if cut == 0 else pos[-1][1]),
                        full=False,
                        f=f'停顿挪{d:+d}' + ('' if cut is None else '，少停一次'),
                        stop=1,
                    )
                )
        o.append(V)
    return o


_S = {}


def tryone(a):
    st, ch, tol, fr = a
    if 's' not in _S:
        _S['s'] = Sim(st)
    y = play(_S['s'], fr, ch, tol, rows='last')
    f0 = y['frames'][-1][0] - y['count'] + 1 if y.get('frames') else 0
    d = [v[0] - f0 for v in y.get('events') or [] if v[1] == 'death']
    return y.get('stop'), y.get('detail'), len(d), d[-1] if d else None, y.get('time') or 0, y.get('count') or 0


def combine(ex, ch, st, tol, H, G, base, tend):
    """从前往后一处一处加：同样早几帧的只留两份；活得到下一处开头的才留着；最后取放到结尾、最快的"""
    S = [dict(q=[], lead=0)]
    best = (0, [], H)
    n = 0

    def build(q):
        fr = []
        at = 0
        for o in q:
            fr += H[at : o['a']] + o['w']
            at = o['b']
        return fr + H[at:]

    for k, g in enumerate(G):
        C = []
        for s in S:
            for o in g:
                if s['q'] and s['q'][-1]['b'] > o['a'] or (o.get('stop') and not s['q']):
                    continue
                C.append(s['q'] + [o])
        F = [build(q) for q in C]
        R = list(ex.map(tryone, [(st, ch, tol, f) for f in F]))
        n += len(R)
        nx = {}
        at = G[k + 1][0]['a'] if k + 1 < len(G) else 10**9
        if g[0].get('stop') or k:  # 不改这一处、前面那些还活不活得到下一处
            S = [s for s in S if not s['q'] or s['dd'] > at]  # dd：死在底稿的第几帧（放过的时候就记下了，不用再放一遍）
        for s in S:
            nx.setdefault(s['lead'], []).append(s)
        for q, f, (sp, dt, nd, ld, tm, cnt) in zip(C, F, R):
            ok = [sp, dt] == base['end'] and nd <= base['deaths']
            if ok:
                gn = round((base['time'] - tm) / T)
                if gn > best[0]:
                    best = (gn, q, f)
            sh = sum(len(o['w']) - (o['b'] - o['a']) for o in q)
            if ok or (nd > base['deaths'] and ld is not None and ld - sh > at):
                nx.setdefault(sum(o['g'] for o in q), []).append(
                    dict(q=q, lead=sum(o['g'] for o in q), ok=ok, dd=10**9 if ok else ld - sh)
                )
        L = sorted(nx, reverse=True)
        L = [l for l in L if l <= 8][:9] + [l for l in L if l > 8][
            :4
        ]  # 少停一次会一下子早十来帧，多半走不远，不能把早一两帧的挤掉

        def few(v, m):  # 同样早几帧的，最后一处结束得越早越好接后面的：各种结束位置留 m 份
            o = []
            e9 = set()
            for y in sorted(v, key=lambda y: y['q'][-1]['b'] if y['q'] else 0):
                e = y['q'][-1]['b'] if y['q'] else 0
                if e not in e9:
                    e9.add(e)
                    o.append(y)
                if len(o) >= m:
                    break
            return o

        S = [
            x
            for l in L
            for x in few([y for y in nx[l] if y.get('ok') or not y['q']], 3)
            + few([y for y in nx[l] if y['q'] and not y.get('ok')], 2)
        ][:36]
        if not any(not x['q'] for x in S):
            S.append(dict(q=[], lead=0))
        if runsec() > tend:
            break
    return best, n


def pick_rooms(want, names):
    """--rooms 写的是哪几间。数字和“起-止”是第几次进房，从 0 数；别的当房名，同一间进过几次就都算上。有对不上的就停下，不悄悄跳过"""
    out, bad = [], []
    for r in filter(None, (x.strip() for x in want.split(','))):
        m = re.fullmatch(r'(\d+)(?:-(\d+))?', r)
        got = range(int(m[1]), int(m[2] or m[1]) + 1) if m else [j for j, name in enumerate(names) if name == r]
        if not got or max(got) >= len(names):
            bad.append(r)
        out += got
    if bad:
        have = '，'.join(f'{j} {name}' for j, name in enumerate(names))
        sys.exit(f'--rooms 里这几项对不上：{"，".join(bad)}。能写第几间或者房名，这份稿子有：{have}')
    return out


def main():
    ch = ZZ.ch
    st = os.path.abspath(ZZ.start) if ZZ.start else CH[ch]['start']
    tol = ch in TOL
    if ZZ.tas:
        H = load_tas(os.path.abspath(ZZ.tas), ch, ZZ.line, st, tol)
    else:
        o = json.load(open(ZZ.plan or f'{DATA}/{ch}.json'))
        H = expand(o['inputs'] if isinstance(o, dict) else o)
    CH[ch]['start'] = st
    plan = f'{ODIR}/原稿.json'
    json.dump(dict(input_format='celeste_ai', inputs=pack(H)), open(plan, 'w'))
    end = TBEG + ZZ.min * 60
    with Sim(st) as s:
        rh = play(s, H, ch, tol)
    rest()  # 母进程放完底稿，手里的也关掉
    mh = rooms(rh)
    Tm = rh['times']
    base = dict(end=[rh['stop'], rh['detail']], deaths=sum(v[1] == 'death' for v in rh['events']), time=rh['time'])
    lo, hi = map(int, ZZ.frames.split('-')) if ZZ.frames else (0, len(H))
    r0 = first_room(st)
    nm = lambda j: mh[j - 1][1] if j else r0
    if not rh['times'] or (rh['stop'] in ('death', 'error')):
        sys.exit(f'这份稿子自己就放不完：{base}')
    print(
        f"原稿 {ch}：{round(rh['time'] / T)} 帧，停在 {base['end']}，死 {base['deaths']} 次，{len(mh) + 1} 间；许改第 {lo}～{hi} 帧；预算 {ZZ.min} 分钟 × {ZZ.threads} 线程",
        flush=True,
    )
    J = pick_rooms(ZZ.rooms, [nm(j) for j in range(len(mh) + 1)]) if ZZ.rooms else list(range(len(mh) + 1))
    last = lambda j: mh[j][0] if j < len(mh) else len(H)
    span = lambda j: (mh[j - 1][2] + 1 if j else 0, last(j))
    J = [
        j
        for j in J
        if (j == 0 or mh[j - 1][2] is not None)
        and span(j)[1] > lo
        and span(j)[0] < hi
        and (ZZ.all or nm(j) not in SKIP.get(ch, set()))
    ]
    ig = lambda j: (Tm[min(span(j)[1], len(Tm)) - 1] - (Tm[span(j)[0] - 1] if j else 0)) / T
    cpu = [0.0]
    done = collections.Counter()
    log = open(f'{ODIR}/过程.txt', 'a')

    def ns(args, seed, pl=plan, sh=0):
        a = [ch, '--plan', pl, '--tag', 'f', '--lo', str(lo), '--hi', str(hi + sh)] + args
        if seed:
            a += ['--x', ((args[args.index('--x') + 1] + ',') if '--x' in args else '') + f'seed={seed}']
        return scan.parser().parse_args(a)

    def chunks(n):  # 一间房切成几截分头搜：到时间也能留下已经搜完的
        o = []
        for j in J:
            a = span(j)[0]
            g0, g1 = (round((Tm[a - 1] if a else 0) / T), round(Tm[min(span(j)[1], len(Tm)) - 1] / T))
            x0, x1 = max(g0, round((Tm[lo - 1] if lo else 0) / T)), min(g1, round(Tm[min(hi, len(Tm)) - 1] / T))
            for g in range(g0, g1 + 1, n):
                if g + n > x0 and g < x1:
                    o.append((j, ['--igt', f'{g}-{g + n - 1}']))
        return o

    val = {}
    GT = []  # 先问这里早 1 帧值不值钱：值钱的窗口先搜
    if not ZZ.no_gate and not ZZ.dry and ig(J[-1]) + sum(ig(j) for j in J[:-1]) > 400:
        import gate

        GT = gate.gate(
            ch,
            H,
            st,
            tol,
            step=45,
            Ls=(1, 3),
            threads=ZZ.threads,
            lo=max(lo, span(min(J))[0]),
            hi=min(hi, span(max(J))[1]),
        )
        for g in GT:
            val[g['计时']] = 1.0 if g['早'][1].get('留住') == 1 else 0.35 if g['早'][3].get('留住') == 3 else 0.0
        print(
            f"[{round(runsec() - TBEG)}s] 早 1 帧留得住的 {sum(v == 1 for v in val.values())}/{len(val)} 处，只有凑满 3 帧才留得住的 {sum(v == .35 for v in val.values())} 处",
            flush=True,
        )

    def worth(j, c):
        g = int(c[1].split('-')[0]) if c else round((Tm[span(j)[0] - 1] if j else 0) / T)
        q = [v for t, v in val.items() if g + 30 <= t <= g + 420]
        return max(q) if q else (0.5 if val else 1.0)

    room = lambda i: nm(
        max([j for j in range(len(mh) + 1) if (j == 0 or mh[j - 1][2] is not None) and span(j)[0] <= i] or [0])
    )
    # 261～400 帧的房间以前只搜前 260 帧、从来搜不到出房：写在任务名里，旧的记录就不认了
    # 最后那次换房人没真进去的（3A 就是），没有进房那一帧，量不了，跳过
    entered = lambda q: q <= len(mh) and (q == 0 or mh[q - 1][2] is not None)
    lg = lambda j, n=0: ['--long', '400'] if any(entered(q) and 260 < ig(q) <= 400 for q in (j + n, j + 1)) else []
    stages = []
    for k in ZZ.stages.split(','):
        if k == 'win':
            stages.append(
                (
                    k,
                    [
                        ('scan', None, (ch, st, H, j, tol, plan, ns(BASIC + c, ZZ.seed)))
                        for j, c in sorted(chunks(180), key=lambda x: -worth(*x))
                    ],
                )
            )
        elif k == 'reset':
            R = [
                j
                for j in J
                if any(
                    rh['frames'][i][5] in ('Attract', 'Boost', 'Launch')
                    for i in range(span(j)[0], min(span(j)[1], len(rh['frames'])))
                    if len(rh['frames'][i]) > 5
                )
            ]
            stages.append(
                (
                    k,
                    [
                        (
                            'scan',
                            None,
                            (
                                ch,
                                st,
                                H,
                                j,
                                tol,
                                plan,
                                ns(
                                    [
                                        '--resets',
                                        '1',
                                        '--hor',
                                        '330',
                                        '--width',
                                        '40000',
                                        '--sec',
                                        '400',
                                        '--mout',
                                        '500',
                                        '--M',
                                        '20',
                                        '--B',
                                        '18',
                                    ],
                                    ZZ.seed,
                                ),
                            ),
                        )
                        for j in R
                    ],
                )
            )
        elif k == 'chain':  # 连着两三间搜：这间不早，但出房状态更好，下一间才变早
            stages.append(
                (
                    k,
                    [
                        (
                            'chain',
                            [
                                ch,
                                f'{j}-{min(j + 1, len(mh))}',
                                '--plan',
                                plan,
                                '--tag',
                                f'c{j}',
                                '--sec',
                                '300',
                                '--total',
                                '1500',
                            ]
                            + lg(j),
                            None,
                        )
                        for j in sorted(J, key=lambda j: -worth(j, None))
                        if ig(j) <= 400 and span(j)[0] >= lo and span(j)[1] <= hi
                    ],
                )
            )
        elif k == 'cut':  # 早碰到剧情触发也算（cut.py 开头有说明）
            import touch

            stages.append(
                (
                    k,
                    [
                        (
                            'cut',
                            [ch, str(t['n']), '--plan', plan, '--tag', f"k{t['n']}", '--lo', str(lo), '--hi', str(hi)],
                            None,
                        )
                        for t in touch.touches(ch, st, H, rh, mh)
                        if t['cond'] and t['j'] in J and lo < t['i'] < hi
                    ],
                )
            )
        elif (
            k == 'cross'
        ):  # 跨房窗口：从出房前 260、150、70 帧起搜，搜到下一间并回来（长房靠出房那一段，光从进房起搜够不着）
            stages.append(
                (
                    k,
                    [
                        (
                            'chain',
                            [
                                ch,
                                f'{j}-{min(j + 1, len(mh))}',
                                '--plan',
                                plan,
                                '--tag',
                                f'x{j}',
                                '--sec',
                                '300',
                                '--total',
                                '1500',
                                '--width',
                                '40000',
                                '--frm',
                                str(f),
                            ]
                            + lg(j, 1),
                            None,
                        )
                        for j in sorted((j for j in J if j < len(mh)), key=lambda j: -worth(j, None))
                        for f, n0 in ((260, 260), (150, 190), (70, 110))
                        if ig(j) > n0 and span(j)[0] >= lo and span(j)[1] <= hi
                    ],
                )
            )
        elif k == 'fine':
            stages.append(
                (
                    k,
                    [
                        ('scan', None, (ch, st, H, j, tol, plan, ns(FINE + c, ZZ.seed)))
                        for j, c in sorted(chunks(120), key=lambda x: -worth(*x))
                    ],
                )
            )
        elif k == 'near':
            stages.append(
                (
                    k,
                    [
                        ('scan', None, (ch, st, H, j, tol, plan, ns(NEAR + c, ZZ.seed)))
                        for j, c in sorted(chunks(60), key=lambda x: -worth(*x))
                    ],
                )
            )
        elif k == 'near2':
            stages.append(
                (
                    k,
                    [
                        ('scan', None, (ch, st, H, j, tol, plan, ns(NEAR2 + c, ZZ.seed)))
                        for j, c in sorted(chunks(60), key=lambda x: -worth(*x))
                    ],
                )
            )  # 近搜第二遍：换个宽度分法
        elif k == 'wide':
            stages.append(
                (
                    k,
                    [
                        ('scan', None, (ch, st, H, j, tol, plan, ns(WIDE + c, ZZ.seed)))
                        for j, c in sorted(chunks(120), key=lambda x: -worth(*x))
                    ],
                )
            )
        elif k == 'own':
            stages.append(
                (
                    k,
                    [
                        ('scan', None, (ch, st, H, j, tol, plan, ns(OWN + c, ZZ.seed)))
                        for j, c in sorted(chunks(120), key=lambda x: -worth(*x))
                    ],
                )
            )
        elif k == 'seed':
            stages.append(
                (
                    k,
                    [
                        ('scan', None, (ch, st, H, j, tol, plan, ns(BASIC + c, ZZ.seed + 1 + n)))
                        for n in range(6)
                        for j, c in sorted(chunks(180), key=lambda x: -worth(*x))
                        if worth(j, c) > 0
                    ],
                )
            )
    PH = lambda d, fp: hashlib.sha256(
        '\n'.join(H).encode()
        + b''.join(
            open(os.path.join(d, f), 'rb').read()
            for f in ('scan.py', 'chain.py', 'ext.py', 'cas.py', 'osh.py', 'cut.py', 'touch.py', 'joint.py')
        )
        + open(fp, 'rb').read()
    ).hexdigest()[:16]
    ver = PH(HERE, scan.FP)
    DF = f'{ODIR}/做完.jsonl'
    old9 = set()
    OV = {}
    SAME = {}  # SAME：输出和这一版相同的旧版本，做过的窗口照认；等价.json 里“除了”那一类窗口不认，要重做
    for q9 in json.load(open(f'{HERE}/等价.json')) if os.path.exists(f'{HERE}/等价.json') else []:
        try:
            SAME[PH(q9['目录'], q9['程序'])] = q9.get('除了')
        except OSError:
            print('等价.json 里的旧版本读不到：', q9, flush=True)
    import bisect

    KY = [i for i, x in enumerate(H) if any(y == 'P' or y.startswith('A:') for y in x.split(',')[1:])]
    at9 = lambda g: bisect.bisect_left(Tm, g * T)  # 推摇杆、按暂停的那几帧

    def touched(a):  # 这个任务的走法会不会经过摇杆、暂停那几帧
        if a[0] == 'cut':
            return True  # 跳过剧情要按暂停
        if a[0] == 'chain':
            j0, j1 = (int(x) for x in (a[1][1].split('-') + a[1][1].split('-'))[:2])
            f = int(a[1][a[1].index('--frm') + 1]) if '--frm' in a[1] else 0
            x0, x1 = span(j0)[0], last(min(j1, len(mh)))
            x0 = max(x0, at9(Tm[min(span(j0)[1], len(Tm) - 1)] / T - f - 5)) if f else x0
        else:
            n9 = a[2][6]
            x0, x1 = span(a[2][3])
            if n9.igt:
                g0, g1 = map(int, n9.igt.split('-'))
                x0, x1 = max(x0, at9(g0 - 5)), min(x1, at9(g1 + 345))
        k9 = bisect.bisect_left(KY, x0)
        return k9 < len(KY) and KY[k9] <= x1

    def did(k9, a):
        return ver in OV.get(k9, ()) or any(
            v in SAME and not (SAME[v] == '摇杆暂停' and touched(a)) for v in OV.get(k9, ())
        )

    def key(k, a):  # 一个任务的名字：第几步、哪间、哪一截、种子和格子
        if a[0] in ('chain', 'cut'):
            return k + ' ' + ' '.join(x for x in a[1] if not str(x).endswith('.json'))
        n9 = a[2][6]
        b9 = os.path.basename(n9.plan)
        return f"{k} {a[2][3]} {n9.igt} {n9.resets} {n9.width} {n9.x}" + ('' if b9 == '原稿.json' else ' ' + b9)

    if os.path.exists(DF):  # 同一份原稿、同一版程序的才认
        for l in open(DF):
            try:
                v9, k9 = json.loads(l)
            except Exception:
                continue
            if v9 == ver or v9 in SAME:
                old9.add(k9)
                OV.setdefault(k9, set()).add(v9)
        n0 = sum(len(L) for _, L in stages)
        stages = [(k, [a for a in L if not did(key(k, a), a)]) for k, L in stages]
        print(f'接着上次：{n0} 个任务里 {n0 - sum(len(L) for _, L in stages)} 个做过了，跳过', flush=True)
    if ZZ.dry:
        print(
            '只数不搜：还要做 '
            + '，'.join(f'{k} {len(L)}（其中经过摇杆或暂停的 {sum(touched(a) for a in L)}）' for k, L in stages),
            flush=True,
        )
        return
    DO = open(DF, 'a')
    print(
        f'要做 {sum(len(L) for _, L in stages) + len(old9)} 个任务：' + '，'.join(f'{k} {len(L)}' for k, L in stages),
        flush=True,
    )
    Q = collections.deque((k, a) for k, L in stages for a in L if k == 'win')
    Q2 = collections.deque((k, a) for k, L in stages for a in L if k != 'win')
    QC = collections.deque()
    turn = [0]
    keep = max(60, min(600, ZZ.min * 60 * 0.12))
    ex = ProcessPoolExecutor(ZZ.threads, initializer=init)
    run = {}
    G0 = {plan: 0}
    old = set()
    G0.update(json.load(open(f'{ODIR}/work/G0.json')) if old9 and os.path.exists(f'{ODIR}/work/G0.json') else {})
    TOPS = []
    ms = Sim(st)
    GP = {}
    RG = {}
    FOUND = set()  # GP：每份新底稿 → 还没做完的任务、下一个种子的任务；FOUND：从哪几份底稿出发又找到更快的

    def climb():  # 刚搜出整章省帧的：拿改好的稿子当新底稿，在这一处附近接着磨
        for f in sorted(set(glob.glob(f'{ODIR}/work/hits/*.json')) - old):
            old.add(f)
            try:
                FOUND.add(json.load(open(f)).get('plan'))
                q = piece(f, H, plan, G0)
            except Exception:
                continue
            if q['a'] < lo or q['b'] > hi or q['b'] - q['a'] > 1500:
                continue
            same = [x for x in TOPS if x['a'] < q['b'] and q['a'] < x['b']]
            if any(x['g'] >= q['g'] for x in same):
                continue  # 同一处已经有一样快的底稿了
            TOPS.append(q)
            F = H[: q['a']] + q['w'] + H[q['b'] :]
            y = play(ms, F, ch, tol)
            if not okrun(y, base):
                continue
            pl = f"{ODIR}/work/底稿{len(TOPS)}_{q['g']}_{hashlib.sha1(chr(10).join(F).encode()).hexdigest()[:8]}.json"
            json.dump(dict(input_format='celeste_ai', inputs=pack(F)), open(pl, 'w'))
            G0[pl] = q['g']
            RG[pl] = (q['a'], q['b'])
            json.dump({k: v for k, v in G0.items() if k != plan}, open(f'{ODIR}/work/G0.json', 'w'), ensure_ascii=False)
            m2, t2 = rooms(y), y['times']
            e2 = q['a'] + len(q['w'])
            for j in range(len(m2) + 1):
                a0 = m2[j - 1][2] + 1 if j and m2[j - 1][2] is not None else 0
                b0 = m2[j][0] if j < len(m2) else len(F)
                if (
                    b0 <= q['a'] - 60
                    or a0 >= e2 + 30
                    or (not ZZ.all and (m2[j - 1][1] if j else r0) in SKIP.get(ch, set()))
                ):
                    continue
                tt = lambda i: round((t2[min(max(i, 0), len(t2)) - 1] if i > 0 else 0) / T)
                g0, g1 = max(tt(a0), tt(q['a']) - 300), min(tt(b0), tt(e2) + 30)
                for g in range(g0, g1 + 1, 120):
                    for n9, sd9 in enumerate(CLSEED):
                        if n9 and g >= tt(q['a']):
                            continue  # 从改动里面、后面开始的窗口，几个种子找到的一样，只磨第一个
                        x9 = (
                            'scan',
                            None,
                            (
                                ch,
                                st,
                                F,
                                j,
                                tol,
                                pl,
                                ns(BASIC + ['--igt', f'{g}-{min(g + 119, g1)}'], ZZ.seed + sd9, pl, len(F) - len(H)),
                            ),
                        )
                        if not did(key('climb', x9), x9):
                            GP.setdefault(pl, {}).setdefault(n9, []).append(('climb', x9))
            print(f"[{round(runsec() - TBEG)}s] {room(q['a'])} 比原稿快 {q['g']} 帧，换成新底稿接着磨", flush=True)
        if Q or any(k == 'win' for k, _ in run.values()):
            return  # 头一遍还没搜完，好几份底稿还没比出高下
        for (
            pl,
            g,
        ) in (
            GP.items()
        ):  # 每份新底稿先磨第一个种子；做完了、从它出发又没找到更快的，再磨下一个。同一处已经有更快的底稿了，慢的那份就不磨了
            if '在做' not in g and any(
                G0[p2] > G0[pl] and a2 < RG[pl][1] and RG[pl][0] < b2 for p2, (a2, b2) in RG.items()
            ):
                g.clear()
                continue
            if any(id(x) in {id(z) for z in g.get('在做', [])} for x in [*QC, *run.values()]):
                continue
            n9 = min((n for n in g if n != '在做'), default=None)
            if n9 is None or n9 > 0 and pl in FOUND:
                continue
            g['在做'] = g.pop(n9)
            QC.extend(g['在做'])

    def take():  # 先把每个窗口都搜一遍，再“接着磨”和别的搜法轮着来
        turn[0] ^= 1
        q = Q or (QC if QC and (turn[0] or not Q2) else Q2)
        return q.popleft()

    while Q or QC or Q2 or run:
        while (Q or QC or Q2) and len(run) < ZZ.threads and runsec() < end - keep:
            x = take()
            run[ex.submit(job, x[1])] = x
        if runsec() >= end - keep:
            break
        d, _ = wait(list(run), timeout=5, return_when=FIRST_COMPLETED)
        for f in d:
            k, a = run.pop(f)
            done[k] += 1
            try:
                _, rc, sec, txt = f.result()
            except Exception as x:
                rc, sec, txt = 9, 0, repr(x)[:200]
            if rc == 0:
                DO.write(json.dumps([ver, key(k, a)], ensure_ascii=False) + '\n')
                DO.flush()
            else:
                done['没做成'] += 1
            cpu[0] += sec
            w = a[1][1] if a[0] in ('chain', 'cut') else f'{a[2][3]} {nm(a[2][3])}'
            print(
                f'[{round(runsec() - TBEG)}s] {k} {w} {txt.strip().splitlines()[-1][:160] if txt.strip() else ""} | {sec:.0f}s',
                file=log,
                flush=True,
            )
        if d and not ZZ.no_climb:
            climb()
    cut = len(run)
    pids = list((ex._processes or {}).keys())
    ex.shutdown(wait=False, cancel_futures=True)
    if cut:
        for q in pids:
            try:
                os.killpg(q, signal.SIGKILL)
            except OSError:
                pass
    G = pieces(H, lo, hi, plan, G0)
    ex2 = ProcessPoolExecutor(ZZ.threads)
    SG = stops(ch, st, H, tol, Tm, room, lo, hi) if any(not x[0]['full'] or 1 for x in G) else []
    GG = sorted(
        G + [v for v in SG if not any(o['a'] < v[0]['b'] and v[0]['a'] < o['b'] for x in G for o in x)],
        key=lambda x: x[0]['a'],
    )
    (g, q, F), n = combine(ex2, ch, st, tol, H, GG, base, end + 180)
    ex2.shutdown()
    with Sim(st) as s:
        y = play(s, F, ch, tol)
    en = lambda r: [v[2] for v in r['events'] if v[1] == 'entered']
    chk = dict(
        结尾相同=[y['stop'], y['detail']] == base['end'],
        死亡=[base['deaths'], sum(v[1] == 'death' for v in y['events'])],
        换房顺序相同=en(rh) == en(y),
        快几帧=round((rh['time'] - y['time']) / T),
    )
    rows = [
        dict(
            房间=room(o['a']),
            原稿下标=[o['a'], o['b']],
            早几帧=o['g'],
            局部=not o['full'],
            旧按键=pack(H[o['a'] : o['b']]),
            新按键=pack(o['w']),
            来自=o['f'],
        )
        for o in q
    ]
    json.dump(dict(input_format='celeste_ai', ch=ch, inputs=pack(F)), open(f'{ODIR}/改稿.json', 'w'))
    res = dict(
        题号=ZZ.id or ch,
        章=ch,
        起点=os.path.basename(st),
        原稿计时=round(rh['time'] / T),
        改稿计时=round(y['time'] / T),
        快=chk['快几帧'],
        核对=chk,
        改动=rows,
        找到的各处=[
            [dict(下标=[o['a'], o['b']], 房间=room(o['a']), 早=o['g'], 局部=not o['full']) for o in x[:1]] for x in G
        ],
        早一帧值钱=[[g['计时'], g['房间'], *(g['早'][L].get('留住') == L for L in (1, 3))] for g in GT],
        许改=[lo, hi],
        预算分钟=ZZ.min,
        线程=ZZ.threads,
        实际分钟=round((runsec() - TBEG) / 60, 1),
        CPU秒=round(cpu[0]),
        做完的任务=dict(done),
        到时间没做完的=cut + len(Q) + len(QC) + len(Q2),
        凑的次数=n,
        程序=os.path.basename(scan.FP),
        原稿sha256=hashlib.sha256('\n'.join(H).encode()).hexdigest(),
        改稿sha256=hashlib.sha256('\n'.join(F).encode()).hexdigest(),
    )
    json.dump(res, open(f'{ODIR}/结果.json', 'w'), ensure_ascii=False, indent=1)
    open(f'{ODIR}/改动.txt', 'w').write(
        '\n'.join(
            f"{r['房间']} 原稿第 {r['原稿下标'][0]}～{r['原稿下标'][1]} 帧，早 {r['早几帧']} 帧\n  旧：{' '.join(r['旧按键'])}\n  新：{' '.join(r['新按键'])}"
            for r in rows
        )
        + '\n'
    )
    print(
        f"结果：{res['原稿计时']} → {res['改稿计时']}，快 {res['快']} 帧；核对 {chk}；{len(G)} 处找到东西，用了 {len(q)} 处；{res['实际分钟']} 分钟，做完 {dict(done)}，没做完 {res['到时间没做完的']}",
        flush=True,
    )


if __name__ == '__main__':
    main()
