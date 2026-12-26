"""滑窗扫描：沿人类整章路线，每隔一小段开一个窗口，用轻量模型在人类路线附近大束宽搜索，找“某一刻和人类晚 1 帧以上的状态几乎一样”（合并）或“早 1 帧以上出房”的走法，
真模拟器照抄人类后文放一遍，走到章末就是真的省帧；没走到的记下死在哪、早几帧（留给修补）。
用法：python3 finder/scan.py 章 [--rooms 0-9,12] [--stride 26] [--hor 64] [--width 100000] [--B 14] [--plan 计划 --tag 名]
输出 work/scan/<名>.jsonl：每个窗口一行；做成的写进 work/hits/。"""

import sys, os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from clk import runsec
from push import *
from local import *
import ext, touch
from joint import joins

FALSE0 = {'2A', '5Ba', '5Bb', '7Ba', '7A'}  # 这几段起点前垫过等待帧，第一间的“省帧”是假的
JN = int(os.environ.get('JOINT', '400'))  # 一个任务里最多再试几条“换接法”（joint.py），0 是不试
FASTX = float(os.environ.get('FASTX', '5000'))  # 底稿横速超过这么多的窗口不搜：模型一像素一像素挪，一个窗口要上千秒
SKIP = {}  # 平时不搜的房间，写成 {章: {房间}}


