"""粗搜加复核：轻量模型（cpp/fp）把“早 lead 帧出房能到的进房状态”尽量列全，再拿真模拟器逐个复核、照抄人类后文放一遍。
用法：python3 finder/fast.py 章 出口[,出口…] [--Ws 40,65,95] [--width 250000] [--lead 1] [--sec 100] [--keep 800] [--plan 计划 --tag 名]
输出 work/fp/<章>_<出口>.json；做成的写进 work/hits/ 并打 HIT。模型和人类路线对不上的窗口自动跳过并说明。"""

import sys, os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from clk import runsec
from push import *

# 轻量模型程序 FP 的位置在 paths.py


def measure(E):
    """每个量单独换（其余全用人类的）时哪些整数能通；特：换房时另有规则的那一项"""
    ok, spec, sc = {}, {}, {}
    for g, i in AX.items():
        f = 'Position' if g in 'xy' else 'Speed'
        h = int(E.ph[f][i])
        spec[g] = abs(exitval(E.hx, g) - h) > 0.51
        sc[g] = max(1.0, abs(exitval(E.hx, 'v' + g)) / 60) if g in 'xy' else 10.83 if g == 'vx' else 15.0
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
        ok[g] = sorted({z for z, k in zip(zs, E.test(E.simh, L)) if k} | {h})
    return ok, spec, sc


