"""先问早 1 帧值不值钱：沿稿子的路线每隔几十帧取一个点，让世界停在 L 帧以前、人物直接放到这一刻的状态（等于“这里已经早了 L 帧、别的都一样”），
照抄后文放到结尾，看这 L 帧留不留得住；留不住就记下死在哪、被什么拦住。用法：python3 finder/gate.py 章 [--plan 稿子.json] [--step 30] [--L 1,2,3] [--threads 6]
"""

import sys, os, argparse

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from core import *
from concurrent.futures import ProcessPoolExecutor

GD = os.environ.get('HT_OUT', WORK) + '/gate'
_g = {}


def one(a):
    ch, st, tol, end, nd, Tend, H, i, L, pl, ti = a
    if 'bad' not in _g:
        _g['bad'] = set()
        _g['tmp'] = f'/tmp/gate_{os.getpid()}.json'
    try:
        with Sim(ckpt(st, H[: i - L], _g['tmp'])) as s:
            for _ in range(80):
                r = s.ask(
                    dict(
                        req(H[i:], ch, death_cause=True, rows='last'),
                        stop_on_death=not tol,
                        set={k: v for k, v in pl.items() if k not in _g['bad']},
                    )
                )
                if r.get('ok') is False or 'error' in r:
                    m = re.search(r'(?:不能改写|没有) (\S+?)(?:（| 这个字段|$)', str(r.get('error'))) or re.search(
                        r'set：(\w+)', str(r.get('error'))
                    )
                    if not m:
                        return i, L, dict(错=str(r.get('error'))[:120])
                    _g['bad'].add(m[1])
                    continue
                break
        f0 = r['frames'][-1][0] - r['count'] + 1
        d = [v[0] - f0 for v in r['events'] if v[1] == 'death']
        g = round((Tend - ti - r['time']) / T)
        if [r['stop'], r['detail']] == end and len(d) <= nd:
            return i, L, dict(留住=g)
        c = (r.get('deathCauses') or [[None, None, None, None]])[0][1:]
        room = [v[2] for v in r['events'] if v[1] == 'entered' and (not d or v[0] - f0 <= d[0])]
        return (
            i,
            L,
            dict(死在=i + d[0] if d else None, 几间后=len(room), 房间=room[-1] if room else None, 死因=c, 停=r['stop']),
        )
    except Exception as x:
        return i, L, dict(错=repr(x)[:150])


def gate(ch, H, st, tol, step=30, Ls=(1, 2, 3), threads=6, lo=0, hi=1 << 30, pool=None):
    """同一份稿子、同一个起点、同一个模拟器，同样的问法只问一次，记在 work/ext/ 里：断了接着跑、换个输出目录跑都不用重问"""
    q = [[os.path.getsize(p), int(os.path.getmtime(p))] for p in (SIM, st)]
    k = hashlib.sha1(json.dumps([ch, pack(H), bool(tol), step, list(Ls), lo, min(hi, len(H)), q]).encode()).hexdigest()[
        :16
    ]
    p = f"{os.environ.get('EXTD', WORK + '/ext')}/gate_{ch}_{k}.json"
    try:
        return [dict(g, 早={int(L): v for L, v in g['早'].items()}) for g in json.load(open(p))]
    except Exception:
        pass
    o = ask(ch, H, st, tol, step, Ls, threads, lo, hi, pool)
    if not any('错' in v for g in o for v in g['早'].values()):
        try:
            t = f'{p}.{os.getpid()}'
            json.dump(o, open(t, 'w'), ensure_ascii=False)
            os.replace(t, p)
        except OSError:
            pass
    return o


def ask(ch, H, st, tol, step, Ls, threads, lo, hi, pool):
    with Sim(st) as s:
        r = s.ask(dict(req(H, ch), stop_on_death=not tol))
        F, Tm = r['frames'], r['times']
        mh = rooms(r)
        end = [r['stop'], r['detail']]
        nd = sum(v[1] == 'death' for v in r['events'])
        P = []
        last = -(10**9)
        M = max(Ls)
        for i in range(M + 2, min(len(H), len(F)) - 5):
            if not lo <= i < hi or Tm[i - 1] - last < step * T:
                continue
            w = range(i - M - 1, i + 1)
            if any(m[0] - 1 <= i and (m[2] is None or i - M - 1 <= m[2] + 1) for m in mh):
                continue  # 换房途中不算
            if (
                any(
                    len(F[k]) < 6 or F[k][5] != F[i][5] or F[k][5] not in ('Normal', 'Climb', 'StarFly', 'Swim')
                    for k in w
                )
                or any(H[k] != H[i - 1] for k in range(i - M - 1, i))
                or any(Tm[k] - Tm[k - 1] != T for k in w)
            ):
                continue
            P.append(i)
            last = Tm[i - 1]
        R = s.ask(
            {
                'batch': [
                    dict(
                        inputs=pack(H[:i]),
                        stop_on_death=False,
                        stop_on_room=False,
                        stop_on_cutscene=False,
                        rows='last',
                        player=True,
                    )
                    for i in P
                ]
            }
        )['results']
    J = [
        (ch, st, tol, end, nd, Tm[-1], H, i, L, x['player'], Tm[i - L - 1])
        for i, x in zip(P, R)
        if x.get('player')
        for L in Ls
    ]
    O = {}
    ex = pool or ProcessPoolExecutor(threads)
    for i, L, v in ex.map(one, J, chunksize=4):
        O.setdefault(i, {})[L] = v
    if not pool:
        ex.shutdown()
    en = [(0, first_room(st))] + [(m[2], m[1]) for m in mh if m[2] is not None]
    return [
        dict(
            下标=i,
            计时=round(Tm[i - 1] / T),
            房间=[n for k, n in en if k <= i][-1],
            间=sum(k <= i for k, n in en) - 1,
            早=O[i],
        )
        for i in sorted(O)
    ]


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('ch')
    p.add_argument('--plan')
    p.add_argument('--step', type=int, default=30)
    p.add_argument('--L', default='1,2,3')
    p.add_argument('--threads', type=int, default=int(os.environ.get('JOB_THREADS', 1)))
    z = p.parse_args()
    H = expand(json.load(open(z.plan or f'{DATA}/{z.ch}.json'))['inputs'])
    Ls = tuple(map(int, z.L.split(',')))
    G = gate(z.ch, H, CH[z.ch]['start'], z.ch in TOL, z.step, Ls, z.threads)
    os.makedirs(GD, exist_ok=True)
    json.dump(G, open(f'{GD}/{z.ch}.json', 'w'), ensure_ascii=False)
    ok = lambda v, L: v.get('留住') == L
    print(z.ch, '点', len(G), {f'早{L}帧留得住': sum(ok(g['早'][L], L) for g in G) for L in Ls})
    last = None
    for g in G:
        k = (
            g['房间'],
            tuple(
                (
                    '留住'
                    if ok(g['早'][L], L)
                    else str(
                        (
                            g['早'][L].get('房间'),
                            (g['早'][L].get('死因') or [None])[1:3],
                            g['早'][L].get('停'),
                            g['早'][L].get('错'),
                            g['早'][L].get('留住'),
                        )
                    )
                )
                for L in Ls
            ),
        )
        if k != last:
            print(g['间'], g['房间'], '计时', g['计时'], k[1])
        last = k
