"""早碰到剧情触发也算：底稿碰到剧情的地方（走进触发框、越过某个人、星星跳跃到顶、碰到水晶之心……），不要求和底稿一样的位置、速度，只要更早碰到。
碰到以后照抄底稿后文（跳过剧情的那几下按键也在里面），真模拟器放得到结尾就是省帧；剧情会把人挪到固定位置的、碰到就算完的，早几帧就省几帧。
剧情不挪人的（跳过以后还在原地、带着原来的速度），后文多半接不上：拿这些早到的状态当起点，从交还操作那一刻接着往后搜，找回到底稿的走法（和 chain.py 一样，照旧用真模拟器核对）。
用法：python3 finder/cut.py 章 [第几处,…] [--plan 稿子.json] [--tag 名] [--列]      --列：只列出底稿里有哪几处、认不认得"""

import sys, os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from clk import runsec
from paths import DATA
from chain import *
from touch import touches
import scan

NEARW = dict(
    stride=20,
    hor=330,
    width=200000,
    sec=1200.0,
    mout=300,
    M=8,
    B=16.0,
    x='cx=.5,cy=.5,cvx=2.5,cvy=3.75,mc=3,mv=20,mcs=.6,W2=60000,tw=35',
)


def one(ch, st, H, tol, plan, z, t, rh, mh, TT):
    """一处剧情：先搜早碰到的，再从交还操作那里接着往后搜"""
    t0 = runsec()
    Tm = rh['times']
    o = dict(ch=ch, 处=t['n'], room=t['room'], 剧情=t['剧情'], hits=[])
    tag = z.tag or ch
    b = Tm[t['i']] / T
    keepon = (t['end'] is not None or t.get('auto')) and z.on
    p = scan.parser().parse_args(
        [
            ch,
            '--plan',
            plan,
            '--tag',
            tag,
            '--lo',
            str(z.lo),
            '--hi',
            str(z.hi),
            '--igt',
            f"{max(0, round(b - 330))}-{round(b)}",
        ]
    )
    [setattr(p, k, v) for k, v in dict(NEARW, **(dict(x=NEARW['x'] + ',' + z.x) if z.x else {})).items()]
    b0 = max([Tm[q['end']] / T for q in TT if q['j'] == t['j'] and q['end'] is not None and q['end'] < t['i']] or [0])
    p.evt = dict(t, gl=0 if keepon else 1, n=1200 if keepon else 600)
    p.igt = f"{max(0, round(b0), round(b - 330))}-{round(b)}"
    p.top = 2500
    j, out, sec = scan.scan_room((ch, st, H, t['j'], tol, plan, p))
    s1 = next((w for w in out if w.get('sum')), None)
    if not s1:
        o['bad'] = str(out)[-400:]
        return o
    o.update(
        {k: s1.get(k) for k in ('win', 'err', 'errs', 'cand', 'tested', 'alive', 'local')},
        hits=list(s1['hits']),
        died=[(d['lead'], d['cause'] and d['cause'][1], d['stop'], d['n']) for d in s1['died'][:5]],
    )
    got = p.evt.get('got') or []
    o['碰到'] = dict(collections.Counter(g[1] for g in got))
    o['搜'] = sec
    if not keepon or not got:
        return o
    with tempfile.TemporaryDirectory(dir='/tmp') as tmp:
        C = Chain(ch, st, H, 0, tol, plan, z, tmp)
        C.split()
        k = next((k for k, m in enumerate(C.mh) if len(m) > 5 and m[0] == t['i'] and m[2] is not None), None)
        if k is None:
            o['往后'] = '交还操作以后计时没马上走，没往后搜'
            o['sec'] = round(runsec() - t0, 1)
            return o
        k0 = C.at[t['j']]
        C.prep(k0)
        C.o.update(j0=k0, j1=k + 1, rooms=[])
        lv = {}
        U, bad = C.exits(k, t['i'], [(dict(lead=l, root=0, gap=g, oth=0.0), f) for f, l, g in got], lv)
        o['交还时'] = dict(collections.Counter(u['lead'] for u in U))
        o['放不到'] = bad
        o['放不到的'] = lv.get('badex', [])[:3]
        if U:
            c1 = C.mh[k][2]
            fx = C.F[min(c1 + 8, len(C.F) - 1)]
            h9 = C.F[c1]
            dx, dy = ((fx[q] or 0) - (h9[q] or 0) for q in (1, 2))
            ax, sg = ('x', 1 if dx >= 0 else -1) if abs(dx) >= abs(dy) else ('y', 1 if dy > 0 else -1)
            E1 = sorted((u for u in U if u['lead'] >= 1), key=lambda u: u['c']['gap'])
            pick, _ = C.choose(U, E1, k, ax, sg)
            C.onlypick = True
            j9 = t['j'] + z.more + 1
            C.go(k + 1, C.at[j9] - 1 if j9 < len(C.at) else len(C.mh), pick)
            C.o['sec'] = round(runsec() - C.t0, 1)
            o['往后'] = tellc(C.o)
            o['hits'] += C.o['hits']
            o['rooms'] = C.o['rooms']
        C.sw.close()
        C.S0.close()
    o['sec'] = round(runsec() - t0, 1)
    return o