def one_exit(a):
    ch, st, H, k, tol, plan, z = a
    t0 = runsec()
    o = dict(ch=ch, k=k, runs=[], hits=[])
    try:
        with tempfile.TemporaryDirectory(dir='/tmp') as tmp:
            with Sim(st) as s0:
                rh = s0.ask(dict(req(H, ch), stop_on_death=not tol))
            mh = rooms(rh)
            E = Exit(ch, st, H, rh, mh, k, tol, tmp)
            E.loadH()
            E.hx = state_at(E.sim, H, E.ih)['player']
            ok, spec, sc = measure(E)
            F, Tm = rh['frames'], rh['times']
            room = mh[k - 1][1] if k else rh['room'] if not mh else None
            if k == 0:
                room = json.load(open(st))['level']['room'] if 'level' in json.load(open(st)) else E0room(rh, mh)
            o.update(room=E.room, room_from=room, igt=E.th, ok=ok, spec=spec, human=[exitval(E.hx, g) for g in AX])
            fx, fe = E.hx['Position'], E.ph['Position']
            dx, dy = fe[0] - fx[0], fe[1] - fx[1]
            ax, sg = ('x', 1 if dx > 0 else -1) if abs(dx) >= abs(dy) else ('y', 1 if dy > 0 else -1)
            e = E.prev + 1 if k else 0
            maxd = max(f[6] for f in F[e : E.ih + 1] if f[6] is not None)
            near = {}
            tested = set()
            nreal = nbad = 0
            for W, mode in [(W, m) for W in z.Ws for m in z.modes]:
                a0 = next(
                    (
                        i
                        for i in range(E.ih, e, -1)
                        if Tm[E.ih] - Tm[i - 1] >= W * T and Tm[i - 1] > Tm[max(0, i - 2)] and Tm[i] > Tm[i - 1]
                    ),
                    e + 1,
                )  # 窗口起点：按键数，不落在冻结帧里
                if any(r['a'] == a0 and r['mode'] == mode for r in o['runs']):
                    continue
                if any(r['a'] == a0 and 'err' in r for r in o['runs']):
                    continue
                N = round((Tm[E.ih] - Tm[a0 - 1]) / T)
                rows = []
                for t in range(N + 1):
                    i = max(j for j in range(a0 - 1, E.ih + 1) if Tm[j] <= Tm[a0 - 1] + t * T + 5)
                    rows.append([float(v or 0) for v in F[i][1:5]])
                J = dict(
                    map=f'{DATA}/{ch}.map',
                    room=room,
                    state=st,
                    plan=plan,
                    e=e,
                    a=a0,
                    n=N,
                    lead=z.lead,
                    ax=ax,
                    sg=sg,
                    maxd=maxd,
                    core=ch[0] == '8',
                    rows=rows,
                    ok=ok,
                    scale=sc,
                    spec=spec,
                    W=z.width,
                    sec=z.sec,
                    lanes=int(os.environ.get('FPL', 1)),
                    n_out=z.keep * 2,
                    B=z.B,
                    per=z.per,
                    mode=mode,
                    al=z.al,
                    cr=z.cr,
                )
                json.dump(J, open(f'{tmp}/j.json', 'w'))
                rest()
                r = subprocess.run([FP, f'{tmp}/j.json', f'{tmp}/o.jsonl'], capture_output=True, text=True, cwd=ROOT)
                if r.returncode:
                    o['runs'].append(
                        dict(
                            a=a0,
                            n=N,
                            mode=mode,
                            err=(r.stderr or '')[-160:].strip() or f'码 {r.returncode}',
                            **({'没搜成': r.returncode} if r.returncode < 0 else {}),
                        )
                    )
                    continue
                q = json.loads(r.stdout.strip().splitlines()[-1])
                q.update(a=a0, n=N, mode=mode)
                o['runs'].append(q)
                C = [json.loads(l) for l in open(f'{tmp}/o.jsonl')]
                if not C:
                    continue
                sw = E.sw = Sim(ckpt(st, H[:a0], f'{tmp}/w{a0}.json'))
                E.a = a0
                trans = H[E.ih + 1 : E.eh + 1]
                U = []
                C = C[: z.keep] + [c for c in C[z.keep :] if c['lead'] > z.lead][:200]
                for i in range(0, len(C), NB):
                    R = sw.ask(
                        {
                            'batch': [
                                dict(
                                    req(expand(c['inputs']) + trans, ch, stop_on_death=True, rows='last'),
                                    player=True,
                                    clock=True,
                                    digest=True,
                                )
                                for c in C[i : i + NB]
                            ]
                        }
                    )['results']
                    for c, x in zip(C[i : i + NB], R):
                        nreal += 1
                        p = x.get('player')
                        if not p or x.get('stop') != 'done' or x.get('transitioning') or x.get('room') != E.room:
                            nbad += 1
                            continue
                        ld = round((Tm[E.eh] - Tm[a0 - 1] - x['time']) / T)
                        u = dict(
                            lead=ld,
                            name='fp',
                            n=len(expand(c['inputs'])),
                            fr=expand(c['inputs']),
                            p=p,
                            clock=x['clock'],
                            dw=x['digestWorld'],
                            dig=x['digest'],
                            c=c,
                            a=a0,
                        )
                        u['same'] = (
                            u['dw'] == E.dwh
                            and p['StateMachine.State'] == E.ph['StateMachine.State']
                            and p['StateMachine.State'] != 2
                        )
                        if ld < 1:
                            nbad += 1
                            continue
                        t = 0.0
                        for g, i2 in AX.items():
                            pe = p['Position' if g in 'xy' else 'Speed'][i2]
                            v = c['exit'][list(AX).index(g)]
                            t += (
                                0
                                if pe in ok[g]
                                else (
                                    min(abs(w - pe) for w in ok[g]) / sc[g]
                                    if spec[g] and g[0] == 'v'
                                    else max(0.001, min(abs(w - v) for w in ok[g]) - 0.5) / sc[g]
                                )
                            )
                        u['ax'] = t
                        u['oth'] = [f for f in fields(p, E.ph)]
                        if (ld, u['dig']) in tested:
                            continue
                        tested.add((ld, u['dig']))
                        U.append(u)
                U.sort(key=lambda u: u['ax'] + 0.25 * u['c']['oth'])
                q['real'] = len(U)
                for i in range(0, min(len(U), z.keep), 40):
                    if runsec() - t0 > 6 * z.sec:
                        break
                    part = U[i : i + 40]
                    for u in E.direct(part):
                        fr = H[:a0] + u['fr'] + H[E.ih + 1 :]
                        r = E.sim.ask(dict(req(fr, ch, rows='last', death_cause=True), stop_on_death=not tol))
                        j = judge(r, E.end)
                        g = round((E.F - r.get('time', 0)) / T) if j['ok'] else None
                        if g and g >= 1:
                            p = f"{PO}/hits/{z.tag or ch}_{k}_{E.room}_{g}_{hashlib.sha1(chr(10).join(fr).encode()).hexdigest()[:8]}.json"
                            json.dump(
                                dict(ch=ch, k=k, gain=g, inputs=pack(fr), window=pack(u['fr']), a=a0, n=u['n']),
                                open(p, 'w'),
                            )
                            o['hits'].append(dict(gain=g, lead=u['lead'], a=a0, fr=pack(u['fr'])))
                            if len(o['hits']) <= 3:
                                print(
                                    f'HIT {ch} {k} {room}->{E.room} 整章快 {g} 帧（从章首真按键回放） {p}', flush=True
                                )
                for u in U[:60]:
                    near[(u['lead'], u['dig'])] = u
                sw.close()
                if o['hits']:
                    break
            # 最近的几份：量最少要补哪几组
            B = sorted(near.values(), key=lambda u: u['ax'] + 0.25 * u['c']['oth'])
            R = []
            o['nreal'], o['nbad'], o['ntested'] = nreal, nbad, len(tested)
            for u in B[: 0 if o['hits'] else 14]:
                b = Basis(E, u, 'H')
                N = b.need(nmax=4)
                if not u['same']:
                    c = Basis(E, u, 'C')
                    Nc = c.need(nmax=len(N[0]) + 1 if N else 4)
                    if Nc:
                        b, N = c, Nc
                    else:
                        c.close()
                for S in N[:2]:
                    R.append(
                        dict(
                            groups=b.extra + S,
                            n=len(S) + len(b.extra),
                            ax=u['ax'],
                            lead=u['lead'],
                            a=u['a'],
                            fr=pack(u['fr']),
                            exit=u['c']['exit'],
                            entry=[u['p']['Position'], u['p']['Speed'], u['p']['StateMachine.State'], u['p']['Dashes']],
                            other={x: [u['p'][x], E.ph[x]] for x in b.which(S)} if '其余' in S else None,
                            basis=b.kind,
                        )
                    )
                b.close()
            R.sort(key=lambda r: (r['n'], r['ax']))
            o['best'] = R[:8]
            o['near'] = [
                dict(
                    ax=u['ax'],
                    oth=u['c']['oth'],
                    wr=[u['c']['wrT'], u['c']['wr']],
                    lead=u['lead'],
                    a=u['a'],
                    exit=u['c']['exit'],
                    fr=pack(u['fr']),
                )
                for u in B[:20]
            ]
            E.simh.close()
            E.sim.close()
    except Exception as x:
        import traceback

        o['bad'] = repr(x)[:300]
        o['trace'] = traceback.format_exc()[-900:]
        if lost(x):
            o['没搜成'] = 1
    o['sec'] = round(runsec() - t0, 1)
    json.dump(o, open(f'{PO}/fp/{z.tag or ch}_{k}.json', 'w'), ensure_ascii=False)
    return o