def scan_room(a):
    ch, st, H, j, tol, plan, z = a
    t0 = runsec()
    out = []
    tag = z.tag or ch
    try:
        with tempfile.TemporaryDirectory(dir='/tmp') as tmp, Sim(st) as S0:
            rh = S0.ask(dict(req(H, ch), stop_on_death=not tol))
            mh = rooms(rh)
            Tm, F = rh['times'], [v if len(v) > 7 else v + [None] * (8 - len(v)) for v in rh['frames']]
            end = [rh['stop'], rh['detail']]
            Fin = Tm[-1]
            re_ = [v[0] - F[0][0] for v in rh.get('events') or [] if v[1] == 'reenter']
            tq = tol and bool(re_)
            e = mh[j - 1][2] + 1 if j else 0
            last = j >= len(mh)
            ih = mh[j][0] if not last else min(len(H), len(Tm)) - 1
            name = mh[j - 1][1] if j else json.load(open(st)).get('level', {}).get('room')
            if last:
                ih = next(
                    (v[0] - F[0][0] for v in rh.get('events') or [] if v[1] == 'heart' and v[0] - F[0][0] > e + 10), ih
                )  # 最后一间：碰到水晶之心就算到头，后面是过场
            ev = getattr(z, 'evt', None)  # cut.py 用：搜到“碰到剧情”为止，碰到就算出房
            if ev:
                ih = ev['i']
                last = False
            maxd = max([f[6] for f in F[e : ih + 1] if f[6] is not None] + ([d0st(st)] if not e else []) or [1])
            nz = (
                lambda i, st='Normal': 0 < i < len(Tm) - 1 and Tm[i] > Tm[i - 1] and Tm[i + 1] > Tm[i] and F[i][5] == st
            )
            starts = [e]
            g0 = Tm[e - 1] if e else 0
            brk = {
                i
                for i in range(e + 1, ih)
                if (
                    F[i][5] == 'Normal'
                    and F[i - 1][5] in ('Dummy', 'IntroJump', 'IntroWalk', 'IntroWakeUp', 'IntroRespawn')
                )
                or (None not in (F[i][1], F[i - 1][1]) and abs(F[i][1] - F[i - 1][1]) + abs(F[i][2] - F[i - 1][2]) > 40)
            }  # 剧情刚完、人被挪走：前面的窗口过不来，马上另开一个
            off = next(
                (int(float(q[4:])) for q in (z.x or '').split(',') if q[:4] == 'off='), 0
            )  # off：起点错开这么多帧，和头一遍的格子岔开（近搜第二遍用）
            while True:
                s0 = starts[-1]
                nx = None
                sb = False
                sd9 = off if off and len(starts) == 1 else z.stride
                for i in range(s0, ih - 12):
                    sb |= i in brk
                    d = (Tm[i] - (Tm[s0 - 1] if s0 else 0)) / T
                    if (
                        nz(i)
                        and (d >= sd9 or sb)
                        or d >= sd9 + 30
                        and F[i][5] in ('Climb', 'StarFly', 'Swim', 'Launch', 'RedDash', 'Dash')
                        and nz(i, F[i][5])
                    ):
                        nx = i + 1
                        break  # 很久没有平常状态（羽毛里）就在别的状态里开
                if nx is None:
                    break
                starts.append(nx)
            if off:
                starts = starts[1:]
            HOR = {}
            if z.resets:  # 只从“归零点”开窗：进房、被首领弹开、进泡泡；一直搜到下一个归零点
                rs = [
                    i
                    for i in range(e + 1, ih)
                    if (F[i][5] == 'Launch' and F[i - 1][5] in ('Attract', 'Dummy'))
                    or (F[i][5] == 'Boost' and F[i - 1][5] != 'Boost')
                ]
                tch = [
                    i for i in range(e + 1, ih) if F[i][5] in ('Attract', 'Boost', 'Dummy') and F[i - 1][5] != F[i][5]
                ]
                i9 = next(
                    (
                        i
                        for i in range(e, ih)
                        if F[i][5] not in ('IntroJump', 'IntroWalk', 'IntroWakeUp', 'IntroRespawn', 'Dummy')
                    ),
                    e,
                )
                starts = [e if i9 <= e + 1 else i9 + 1] + [i + 1 for i in rs if i + 1 > i9 + 1]
                for a in starts:
                    b = next((q for q in tch if q > a + 3), ih)
                    HOR[a] = min(z.hor, round((Tm[b] - (Tm[a - 1] if a else 0)) / T) + 6)
            if z.igt:
                lo, hi = map(int, z.igt.split('-'))
                starts = [x for x in starts if lo <= (Tm[x - 1] if x else 0) / T <= hi]
                PLe = [e]
            starts = [x for x in starts if z.lo <= x < z.hi]
            E2 = {x: ext.pushfrom(F, Tm, e, x) for x in starts}
            more = {e} | set(E2.values())
            R = S0.ask(
                {
                    'batch': [
                        dict(
                            inputs=pack(H[:x]),
                            stop_on_death=False,
                            stop_on_room=False,
                            stop_on_cutscene=False,
                            rows='last',
                            player=True,
                        )
                        for x in sorted(set(starts) | more)
                    ]
                }
            )['results']
            PL = {x: r.get('player') for x, r in zip(sorted(set(starts) | more), R)}
            X = ext.load(ch, st, H, tol, z.tag)
            X['ch'] = ch
            X['sp'] = ext.spload(ch, st, H, e, ih, tol, z.tag) if 'spx=0' not in (z.x or '').split(',') else None
            cuts = [m[2] + 2 for m in mh if m[2] and m[2] + 2 < len(H)]
            PZ = ext.pauses(X, Tm)
            SR = Sim(ckpt(st, H[:e], f'{tmp}/e.json') if e else st)
            ge = Tm[e - 1] if e else 0
            WN = []
            info = {}
            fast9 = []
            for a in starts:
                if not PL.get(a):
                    continue
                b0 = Tm[a - 1] if a else 0
                Nx = round((Tm[ih] - b0) / T)
                hz = HOR.get(a, z.hor)
                ex = Nx <= hz + 10 and not last
                N = Nx if ex else min(hz, Nx - 1)
                idx = []
                q = max(0, a - 1)
                if N < 8:
                    continue
                for t in range(N + 1):
                    while q + 1 <= ih and Tm[q + 1] <= b0 + t * T + 5:
                        q += 1
                    idx.append(q)
                if max(abs(float(F[i][3] or 0)) for i in idx) > FASTX:
                    fast9.append(round(b0 / T))
                    continue
                hx = F[ih]
                dx = dy = 0
                if ex:
                    fe = hx if ev else F[mh[j][2]] if j < len(mh) and mh[j][2] else hx
                    dx, dy = (fe[1] or 0) - (hx[1] or 0), (fe[2] or 0) - (hx[2] or 0)
                ax, sg = ('x', 1 if dx >= 0 else -1) if abs(dx) >= abs(dy) else ('y', 1 if dy > 0 else -1)
                rw = [[float(v or 0) for v in F[i][1:5]] for i in idx]
                rw[0] = (
                    rw[0]
                    if a
                    else [float(PL[a]['Position'][k] + PL[a]['movementCounter'][k]) for k in (0, 1)]
                    + [float(v) for v in PL[a]['Speed']]
                )
                en = F[mh[j][2]] if ex and not ev and j < len(mh) and mh[j][2] else hx
                if ev and ex and hx[1] is None:
                    rw.pop()
                    en = F[ih - 1]  # 碰到的那一帧人物已经不在了：不对这一帧，按前一帧排名次
                WN.append(
                    dict(
                        a=a,
                        n=N,
                        ax=ax,
                        sg=sg,
                        rows=rw,
                        ok=dict(zip(AX, [[int(round(float(v or 0)))] for v in en[1:5]])),
                        spec={g: abs(float(en[1 + i] or 0) - float(hx[1 + i] or 0)) > 0.51 for i, g in enumerate(AX)},
                        scale={
                            g: max(1.0, abs(float(hx[3 + i] or 0)) / 60) if g in 'xy' else 10.83 if g == 'vx' else 15.0
                            for i, g in enumerate(AX)
                        },
                        exitwin=ex,
                        taus=list(range(6, N + 1)),
                        pa=PL[a],
                        **(dict(evt=ev['cond']) if ev else {}),
                    )
                )
                e2 = E2[a] if PL.get(E2[a]) else e
                pr = ext.pre(Tm, e2, a)
                w2 = ext.wnd(X, max(0, e2 - 1))
                (
                    e2 != e
                    and WN[-1].update(
                        e=e2,
                        pe=PL[e2],
                        **({'wne': w2 or [0, 0, 0, 0]} if w2 or ext.wnd(X, max(0, e - 1)) else {}),
                        **({'the': X['theo'][max(0, e2 - 1)]} if X.get('theo', {}).get(max(0, e2 - 1)) else {}),
                    )
                )
                ext.extra(X, idx, WN[-1], f'{tmp}/k{len(WN)}.trk', pr)
                ext.keyinfo(WN[-1], idx, H, PZ, pr, e2)
                ext.sprow(X, idx, WN[-1], a, z.B)
                (
                    z.resets
                    and a
                    and F[a - 1][5] == 'Launch'
                    and X['bb'].get(a - 1)
                    and F[a - 1][1] is not None
                    and abs(F[a - 1][1] - X['bb'][a - 1][0]) < 9
                    and WN[-1].update(lax=X['bb'][a - 1][0])
                )
                info[len(WN) - 1] = (a, N, ex, idx, round(b0 / T))
            J = dict(
                map=f'{DATA}/{ch}.map',
                room=name,
                state=st,
                plan=plan,
                e=e,
                lead=z.lead,
                maxd=maxd,
                core=ch[0] == '8',
                W=z.width,
                sec=z.sec,
                lanes=1,
                n_out=z.nx,
                B=z.B,
                per=z.per,
                mode=z.mode,
                al=z.al,
                cr=z.cr,
                minp=14,
                M=z.M,
                m_out=z.mout,
                mo=z.mo,
                strat=z.strat,
                pe=PL[e],
                wins=WN,
                **({'the': X['theo'][max(0, e - 1)]} if X.get('theo', {}).get(max(0, e - 1)) else {}),
                **({'wne': ext.wnd(X, max(0, e - 1))} if ext.wnd(X, max(0, e - 1)) else {}),
            )
            ev and J.update(n_out=ev.get('n', 600), gl=ev.get('gl', 1))
            J.update({k: float(v) for k, v in (q.split('=') for q in (z.x or '').split(',') if q)})
            if os.environ.get('TRACE'):  # 追踪一条已知解在束里的去向
                th = json.load(open(os.environ['TRACE']))
                q9 = [w for w in WN if w['a'] == th['win']]
                q9[0]['trace'] = pack(expand(th['window'])[th['win'] - e :])
                J['wins'] = q9
                info = {0: info[WN.index(q9[0])]}
            if os.environ.get('DUMPJ'):  # 只导出任务，不搜（修补用）
                import shutil

                dj = os.environ['DUMPJ']
                os.makedirs(dj, exist_ok=True)
                [shutil.copy(f'{tmp}/{q}', f'{dj}/{q}') for q in os.listdir(tmp) if '.trk' in q]
                open(f'{dj}/j.json', 'w').write(json.dumps(J).replace(tmp, dj))
                json.dump({str(k9): v9 for k9, v9 in info.items()}, open(f'{dj}/info.json', 'w'))
                SR.close()
                return j, out, 0
            J['fastx'] = FASTX
            json.dump(J, open(f'{tmp}/j.json', 'w'))
            rest()
            r = subprocess.run([FP, f'{tmp}/j.json', f'{tmp}/o.jsonl'], capture_output=True, text=True, cwd=ROOT)
            Q = [json.loads(l) for l in r.stdout.splitlines() if l.startswith('{')]
            os.environ.get('TRACE') and print(r.stderr if os.environ.get('TRACEALL') else r.stderr[-9000:])
            er = [l for l in (r.stderr or '').splitlines() if '模型不合' in l]
            if r.returncode < 0:  # 程序中途崩了：没轮到的窗口一个一个单独补跑，还崩的记下来（以前是不声不响丢掉）
                ol = [l for l in open(f'{tmp}/o.jsonl').read().split('\n') if l.startswith('{') and l.endswith('}')]
                bad9 = []
                mis = sorted(set(info) - {q['w'] for q in Q})
                ol = [l for l in ol if json.loads(l)['w'] not in mis]
                for k9 in mis:
                    json.dump(dict(J, wins=[WN[k9]]), open(f'{tmp}/j1.json', 'w'))
                    rest()
                    r1 = subprocess.run(
                        [FP, f'{tmp}/j1.json', f'{tmp}/o1.jsonl'], capture_output=True, text=True, cwd=ROOT
                    )
                    if r1.returncode < 0:
                        bad9.append(info[k9][4])
                        continue
                    Q += [dict(json.loads(l), w=k9) for l in r1.stdout.splitlines() if l.startswith('{')]
                    ol += [
                        json.dumps(dict(json.loads(l), w=k9), ensure_ascii=False)
                        for l in open(f'{tmp}/o1.jsonl')
                        if l.startswith('{')
                    ]
                    er += [l for l in (r1.stderr or '').splitlines() if '模型不合' in l]
                open(f'{tmp}/o.jsonl', 'w').write('\n'.join(ol) + '\n')
                print(f'程序崩过：{ch} {j} {name}，补跑了 {len(mis)} 个窗口，还崩的（起点计时）{bad9}', flush=True)
                out.append(
                    dict(ch=ch, j=j, room=name, 崩=bad9, 补跑=len(mis), **({'没搜成': len(bad9)} if bad9 else {}))
                )
            for q in Q:
                a, N, ex, idx, ig = info[q['w']]
                w = dict(ch=ch, j=j, room=name, a=a, igt=ig, N=N, ex=ex)
                w.update(
                    {k2: q[k2] for k2 in ('err', 'good', 'merge', 'moff', 'goals', 'best', 'sec', 'steps') if k2 in q}
                )
                out.append(w)
            tm = round(runsec() - t0, 1)
            C = []
            seen = set()
            for l in open(f'{tmp}/o.jsonl'):
                c = json.loads(l)
                a, N, ex, idx, ig = info[c['w']]
                i = idx[c['tau']] if 'tau' in c else ih
                f = H[e:a] + expand(c['inputs'])
                v = c['at'] if 'tau' in c else c['exit']
                key = (i, c['lead'], tuple(round(x, 3) for x in v), len(f), tuple(f[-3:]))
                if key in seen or i >= z.hi:
                    continue
                seen.add(key)
                C.append((c.get('off', c.get('gap', 0) + 0.25 * c.get('oth', 0)), c, i, f, a))
            C.sort(key=lambda v: v[0])
            if ev:
                k9 = collections.Counter()
                C = [
                    v
                    for _, _, v in sorted(
                        ((k9.update([v[1]['lead']]) or k9[v[1]['lead']], -v[1]['lead'], v) for v in C),
                        key=lambda q: q[:2],
                    )
                ]  # 各种“早几帧”轮着来，别只挑最像底稿的
            L = []
            res = dict(
                ch=ch,
                j=j,
                room=name,
                sum=1,
                **(
                    {'太快': len(fast9) + sum(q.get('err') == 9 for q in Q)}
                    if fast9 or any(q.get('err') == 9 for q in Q)
                    else {}
                ),
                win=len(WN),
                err=len(er),
                errs=er[:3],
                cand=len(C),
                fp=tm,
            )
            for o, c, i, f, a in C[: z.top]:
                cut = next(
                    (x for x in cuts if x > i + 3 and x < len(Tm) and (('tau' in c) or ev or x > (mh[j][2] or 0) + 3)),
                    min(len(H), len(Tm)) - 1,
                )
                L.append((o, c, i, cut, f, a))
            alive = []
            seen = set()
            tl = lambda c, i, e9=None, f=None: (
                touch.after(H, ev, e9, f) if ev and 'exit' in c else H[i + 1 : e9 + 1 if e9 is not None else None]
            )

            def first(L, ok):  # 先只放到再下一间开头：不死、还早的才放到章末。ok：哪几条过得去
                for i0 in range(0, len(L), 60):
                    part = L[i0 : i0 + 60]
                    RR = SR.ask(
                        {
                            'batch': [
                                dict(req(f + tl(c, i, cut, f), ch, stop_on_death=True, rows='last'), digest=True)
                                for o, c, i, cut, f, a in part
                            ]
                        }
                    )['results']
                    for (o, c, i, cut, f, a), x in zip(part, RR):
                        ld = round((Tm[cut] - ge - (x.get('time') or 0)) / T)
                        if ev and 'exit' in c and not touch.passed(ev, x):
                            continue
                        if (
                            x.get('stop') in ('death', 'error')
                            or x.get('ok') is False
                            or any(v[1] == 'death' for v in x.get('events') or [])
                        ):
                            continue
                        if x.get('stop') != 'done' and [x.get('stop'), x.get('detail')] != end:
                            continue
                        key = (x.get('digest'), ld)
                        if ld < 1:
                            continue
                        ok.add((i, len(f), c['w'], id(c)))
                        if key in seen:
                            continue
                        p9 = (x.get('frames') or [[]])[-1]
                        h9 = F[cut] if cut < len(F) else []
                        far = (
                            len(p9) > 2
                            and len(h9) > 2
                            and None not in (p9[1], p9[2], h9[1], h9[2])
                            and abs(p9[1] - h9[1]) + abs(p9[2] - h9[2]) > 6
                        )  # 过了下一间开头却不在人类那个位置：多半被门、剧情拦过，排到最后再试
                        seen.add(key)
                        alive.append((ld, o + (9 if far else 0), c, i, cut, f, a))

            ok = set()
            first(L, ok)
            L2 = []
            for o, c, i, cut, f, a in L:  # 直接接回去不行、接口上按键又对不上的，换几种接法再试（joint.py）
                if len(L2) >= JN:
                    break
                if (i, len(f), c['w'], id(c)) in ok or ev and 'exit' in c:
                    continue
                for nm, f2, i2 in joins(f, H, i):
                    if i2 + 3 < len(Tm):
                        L2.append(
                            (
                                o,
                                dict(c, 接=nm),
                                i2,
                                next(
                                    (
                                        x
                                        for x in cuts
                                        if x > i2 + 3 and x < len(Tm) and (('tau' in c) or x > (mh[j][2] or 0) + 3)
                                    ),
                                    min(len(H), len(Tm)) - 1,
                                ),
                                f2,
                                a,
                            )
                        )
            n9 = len(alive)
            t9 = runsec()
            L2 and first(L2, ok)
            res.update(换接法=[len(L2), len(alive) - n9, round(runsec() - t9, 1)])  # 试了几条、过得去几条、几秒
            rk = collections.Counter()
            alive.sort(key=lambda v: v[1])
            od = []
            for v in alive:
                od.append((rk[v[0]], -v[0]))
                rk[v[0]] += 1  # 各种“早几帧”轮着来，同一种里最像的先
            alive = [v for _, v in sorted(zip(od, alive), key=lambda q: q[0])]
            died = []
            hits = []
            lg = collections.Counter()
            res.update(tested=len(L), alive=len(alive))
            for ld, o, c, i, cut, f, a in alive[: z.full]:
                y = SR.ask(
                    dict(
                        req(f + tl(c, i, None, f), ch, rows='last', death_cause=True),
                        stop_on_death=not (tq and e < max(re_)),
                    )
                )
                q = judge(y, end)
                g = round((Fin - ge - (y.get('time') or 0)) / T) if q['ok'] else None
                if g is not None and g >= 1:
                    fr = H[:e] + f + tl(c, i, None, f)
                    y = S0.ask(dict(req(fr, ch, rows='last', death_cause=True), stop_on_death=not tol))
                    q2 = judge(y, end)
                    g2 = round((Fin - (y.get('time') or 0)) / T) if q2['ok'] else None
                    if g2 and g2 >= 1 and not (j == 0 and ch in FALSE0):
                        p = f"{PO}/hits/{tag}_scan_{j}_{name}_{g2}_{hashlib.sha1(chr(10).join(fr).encode()).hexdigest()[:8]}.json"
                        json.dump(
                            dict(
                                ch=ch,
                                plan=plan,
                                k=j,
                                gain=g2,
                                inputs=pack(fr),
                                window=pack(
                                    f
                                    + (
                                        tl(c, i)[: max(0, ev['p'] - i - 1)]
                                        if ev and 'exit' in c and ev.get('p')
                                        else []
                                    )
                                ),
                                a=e,
                                tail=ev['p'] - 1 if ev and 'exit' in c and ev.get('p') else i,
                                tau=c.get('tau'),
                                win=a,
                                **({'接': c['接']} if '接' in c else {}),
                            ),
                            open(p, 'w'),
                        )
                        hits.append([g2, p])
                        if len(hits) == 1:
                            print(
                                f'HIT {ch} {name}（第 {j} 间）窗口 {a}：整章快 {g2} 帧（从章首真按键回放） {p}',
                                flush=True,
                            )
                        if len(hits) >= 6:
                            break
                else:
                    died.append(
                        dict(
                            lead=ld,
                            off=round(o, 3),
                            kind=('合并' if 'tau' in c else '出房') + ('，' + c['接'] if '接' in c else ''),
                            cause=q.get('cause'),
                            n=q.get('n'),
                            stop=q.get('stop'),
                            i=i,
                            a=a,
                            fr=pack(f),
                        )
                    )
                    if ev and 'exit' in c:
                        continue  # 碰到剧情的走法不算局部省帧：后面还隔着一段剧情
                    if phase_dead(q.get('cause')) and lg[ld, 1] < 8 and lg[ld] < 2 and not (j == 0 and ch in FALSE0):
                        lg[ld, 1] += 1
                        if local_gain(st, ch, S0, H, H[:e] + f, i, end, tol, tmp):
                            lg[ld] += 1
                            keep(ch, tag, j, name, ld, e, i, f, plan)
                            res['local'] = res.get('local', 0) + 1
                            print(f'局部 {ch} {j} {name} 早 {ld} 帧（只差时钟相位）', flush=True)
            if ev:
                ev['got'] = [(f, c['lead'], c['gap'] + 0.25 * c['oth']) for o, c, i, cut, f, a in L if 'exit' in c]
            res.update(
                hits=hits,
                died=died[:8],
                sec=round(runsec() - t0, 1),
                moff=min(
                    [w['moff'] for w in out if w.get('moff', -1) >= 0] or [None], key=lambda v: 9 if v is None else v
                ),
                w=[
                    [w['igt'], w['N'], 0 if w.get('err') else (w.get('good') or w['N']), w.get('moff')]
                    for w in out
                    if 'igt' in w
                ],
            )
            out.append(res)
            save(tag, res)
            SR.close()
    except Exception as x:
        import traceback

        w = dict(ch=ch, j=j, bad=repr(x)[:300], trace=traceback.format_exc()[-900:])
        out.append(w)
        save(tag, w)
    return j, out, round(runsec() - t0, 1)