def main():
    p = argparse.ArgumentParser()
    p.add_argument('ch')
    p.add_argument('which', nargs='?', default='all')
    p.add_argument('--列', dest='ls', action='store_true')
    p.add_argument('--on', type=int, default=1)
    p.add_argument('--more', type=int, default=4)
    p.add_argument('--lo', type=int, default=0)
    p.add_argument('--hi', type=int, default=1 << 30)
    p.add_argument('--width', type=int, default=80000)
    p.add_argument('--roots', type=int, default=300)
    p.add_argument('--B', type=float, default=16)
    p.add_argument('--n', type=int, default=1500)
    p.add_argument('--sec', type=float, default=300)
    p.add_argument('--total', type=float, default=1500)
    p.add_argument('--long', type=int, default=400)
    p.add_argument('--plan')
    p.add_argument('--tag')
    p.add_argument('--x')
    z = p.parse_args()
    z.lead = 1
    z.keep = 500
    z.wave = 0
    z.slack = 12
    z.tail = 1
    z.frm = 0
    z.cs = 1
    st = CH[z.ch]['start']
    plan = os.path.abspath(z.plan) if z.plan else f'{DATA}/{z.ch}.json'
    o = json.load(open(plan))
    H = expand(o['inputs'] if isinstance(o, dict) else o)
    tol = z.ch in TOL
    [os.makedirs(f'{PO}/{d}', exist_ok=True) for d in ('scan', 'chain', 'hits', 'local', 'cut')]
    with Sim(st) as s:
        rh = s.ask(dict(req(H, z.ch), stop_on_death=not tol))
    mh = rooms(rh)
    TT = touches(z.ch, st, H, rh, mh)
    T0 = rh['times']
    g9 = 0
    for t in TT:
        if z.ls:
            print(
                z.ch,
                t['n'],
                f"第 {t['j']} 间 {t['room']}",
                t['剧情'],
                '计时',
                round(T0[min(t['v'], len(T0) - 1)] / T),
                f"条件 {t['cond']} 第 {t['i']} 帧成立，早于事件 {t['v'] - t['i']} 帧" if t['cond'] else '不认得',
                '交还',
                t['end'],
                flush=True,
            )
            continue
        if z.which != 'all' and str(t['n']) not in z.which.split(','):
            continue
        if not t['cond']:
            print(f"{z.ch} {t['n']} {t['room']} {t['剧情']}：不认得是碰到什么开始的，跳过", flush=True)
            continue
        r = one(z.ch, st, H, tol, plan, z, t, rh, mh, TT)
        g9 += gone(r)
        json.dump(r, open(f"{PO}/cut/{z.tag or z.ch}_{t['n']}.json", 'w'), ensure_ascii=False, default=str)
        print(
            f"{z.ch} {t['n']} 第 {t['j']} 间 {t['room']} {t['剧情']} "
            + (
                ('坏 ' + r['bad'][-200:])
                if 'bad' in r
                else f"窗口{r['win']} 不合{r['err']} {(r['errs'] or [''])[0][:90] if r['err'] else ''} 碰到{r['碰到']} 测{r['tested']} 活{r['alive']} 局部{r['local']} 死 {r['died'][:2]} 交还{r.get('交还时')} 往后 {r.get('往后')} 做成{[h[0] for h in r['hits']]}"
            )
            + f" | {r.get('sec', r.get('搜'))}s",
            flush=True,
        )
    if g9:
        sys.exit(7)


if __name__ == '__main__':
    main()