def E0room(rh, mh):
    return rh['frames'][0][-1] if isinstance(rh['frames'][0][-1], str) else None


def say(o):
    h = f"{o['ch']} {o['k']} {o.get('room_from')}->{o.get('room')} "
    if 'bad' in o:
        return h + '坏 ' + o['bad']
    r = ' '.join(
        f"[{q['n']}帧窗{'乙' if q['mode'] else ''} "
        + (
            q['err']
            if 'err' in q
            else f"到{q['goals']} 差{q['best']} 真{q.get('real')} {'满' if q['full'] else ''}{q['sec']}s"
        )
        + ']'
        for q in o['runs']
    )
    b = (o.get('best') or [None])[0]
    n = (o.get('near') or [None])[0]
    return (
        h
        + r
        + f" 复核{o['nreal']}错{o['nbad']} "
        + (
            f"做成 {[x['gain'] for x in o['hits']][:5]}"
            if o['hits']
            else (f"最近 {n['ax']:.3f} 早{n['lead']} {[round(v, 3) for v in n['exit']]} " if n else '没有早的 ')
            + (f"最少补 {b['groups']} ax {b['ax']:.3f} {list(b['other'] or {})}" if b else '')
        )
        + f" | {o['sec']}s"
    )


def main():
    p = argparse.ArgumentParser()
    p.add_argument('ch')
    p.add_argument('ks')
    p.add_argument('--Ws', default='40,65,95')
    p.add_argument('--width', type=int, default=250000)
    p.add_argument('--lead', type=int, default=1)
    p.add_argument('--sec', type=float, default=100)
    p.add_argument('--keep', type=int, default=800)
    p.add_argument('--plan')
    p.add_argument('--tag')
    p.add_argument('--B', type=float, default=14)
    p.add_argument('--per', type=int, default=2)
    p.add_argument('--modes', default='0')
    p.add_argument('--al', type=float, default=0.15)
    p.add_argument('--cr', type=float, default=0.125)
    z = p.parse_args()
    z.modes = [int(x) for x in z.modes.split(',')]
    z.Ws = [int(x) for x in z.Ws.split(',')]
    st = CH[z.ch]['start']
    plan = os.path.abspath(z.plan) if z.plan else f'{DATA}/{z.ch}.json'
    H = expand(json.load(open(plan))['inputs'])
    tol = z.ch in TOL
    with ProcessPoolExecutor(int(os.environ.get('JOB_THREADS', 1))) as ex:
        g9 = 0
        for o in ex.map(one_exit, [(z.ch, st, H, int(k), tol, plan, z) for k in z.ks.split(',')]):
            print(say(o), flush=True)
            g9 += gone(o)
    if g9:
        sys.exit(7)


if __name__ == '__main__':
    main()