def save(tag, w):
    with open(f'{PO}/scan/{tag}.jsonl', 'a') as f:
        f.write(json.dumps(w, ensure_ascii=False) + '\n')


def parser():
    p = argparse.ArgumentParser()
    p.add_argument('ch')
    p.add_argument('--rooms')
    p.add_argument('--stride', type=int, default=3)
    p.add_argument('--hor', type=int, default=54)
    p.add_argument('--width', type=int, default=8000)
    p.add_argument('--M', type=int, default=10)
    p.add_argument('--mout', type=int, default=120)
    p.add_argument('--nx', type=int, default=60)
    p.add_argument('--mo', type=float, default=2.2)
    p.add_argument('--top', type=int, default=2500)
    p.add_argument('--full', type=int, default=80)
    p.add_argument('--B', type=float, default=14)
    p.add_argument('--lead', type=int, default=1)
    p.add_argument('--plan')
    p.add_argument('--tag')
    p.add_argument('--al', type=float, default=0.15)
    p.add_argument('--cr', type=float, default=0.125)
    p.add_argument('--per', type=int, default=2)
    p.add_argument('--igt')
    p.add_argument('--dump')
    p.add_argument('--mode', type=int, default=2)
    p.add_argument('--resets', type=int, default=0)
    p.add_argument('--sec', type=float, default=40)
    p.add_argument('--strat', type=float, default=0)
    p.add_argument('--x')  # 额外参数 名=数,…
    p.add_argument('--lo', type=int, default=0)
    p.add_argument('--hi', type=int, default=1 << 30)  # 只许改 [lo, hi) 这一段（稿子里第几帧）
    return p


