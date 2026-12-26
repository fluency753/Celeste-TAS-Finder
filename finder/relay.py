"""接力：把“早 1 帧”一间一间往后传，直到并回人类路线（做成），或者哪一间谁都保不住（传不下去）。
每一间：轻量模型从上一间所有早到的进房状态一起出发，在人类路线附近把还能早 1 帧以上出房的状态列全；真模拟器复核；照抄人类后文试一遍。
用法：python3 finder/relay.py 章 出口[,出口…] [--depth 3] [--Ws 40,75,110] [--width 250000] [--roots 400] [--sec 60] [--B 14] [--plan 计划 --tag 名]
输出 work/rel/<章>_<出口>.json：每一间的早到状态数、离人类最近的差距；做成的写进 work/hits/。"""

import sys, os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from clk import runsec
from fast import *


class Relay:
    def __init__(s, ch, st, H, k, tol, plan, z, tmp):
        s.ch, s.st, s.H, s.k, s.tol, s.plan, s.z, s.tmp = ch, st, H, k, tol, plan, z, tmp
        s.t0 = runsec()
        with Sim(st) as s0:
            s.rh = s0.ask(dict(req(H, ch), stop_on_death=not tol))
        s.mh = rooms(s.rh)
        s.Tm, s.F = s.rh['times'], [v if len(v) > 7 else v + [None] * (8 - len(v)) for v in s.rh['frames']]
        s.o = dict(ch=ch, k=k, igt=s.mh[k][3] if k < len(s.mh) else 0, levels=[], hits=[])
        s.sw = None
        s.first = json.load(open(st)).get('level', {}).get('room') if k == 0 else None

    def name(s, j):
        return s.mh[j - 1][1] if j else s.first

    def exit(s, j):
        E = Exit(s.ch, s.st, s.H, s.rh, s.mh, j, s.tol, s.tmp)
        E.loadH()
        E.hx = state_at(E.sim, s.H, E.ih)['player']
        E.q3 = measure(E)
        return E

    def beam(s, j, E, a, roots, mode=0, width=None):
        """第 j 个出口：从按键数 a 起（人类状态，或 roots 里的各份）"""
        H, Tm, F, z = s.H, s.Tm, s.F, s.z
        ok, spec, sc = E.q3
        e = E.prev + 1 if j else 0
        N = round((Tm[E.ih] - Tm[a - 1 if a else 0]) / T) + (0 if a else 1)
        rows = []
        base = Tm[a - 1] if a else 0
        for t in range(N + 1):
            i = max([q for q in range(max(0, a - 1), E.ih + 1) if Tm[q] <= base + t * T + 5] or [0])
            rows.append([float(v or 0) for v in F[i][1:5]])
        fx, fe = E.hx['Position'], E.ph['Position']
        dx, dy = fe[0] - fx[0], fe[1] - fx[1]
        ax, sg = ('x', 1 if dx > 0 else -1) if abs(dx) >= abs(dy) else ('y', 1 if dy > 0 else -1)
        J = dict(
            map=f'{DATA}/{s.ch}.map',
            room=s.name(j),
            state=s.st,
            plan=s.plan,
            e=e,
            a=a,
            n=N,
            lead=z.lead,
            ax=ax,
            sg=sg,
            maxd=max(f[6] for f in F[e : E.ih + 1] if f[6] is not None),
            core=s.ch[0] == '8',
            rows=rows,
            ok=ok,
            scale=sc,
            spec=spec,
            W=width or z.width,
            sec=z.sec,
            lanes=1,
            n_out=z.keep * 3,
            B=z.B,
            per=2,
            mode=mode,
        )
        if roots is not None:
            with open(f'{s.tmp}/r.jsonl', 'w') as f:
                [f.write(json.dumps(dict(player=u['p'], lead=u['lead'])) + '\n') for u in roots]
            J['roots'] = f'{s.tmp}/r.jsonl'
        json.dump(J, open(f'{s.tmp}/j.json', 'w'))
        rest()
        r = subprocess.run([FP, f'{s.tmp}/j.json', f'{s.tmp}/o.jsonl'], capture_output=True, text=True, cwd=ROOT)
        if r.returncode:
            return (
                dict(
                    n=N,
                    err=(r.stderr or '')[-200:].strip() or f'码 {r.returncode}',
                    **({'没搜成': r.returncode} if r.returncode < 0 else {}),
                ),
                [],
            )
        q = json.loads(r.stdout.strip().splitlines()[-1])
        q['n'] = N
        return q, [json.loads(l) for l in open(f'{s.tmp}/o.jsonl')]

    def real(s, j, E, C, pre):
        """真模拟器放一遍，留下真的早到、状态不重复的。pre(c) -> 这份之前的按键（从 s.a 起）"""
        U = []
        seen = set()
        bad = 0
        tr = s.H[E.ih + 1 : E.eh + 1]
        ok, spec, sc = E.q3
        L = [(c, pre(c) + expand(c['inputs'])) for c in C]
        for i in range(0, len(L), NB):
            R = s.sw.ask(
                {
                    'batch': [
                        dict(req(f + tr, s.ch, stop_on_death=True, rows='last'), player=True, clock=True, digest=True)
                        for _, f in L[i : i + NB]
                    ]
                }
            )['results']
            for (c, f), x in zip(L[i : i + NB], R):
                p = x.get('player')
                ld = round((s.Tm[E.eh] - s.base - x.get('time', 0)) / T) if p else 0
                if not p or x.get('stop') != 'done' or x.get('transitioning') or x.get('room') != E.room or ld < 1:
                    bad += 1
                    continue
                if (ld, x['digest']) in seen:
                    continue
                seen.add((ld, x['digest']))
                t = 0.0
                for q, (g, i2) in enumerate(AX.items()):
                    pe = p['Position' if g in 'xy' else 'Speed'][i2]
                    v = c['exit'][q]
                    t += (
                        0
                        if pe in ok[g]
                        else (
                            min(abs(w - pe) for w in ok[g]) / sc[g]
                            if spec[g] and g[0] == 'v'
                            else max(0.001, min(abs(w - v) for w in ok[g]) - 0.5) / sc[g]
                        )
                    )
                U.append(
                    dict(
                        lead=ld,
                        name='rel',
                        n=len(f),
                        fr=f,
                        p=p,
                        clock=x['clock'],
                        dw=x['digestWorld'],
                        dig=x['digest'],
                        c=c,
                        a=s.a,
                        ax=t,
                        same=x['digestWorld'] == E.dwh
                        and p['StateMachine.State'] == E.ph['StateMachine.State']
                        and p['StateMachine.State'] != 2,
                    )
                )
        U.sort(key=lambda u: u['ax'] + 0.25 * u['c']['oth'])
        return U, bad

    def check(s, j, E, U):
        """照抄人类后文；走到结尾的再从章首整章核一遍"""
        E.a = s.a
        E.sw = s.sw
        for i in range(0, min(len(U), s.z.keep), 40):
            for u in E.direct(U[i : i + 40]):
                fr = s.H[: s.a] + u['fr'] + s.H[E.ih + 1 :]
                r = E.sim.ask(dict(req(fr, s.ch, rows='last', death_cause=True), stop_on_death=not s.tol))
                q = judge(r, E.end)
                g = round((E.F - r.get('time', 0)) / T) if q['ok'] else None
                if g and g >= 1:
                    f = f"{PO}/hits/{s.z.tag or s.ch}_{s.k}_{j}_{E.room}_{g}_{hashlib.sha1(chr(10).join(fr).encode()).hexdigest()[:8]}.json"
                    json.dump(
                        dict(
                            ch=s.ch, k=s.k, merged_at=j, gain=g, inputs=pack(fr), window=pack(u['fr']), a=s.a, n=u['n']
                        ),
                        open(f, 'w'),
                    )
                    s.o['hits'].append(dict(gain=g, at=j, a=s.a, fr=pack(u['fr']), file=f))
                    if len(s.o['hits']) <= 2:
                        print(
                            f"HIT {s.ch} 出口 {s.k} 早出，到出口 {j}（->{E.room}）并回人类：整章快 {g} 帧（从章首真按键回放） {f}",
                            flush=True,
                        )
        return bool(s.o['hits'])

    def run(s):
        z = s.z
        k = s.k
        E = s.exit(k)
        e = E.prev + 1 if k else 0
        Tm = s.Tm
        As = []
        for W in z.Ws:
            a = next(
                (
                    i
                    for i in range(E.ih, e, -1)
                    if Tm[E.ih] - Tm[i - 1] >= W * T and Tm[i - 1] > Tm[max(0, i - 2)] and Tm[i] > Tm[i - 1]
                ),
                e if not k else e,
            )
            if a not in As:
                As.append(a)
        s.a = min(As)
        s.base = Tm[s.a - 1] if s.a else 0
        s.sw = Sim(ckpt(s.st, s.H[: s.a], f'{s.tmp}/w.json') if s.a else s.st)
        C = []
        lv = dict(exit=k, room=E.room, runs=[])
        s.o['levels'].append(lv)
        for a in As:
            q, c = s.beam(k, E, a, None)
            q['a'] = a
            lv['runs'].append(q)
            for x in c[: z.keep]:
                x['_a'] = a
                C.append(x)
        U, bad = s.real(k, E, C, lambda c: s.H[s.a : c['_a']])
        s.note(lv, E, U, bad)
        hit = s.check(k, E, U)
        E.simh.close()
        E.sim.close()
        j = k
        while not hit and U and j + 1 < len(s.mh) and s.mh[j + 1][2] and j - k < z.depth and runsec() - s.t0 < z.total:
            j += 1
            if s.name(j) in z.skip:
                break
            pick = U[: z.roots * 5 // 8] + [u for u in U[z.roots * 5 // 8 :] if u['lead'] > 1][: z.roots // 8]
            rest = [u for u in U if all(u is not v for v in pick)]
            pick += random.Random(1).sample(rest, min(len(rest), z.roots - len(pick)))
            E = s.exit(j)
            q, C = s.beam(j, E, E.prev + 1, pick)
            lv = dict(exit=j, room=E.room, runs=[q], roots=len(pick))
            s.o['levels'].append(lv)
            mid = s.H[E.prev + 1 - (s.mh[j - 1][2] - s.mh[j - 1][0]) : E.prev + 1]
            U, bad = s.real(j, E, C[: z.keep * 2], lambda c: pick[c['root']]['fr'] + mid) if C else ([], 0)
            s.note(lv, E, U, bad)
            hit = s.check(j, E, U)
            E.simh.close()
            E.sim.close()
        s.sw.close()
        return s.o

    def note(s, lv, E, U, bad):
        lv.update(
            human=[exitval(E.hx, g) for g in AX],
            ok=E.q3[0],
            real=len(U),
            bad=bad,
            leads=dict(collections.Counter(u['lead'] for u in U)),
            best=[
                dict(
                    ax=round(u['ax'], 4),
                    oth=u['c']['oth'],
                    lead=u['lead'],
                    exit=u['c']['exit'],
                    dd=u['c']['dd'],
                    wr=[u['c']['wrT'], u['c']['wr']],
                    fr=pack(u['fr']),
                )
                for u in U[:12]
            ],
        )


def wrel(a):
    ch, st, H, k, tol, plan, z = a
    t0 = runsec()
    try:
        with tempfile.TemporaryDirectory(dir='/tmp') as tmp:
            r = Relay(ch, st, H, k, tol, plan, z, tmp)
            o = r.run()
    except Exception as x:
        import traceback

        o = dict(
            ch=ch,
            k=k,
            bad=repr(x)[:300],
            trace=traceback.format_exc()[-900:],
            levels=[],
            hits=[],
            **({'没搜成': 1} if lost(x) else {}),
        )
    o['sec'] = round(runsec() - t0, 1)
    json.dump(o, open(f'{PO}/rel/{z.tag or ch}_{k}.json', 'w'), ensure_ascii=False)
    return o


def tell(o):
    h = f"{o['ch']} {o['k']} "
    if 'bad' in o:
        return h + '坏 ' + o['bad']
    p = []
    for l in o['levels']:
        r = ' '.join(
            (q['err'] if 'err' in q else f"{q['n']}帧:{q['goals']}{'满' if q['full'] else ''}") for q in l['runs']
        )
        b = (l.get('best') or [None])[0]
        p.append(
            f"→{l['room']}〔{r}〕早到{l.get('real', 0)}{l.get('leads') or ''}错{l.get('bad', 0)}"
            + (f" 最近{b['ax']:.2f}+{b['oth']:.1f}" if b else '')
        )
    return h + ' '.join(p) + (f" 做成{[x['gain'] for x in o['hits']][:4]}" if o['hits'] else '') + f" | {o['sec']}s"


def main():
    p = argparse.ArgumentParser()
    p.add_argument('ch')
    p.add_argument('ks')
    p.add_argument('--depth', type=int, default=3)
    p.add_argument('--Ws', default='40,75,110')
    p.add_argument('--width', type=int, default=250000)
    p.add_argument('--roots', type=int, default=400)
    p.add_argument('--lead', type=int, default=1)
    p.add_argument('--sec', type=float, default=60)
    p.add_argument('--total', type=float, default=420)
    p.add_argument('--keep', type=int, default=500)
    p.add_argument('--B', type=float, default=14)
    p.add_argument('--plan')
    p.add_argument('--tag')
    p.add_argument('--skip', default='')
    z = p.parse_args()
    z.Ws = [int(x) for x in z.Ws.split(',')]
    z.skip = set(z.skip.split(','))
    st = CH[z.ch]['start']
    plan = os.path.abspath(z.plan) if z.plan else f'{DATA}/{z.ch}.json'
    H = expand(json.load(open(plan))['inputs'])
    tol = z.ch in TOL
    if z.ks == 'all':
        with Sim(st) as s0:
            ks = [k for k, m in enumerate(rooms(s0.ask(dict(req(H, z.ch), stop_on_death=not tol)))) if m[2]]
    else:
        ks = [int(k) for k in z.ks.split(',')]
    os.makedirs(f'{PO}/rel', exist_ok=True)
    with ProcessPoolExecutor(int(os.environ.get('JOB_THREADS', 1))) as ex:
        g9 = 0
        for o in ex.map(wrel, [(z.ch, st, H, k, tol, plan, z) for k in ks]):
            print(tell(o), flush=True)
            g9 += gone(o)
    if g9:
        sys.exit(7)


if __name__ == '__main__':
    main()