def main():
    z = parser().parse_args()
    st = CH[z.ch]['start']
    plan = os.path.abspath(z.plan) if z.plan else f'{DATA}/{z.ch}.json'
    H = expand(json.load(open(plan))['inputs'])
    tol = z.ch in TOL
    os.makedirs(f'{PO}/scan', exist_ok=True)
    with Sim(st) as s:
        rh = s.ask(dict(req(H, z.ch), stop_on_death=not tol))
    mh = rooms(rh)
    J = list(range(len(mh) + 1))
    if z.rooms:
        J = [
            j
            for r in z.rooms.split(',')
            for j in (range(int(r.split('-')[0]), int(r.split('-')[1]) + 1) if '-' in r else [int(r)])
            if j <= len(mh)
        ]
    J = [j for j in J if (mh[j - 1][1] if j else None) not in SKIP.get(z.ch, set())]
    tot = collections.Counter()
    with ProcessPoolExecutor(int(os.environ.get('JOB_THREADS', 1))) as ex:
        for j, o, sec in ex.map(scan_room, [(z.ch, st, H, j, tol, plan, z) for j in J]):
            s = next((w for w in o if w.get('sum')), None)
            bd = [w['bad'] for w in o if 'bad' in w]
            if not s:
                print(z.ch, j, '坏', bd[:1], f'| {sec}s', flush=True)
                continue
            tot.update(
                win=s['win'],
                err=s['err'],
                part=sum(bool(w.get('good')) for w in o),
                alive=s['alive'],
                hits=len(s['hits']),
                rooms=1,
            )
            print(
                f"{z.ch} {j} {s['room']} 窗口{s['win']} 不合{s['err']} 只前段{sum(bool(w.get('good')) for w in o)} 候选{s['cand']} 测{s['tested']} 活过下一间{s['alive']} 做成{[h[0] for h in s['hits']]} 最像{s['moff']} "
                + (
                    f"死因 {collections.Counter(str(((v['cause'] or [None]) + [None])[1] or (v['cause'] or [None])[0])[:50] for v in s['died']).most_common(2)} "
                    if s['died']
                    else ''
                )
                + (s['errs'][0][5:110] if s['err'] else '')
                + f'| 搜{s["fp"]}s 共{sec}s',
                flush=True,
            )
    print('合计', dict(tot), flush=True)


if __name__ == '__main__':
    main()
