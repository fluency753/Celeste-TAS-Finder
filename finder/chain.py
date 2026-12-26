"""连间搜索：从人类某一间的进房状态出发，一间一间往后搜，带着一批“不比人类晚、但状态不同”的进房状态（更快、更高、早几帧……），
看哪一间能把它变成早 1 帧以上，再照抄人类后文放到章末。单看一间房时人类已经最快，连着看才看得出来的省帧靠它。
用法：python3 finder/chain.py 章 起-止[,起-止] [--width 80000] [--roots 300] [--B 16] [--n 1500] [--plan 计划 --tag 名]
每间房：轻量模型搜，真模拟器复核。模型只在前一段对得上的房间，只收“和人类晚 1 帧以上的某一刻几乎一样”的合并。输出 work/chain/<名>_<起>.json，做成的写进 work/hits/。"""

import sys, os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from clk import runsec
from relay import *
from scan import FP, FALSE0, SKIP, JN, FASTX
from joint import joins
from local import *
import ext, shutil
from touch import touches, after, passed
import random


def ft(z):
    return f't{z.frm}' if getattr(z, 'frm', 0) else ''


class Chain(Relay):
    def split(s):
        """房间中间碰到剧情的，在那里再分一截：前一截到“碰到”为止（碰到就算出房），后一截从交还操作那一帧起。s.at：第几间 → 第一截排第几"""
        R = s.mh
        M = []
        s.at = []
        TT = [t for t in touches(s.ch, s.st, s.H, s.rh, R) if t['cond']] if s.z.cs else []
        tm = lambda i: round(s.Tm[min(i, len(s.Tm) - 1)] / T)
        for j in range(len(R) + 1):
            s.at.append(len(M))
            L = [t for t in TT if t['j'] == j]
            for k, t in enumerate(L):
                if t.get('auto') and k + 1 == len(L) and j < len(R) and R[j][2] is not None:
                    M.append([t['i'], R[j][1], R[j][2], tm(t['i']), R[j][4], [11, 0] + t['cond'][2:], t])
                    break
                end = (
                    t['end']
                    if t['end'] is None or all(s.Tm[i] > s.Tm[i - 1] for i in (t['end'], t['end'] + 1) if i < len(s.Tm))
                    else None
                )  # 交还操作以后计时没马上走的，不往后接
                if end is None and (k + 1 < len(L) or j < len(R)):
                    break  # 接不上后面的，只有最后一处才分
                M.append(
                    [
                        t['i'],
                        t['to'],
                        end,
                        tm(t['i']),
                        None if end is None else tm(end),
                        [10, 0] if t['cond'][0] == 10 else t['cond'],
                        t,
                    ]
                )  # 弹射的次数从这一截开头数起
            if j < len(R) and not (M and len(M[-1]) > 5 and M[-1][2] == R[j][2]):
                M.append(R[j])
        s.mh = M

    def prep(s, j0):
        H, Tm, mh = s.H, s.Tm, s.mh
        e0 = mh[j0 - 1][2] + 1 if j0 else 0
        s.a = e0
        s.base = Tm[e0 - 1] if e0 else 0
        s.sw = Sim(ckpt(s.st, H[:e0], f'{s.tmp}/w.json') if e0 else s.st)
        s.end = [s.rh['stop'], s.rh['detail']]
        s.Fin = Tm[-1]
        s.cuts = [m[2] + 2 for m in mh if m[2] and m[2] + 2 < len(H)]
        s.S0 = Sim(s.st)
        s.X = ext.load(s.ch, s.st, H, s.tol, s.z.tag)
        re_ = [v[0] - s.F[0][0] for v in s.rh.get('events') or [] if v[1] == 'reenter']
        s.tq = s.tol and bool(re_) and e0 < max(re_)
        s.seenm = set()
        s.carry = collections.defaultdict(list)  # carry：照抄原稿就活着走完、还早着的，当成那一间的出房，接着往后搜

    def go(s, j0, j1, pick=None):
        """pick：别处来的一批进房状态（换走法用），这时接着用原来的起点"""
        z = s.z
        H, Tm = s.H, s.Tm
        mh = s.mh
        o = s.o
        fresh = pick is None
        if fresh:
            s.prep(j0)
            pick = []
            o.update(j0=j0, j1=j1, rooms=[])
        e0 = s.a
        for j in range(j0, min(j1, len(mh)) + 1):
            if j and mh[j - 1][2] is None or getattr(s, 'onlypick', False) and not pick:
                break  # onlypick：cut.py 用，早到的走光了就停，不再从底稿自己的进房状态接着搜
            cd = mh[j][5] if j < len(mh) and len(mh[j]) > 5 else None
            fin = j < len(mh) and mh[j][2] is None and bool(cd)
            last = j >= len(mh) or mh[j][2] is None and not fin
            ih = mh[j][0] if j < len(mh) else min(len(H), len(Tm)) - 1
            e = mh[j - 1][2] + 1 if j else 0
            nm = s.name(j)
            lv = dict(j=j, room=nm, igt=round((Tm[e - 1] if e else 0) / T))
            o['rooms'].append(lv)
            t1 = runsec()
            i9 = next(
                (
                    i
                    for i in range(e, ih)
                    if s.F[i][5] not in ('IntroJump', 'IntroWalk', 'IntroWakeUp', 'IntroRespawn', 'Dummy')
                ),
                e,
            )
            if i9 > e + 1:
                e = i9 + 1
                pick = []
                lv['shift'] = 1  # 进房时还不能操作：从能操作的第一帧起搜
            if nm in SKIP.get(s.ch, ()):
                lv['skip'] = 1
                pick = []
                continue
            if runsec() - s.t0 > z.total:
                lv['stop'] = '到时间'
                break
            hp = state_at(s.S0, H, e - 1)['player'] if e else s.S0.ask(dict(inputs=[], player=True))['player']
            b0 = Tm[e - 1] if e else 0
            N = round((Tm[ih] - b0) / T)
            ex = not last and N <= z.long
            Nn = N if ex else min(N - 1, z.long)
            idx = []
            q = max(0, e - 1)
            if Nn < (2 if cd else 6):
                pick = []
                continue
            tail = None  # 起头这间太长：从出房前两百多帧的地方起搜，照样搜到出房
            if fresh and j == j0 and not last and N > (z.frm or z.long) and z.tail:
                tail = next(
                    (
                        i + 1
                        for i in range(e + 1, ih - 12)
                        if Tm[ih] - Tm[i] <= (z.frm or z.long) * T
                        and Tm[i] > Tm[i - 1]
                        and Tm[i + 1] > Tm[i]
                        and s.F[i][5] == 'Normal'
                    ),
                    None,
                )
                if tail:
                    b0 = Tm[tail - 1]
                    N = Nn = round((Tm[ih] - b0) / T)
                    ex = True
                    q = tail - 1
                    hp0, hp = hp, state_at(s.S0, H, tail - 1)['player']
                    lv['tail'] = tail - e
            for t in range(Nn + 1):
                while q + 1 <= ih and Tm[q + 1] <= b0 + t * T + 5:
                    q += 1
                idx.append(q)
            F = s.F
            hx = F[ih] if F[ih][1] is not None else F[ih - 1]
            en = F[mh[j][2]] if ex and not cd else hx
            dx, dy = en[1] - hx[1], en[2] - hx[2]
            ax, sg = ('x', 1 if dx >= 0 else -1) if abs(dx) >= abs(dy) else ('y', 1 if dy > 0 else -1)
            J = dict(
                map=f'{DATA}/{s.ch}.map',
                room=nm,
                state=s.st,
                plan=s.plan,
                e=e,
                a=e,
                n=Nn,
                lead=1,
                gl=0,
                chain=1,
                ax=ax,
                sg=sg,
                maxd=max([f[6] for f in F[e : ih + 1] if f[6] is not None] + ([d0st(s.st)] if not e else []) or [1]),
                core=s.ch[0] == '8',
                rows=(
                    [[float(v or 0) for v in F[i][1:5]] for i in idx]
                    if e or tail
                    else [
                        [float(hp['Position'][k9] + hp['movementCounter'][k9]) for k9 in (0, 1)]
                        + [float(v) for v in hp['Speed']]
                    ]
                    + [[float(v or 0) for v in F[i][1:5]] for i in idx[1:]]
                ),
                ok=dict(zip(AX, [[int(round(float(v or 0)))] for v in en[1:5]])),
                spec={g: abs(float(en[1 + i] or 0) - float(hx[1 + i] or 0)) > 0.51 for i, g in enumerate(AX)},
                scale={
                    g: max(1.0, abs(float(hx[3 + i] or 0)) / 60) if g in 'xy' else 10.83 if g == 'vx' else 15.0
                    for i, g in enumerate(AX)
                },
                W=z.width if N <= 160 else z.width * 2 // 3,
                sec=z.sec,
                lanes=1,
                n_out=z.n,
                B=z.B,
                per=2,
                mode=2,
                exitwin=ex,
                minp=14,
                taus=list(range(4, Nn + 1)),
                M=6,
                m_out=700,
                mo=2.2,
                pa=hp,
                pe=hp,
            )
            if tail:
                J.update(a=tail, pe=hp0)
                pr9 = ext.pre(Tm, e, tail)
                ext.extra(s.X, idx, J, f'{s.tmp}/k.trk', pr9)
                ext.keyinfo(J, idx, H, ext.pauses(s.X, Tm), pr9)
            else:
                ext.extra(s.X, idx, J, f'{s.tmp}/k.trk')
            if 'spx=0' not in (z.x or '').split(','):
                s.X['sp'] = ext.spload(s.ch, s.st, H, e, ih, s.tol, s.z.tag)
                ext.sprow(s.X, idx, J, tail or e, z.B)
            for q9 in (z.x or '').split(','):  # 另加的搜索参数
                if q9:
                    J[q9.split('=')[0]] = float(q9.split('=')[1])
            if (
                j and len(mh[j - 1]) > 6 and mh[j - 1][5][0] in (10, 11) and not mh[j - 1][6].get('auto')
            ):  # 刚被弹出来：人往弹射那儿的横坐标靠，这个数模拟器不给，从录下来的弹射位置拿
                z9 = s.X['bb'].get(mh[j - 1][0] - 1) or s.X['bb'].get(mh[j - 1][0])
                if z9:
                    J['lax'] = z9[0]
            if cd and ex:
                J['evt'] = cd
                if F[ih][1] is None:
                    J['rows'].pop()  # 时间跳跃的那一帧人物已经不在了，不对这一帧
            if z.wave and j == j0 and ex:
                J.update(mode=3, W=z.wave, gl=1, sec=z.sec * 4, slack=z.slack)
                lv['wave'] = 1  # 整间铺开搜，不跟原稿的路线
            if max(abs(float(F[i][3] or 0)) for i in idx) > FASTX:
                lv['err'] = f'底稿横速超过 {FASTX:.0f}，跳过'
                pick = []
                continue
            roots = [dict(p=hp, lead=0, fr=H[e0 : tail or e], dig=None)] + pick
            with open(f'{s.tmp}/r.jsonl', 'w') as f:
                [
                    f.write(
                        json.dumps(
                            dict(player=u['p'], lead=u['lead'], **({'theo': u['theo']} if u.get('theo') else {}))
                        )
                        + '\n'
                    )
                    for u in roots
                ]
            if not tail:
                J['roots'] = f'{s.tmp}/r.jsonl'
            J['fastx'] = FASTX
            json.dump(J, open(f'{s.tmp}/j.json', 'w'))
            if os.environ.get('DUMPC'):  # 只导出任务（查问题用）
                dj = os.environ['DUMPC']
                os.makedirs(dj, exist_ok=True)
                [
                    shutil.copy(f'{s.tmp}/{q9}', f'{dj}/{q9}')
                    for q9 in os.listdir(s.tmp)
                    if os.path.isfile(f'{s.tmp}/{q9}')
                ]
                open(f'{dj}/j.json', 'w').write(json.dumps(J).replace(s.tmp, dj))
                return o
            rest()
            r = subprocess.run([FP, f'{s.tmp}/j.json', f'{s.tmp}/o.jsonl'], capture_output=True, text=True, cwd=ROOT)
            if r.returncode:
                lv['err'] = f'码{r.returncode} ' + (r.stderr or '')[-170:].strip()
                pick = []
                if r.returncode < 0:  # 负的：中途被系统杀了，不是“不合”
                    lv['没搜成'] = r.returncode
                if os.environ.get('KEEPJ'):
                    shutil.copy(f'{s.tmp}/j.json', os.environ['KEEPJ'])
                    shutil.copy(f'{s.tmp}/r.jsonl', os.environ['KEEPJ'] + '.r')
                continue
            q = json.loads(r.stdout.strip().splitlines()[-1])
            lv.update(
                N=Nn,
                ex=ex,
                roots=len(roots),
                good=q['good'],
                goals=q['goals'],
                leads=q['leads'],
                merge=q['merge'],
                moff=q['moff'],
                full=q['full'],
                sec=q['sec'],
            )
            C = [json.loads(l) for l in open(f'{s.tmp}/o.jsonl')]
            mg = [c for c in C if 'tau' in c]
            gx = [c for c in C if 'exit' in c]
            lv['hits'] = s.merges(j, e, idx, ih, mg, roots, lv)
            if lv['hits']:
                pick = []
                lv.update(done=1, t=round(runsec() - t1, 1))
                continue  # 做成了：记下，下一间从人类进房状态接着搜
            cy = (
                [
                    (dict(lead=l9, root=0, gap=g9, oth=0.0, exit=[], cp=1), f9)
                    for f9, l9, g9 in sorted(s.carry.pop(j, []), key=lambda v: (-v[1], v[2]))[:400]
                ]
                if not last
                else []
            )
            lv['照抄过来'] = len(cy)
            if (not ex and not cy) or q['good']:
                pick = []
                lv['t'] = round(runsec() - t1, 1)
                continue
            if fin:  # 碰到就算完：早碰到的直接放到结尾
                E1 = sorted((c for c in gx if c['lead'] >= 1), key=lambda c: (-c['lead'], c['gap'] + 0.25 * c['oth']))
                lv['hits'] = (
                    s.tails(
                        j,
                        ih,
                        [(roots[c['root']]['fr'] + expand(c['inputs']), c['lead'], c['gap']) for c in E1[:300]],
                        lv,
                    )
                    if E1
                    else 0
                )
                pick = []
                lv['t'] = round(runsec() - t1, 1)
                continue
            # 出房的：真模拟器放到下一间进房，留下真的
            U, bad = s.exits(
                j, ih, [(c, roots[c['root']]['fr'] + expand(c['inputs'])) for c in (gx if ex else [])] + cy, lv
            )
            lv.update(real=len(U), bad=bad, rl=dict(collections.Counter(u['lead'] for u in U)))
            E1 = sorted((u for u in U if u['lead'] >= 1), key=lambda u: u['c']['gap'] + 0.25 * u['c']['oth'])
            nh = s.tails(j, ih, [(u['f0'], u['lead'], u['c']['gap']) for u in E1[:300]], lv) if E1 else 0
            if nh:
                pick = []
                lv.update(done=1, t=round(runsec() - t1, 1))
                continue
            pick, A = s.choose(U, E1, j, ax, sg)
            lv['t'] = round(runsec() - t1, 1)
            lv['bestlead'] = A[0]['lead'] if A else None
            if A:
                lv['ex_best'] = [dict(lead=u['lead'], at=u['c'].get('exit'), fr=pack(u['fr'])) for u in A[:3]]
        s.pick = pick
        if fresh and not getattr(s, 'hold', False):
            s.sw.close()
            s.S0.close()
        return o

    def rest9(
        s, j, i, c=None, f=None
    ):  # 第 j 截出去以后照抄底稿到第 c 帧；出去是碰到剧情的，暂停之前那一两帧只留方向键
        m = s.mh[j] if j < len(s.mh) else []
        return after(s.H, m[6], c, f) if len(m) > 6 and i == m[0] else s.H[i + 1 : None if c is None else c + 1]

    def exits(s, j, ih, L, lv):
        """出房的走法放回真模拟器，接上原稿换房那几帧，留下进得了下一间、不比原稿晚的"""
        H, Tm, mh = s.H, s.Tm, s.mh
        tr9 = {}
        tr = lambda f: (
            s.rest9(j, ih, mh[j][2], f)
            if len(mh[j]) > 6 and mh[j][6].get('auto')
            else tr9.setdefault(0, s.rest9(j, ih, mh[j][2]))
        )
        U = []
        seen = set()
        bad = 0
        hd = state_at(s.S0, H, mh[j][2])
        f9 = s.F[0][0]
        n9 = sum(
            v[1] in ('cutscene_end', 'time_jump') and s.a <= v[0] - f9 <= mh[j][2] for v in s.rh.get('events') or []
        )
        L = sorted(L, key=lambda v: v[0]['root'])
        for i in range(0, len(L), NB):
            R = s.sw.ask(
                {
                    'batch': [
                        dict(
                            req(f + tr(f), s.ch, stop_on_death=True, rows='last'),
                            player=True,
                            clock=True,
                            digest=True,
                            **(dict(track_fields=ext.seek.THF) if s.X.get('theo') else {}),
                        )
                        for _, f in L[i : i + NB]
                    ]
                }
            )['results']
            for (c, f), x in zip(L[i : i + NB], R):
                p = x.get('player')
                ld = round((Tm[mh[j][2]] - s.base - x.get('time', 0)) / T) if p else -9
                if (
                    not p
                    or len(mh[j]) > 5
                    and (
                        not passed(dict(mh[j][6], ends=n9), x)
                        or p.get('StateMachine.State') != hd['player'].get('StateMachine.State')
                    )
                    or x.get('stop') != 'done'
                    or x.get('transitioning')
                    or x.get('room') != mh[j][1]
                    or ld < 0
                ):
                    bad += 1
                    if len(lv.setdefault('badex', [])) < 6:
                        lv['badex'].append(
                            dict(
                                stop=[x.get('stop'), x.get('detail')],
                                room=x.get('room'),
                                count=x.get('count'),
                                n=len(f),
                                lead=c['lead'],
                                root=c['root'],
                                ld=ld,
                                exit=c.get('exit') or c.get('at'),
                                fr=pack(f),
                            )
                        )
                    continue
                if (ld, x['digest']) in seen or (ld == 0 and x['digest'] == hd['digest']):
                    continue
                seen.add((ld, x['digest']))
                U.append(
                    dict(
                        p=p,
                        lead=ld,
                        fr=f + tr(f),
                        f0=f,
                        dig=x['digest'],
                        c=c,
                        clock=x['clock'],
                        dw=x['digestWorld'],
                        theo=ext.seek.theoat(x),
                    )
                )
        return U, bad

    def choose(s, U, E1, j, ax, sg):
        v = lambda u: u['p']['Speed'][0] * sg if ax == 'x' else u['p']['Speed'][1] * sg
        n = s.z.roots
        r9 = random.Random(j)
        # 早几十上百帧的多半是没做该做的事（没拿钥匙、没碰开关）直接走了，只带少数几个，别占满名额
        far = [u for u in U if u['lead'] > 60]
        if len(far) > n // 20:
            keep = {id(u) for u in r9.sample(far, n // 20)}
            U = [u for u in U if u['lead'] <= 60 or id(u) in keep]
        A = sorted(U, key=lambda u: (u['lead'] > 60, -u['lead'], -v(u)))
        top = A[: n // 3] + E1[: n // 4] + sorted((u for u in U if u['lead'] == 0), key=lambda u: -v(u))[: n // 5]
        ids = {id(u) for u in top}
        rest = [u for u in U if id(u) not in ids]
        pick = []
        [pick.append(u) for u in top if all(u is not w for w in pick)]
        pick += r9.sample(rest, min(len(rest), max(0, n - len(pick))))
        return pick, A

    def merges(s, j, e, idx, ih, mg, roots, lv):
        L = []
        for c in mg:
            i = idx[c['tau']]
            f = roots[c['root']]['fr'] + expand(c['inputs'])
            k = (i, c['lead'], tuple(round(v, 3) for v in c['at']), c['root'])
            if k in s.seenm:
                continue
            s.seenm.add(k)
            L.append((f, i, c['off'], c['lead']))
        L.sort(key=lambda v: v[2])
        return s.tail2(j, L[:700], lv, '合并')

    def tails(s, j, ih, U, lv):
        return s.tail2(j, [(f, ih, g, ld) for f, ld, g in U], lv, '出房')

    def tail2(s, j, L, lv, kind):
        """接人类后文：先放到再下一间进房，活着且还早的放到章末"""
        H, Tm = s.H, s.Tm
        al = []
        seen = set()
        L.sort(key=lambda v: v[0][:200])

        def first(L, ok):  # 先放到再下一间进房。ok：哪几条过得去
            for a in range(0, len(L), 60):
                part = [
                    (
                        f,
                        i,
                        g,
                        ld,
                        next(
                            (
                                x
                                for x in s.cuts
                                if x > i + 3 and x < len(Tm) and (kind == '合并' or x > (s.mh[j][2] or 0) + 3)
                            ),
                            min(len(H), len(Tm)) - 1,
                        ),
                    )
                    for f, i, g, ld in L[a : a + 60]
                ]
                R = s.sw.ask(
                    {
                        'batch': [
                            dict(
                                req(
                                    f + s.rest9(j if kind == '出房' else 10**9, i, c, f),
                                    s.ch,
                                    stop_on_death=True,
                                    rows='last',
                                ),
                                digest=True,
                            )
                            for f, i, g, ld, c in part
                        ]
                    }
                )['results']
                for (f, i, g, ld, c), x in zip(part, R):
                    l2 = round((Tm[c] - s.base - (x.get('time') or 0)) / T)
                    if (
                        x.get('ok') is False
                        or x.get('stop') in ('death', 'error')
                        or any(v[1] == 'death' for v in x.get('events') or [])
                        or l2 < 1
                        or (x.get('stop') != 'done' and [x.get('stop'), x.get('detail')] != s.end)
                    ):
                        continue
                    ok.add(id(f))
                    if (x.get('digest'), l2) in seen:
                        continue
                    seen.add((x.get('digest'), l2))
                    al.append((l2, g, f, i))
                    k9 = next((k for k in range(len(s.mh)) if s.mh[k][2] is not None and s.mh[k][2] + 2 == c), None)
                    if k9 is not None and s.mh[k9][0] >= i:
                        s.carry[k9].append((f + s.rest9(j if kind == '出房' else 10**9, i, s.mh[k9][0], f), l2, g))

        ok = set()
        first(L, ok)
        n9 = len(al)
        L2 = []
        if kind == '合并' or not (
            j < len(s.mh) and len(s.mh[j]) > 5
        ):  # 直接接回去不行、接口上按键又对不上的，换几种接法再试（joint.py）
            for f, i, g, ld in sorted((v for v in L if id(v[0]) not in ok), key=lambda v: v[2]):
                if len(L2) >= JN:
                    break
                L2 += [(f2, i2, g, ld) for nm, f2, i2 in joins(f, H, i) if i2 + 3 < len(Tm)]
        if L2:
            t9 = runsec()
            L2.sort(key=lambda v: v[0][:200])
            first(L2, ok)
            lv[f'{kind}换接法'] = [len(L2), len(al) - n9, round(runsec() - t9, 1)]
        lv[f'{kind}测'] = len(L)
        lv[f'{kind}活'] = len(al)
        al.sort(key=lambda v: v[1])
        died = []
        n = 0
        lg = collections.Counter()
        for l2, g, f, i in al[:60]:
            t9 = s.rest9(j if kind == '出房' else 10**9, i, None, f)
            y = s.sw.ask(dict(req(f + t9, s.ch, rows='last', death_cause=True), stop_on_death=not s.tq))
            q = judge(y, s.end)
            gg = round((s.Fin - s.base - (y.get('time') or 0)) / T) if q['ok'] else None
            if gg is not None and gg >= 1:
                fr = H[: s.a] + f + t9
                y = s.S0.ask(dict(req(fr, s.ch, rows='last', death_cause=True), stop_on_death=not s.tol))
                q2 = judge(y, s.end)
                g2 = round((s.Fin - (y.get('time') or 0)) / T) if q2['ok'] else None
                if g2 and g2 >= 1 and not (s.a == 0 and s.ch in FALSE0):
                    m9 = s.mh[j] if kind == '出房' and j < len(s.mh) else []
                    p9 = m9[6]['p'] if len(m9) > 6 and i == m9[0] and m9[6].get('p') else i + 1
                    p = f"{PO}/hits/{s.z.tag or s.ch}_chain_{s.o['j0']}{ft(s.z)}_{j}_{s.name(j)}_{g2}_{hashlib.sha1(chr(10).join(fr).encode()).hexdigest()[:8]}.json"
                    json.dump(
                        dict(
                            ch=s.ch,
                            plan=s.plan,
                            k=j,
                            gain=g2,
                            inputs=pack(fr),
                            window=pack(f + t9[: p9 - i - 1]),
                            a=s.a,
                            tail=p9 - 1,
                            kind=kind,
                        ),
                        open(p, 'w'),
                    )
                    s.o['hits'].append([g2, p])
                    n += 1
                    if n == 1:
                        print(
                            f'HIT {s.ch} 从第 {s.o["j0"]} 间起连搜，第 {j} 间 {s.name(j)} {kind}：整章快 {g2} 帧（从章首真按键回放） {p}',
                            flush=True,
                        )
                    if n >= 5:
                        break
            else:
                died.append(dict(lead=l2, off=round(g, 3), cause=q.get('cause'), n=q.get('n'), i=i, fr=pack(f)))
                if (
                    phase_dead(q.get('cause'))
                    and not (kind == '出房' and j < len(s.mh) and len(s.mh[j]) > 5)
                    and lg[l2, 1] < 8
                    and lg[l2] < 2
                    and not (s.a == 0 and s.ch in FALSE0)
                ):  # 只是相位不对？
                    lg[l2, 1] += 1
                    if local_gain(s.st, s.ch, s.S0, H, H[: s.a] + f, i, s.end, s.tol, s.tmp):
                        lg[l2] += 1
                        keep(s.ch, s.z.tag or s.ch, j, s.name(j), l2, s.a, i, f, s.plan)
                        lv['局部'] = lv.get('局部', 0) + 1
                        print(f'局部 {s.ch} {j} {s.name(j)} 早 {l2} 帧（只差时钟相位）', flush=True)
        if died:
            lv.setdefault('died', []).extend(died[:4])
        return n


def wchain(a):
    ch, st, H, seg, tol, plan, z = a
    t0 = runsec()
    try:
        with tempfile.TemporaryDirectory(dir='/tmp') as tmp:
            r = Chain(ch, st, H, 0, tol, plan, z, tmp)
            r.split()
            seg = (
                (r.at[min(seg[0], len(r.at) - 1)], r.at[seg[1] + 1] - 1 if seg[1] + 1 < len(r.at) else len(r.mh))
                if not z.frm
                else (
                    r.at[seg[0] + 1] - 1 if seg[0] + 1 < len(r.at) else len(r.mh),
                    r.at[seg[1] + 1] - 1 if seg[1] + 1 < len(r.at) else len(r.mh),
                )
            )
            o = r.go(*seg)
            (o.update(split=1) if any(len(m) > 5 for m in r.mh[seg[0] : seg[1] + 1]) else 0)  # split：间号是分截以后的
    except Exception as x:
        import traceback

        o = dict(
            ch=ch,
            j0=seg[0],
            j1=seg[1],
            bad=repr(x)[:300],
            trace=traceback.format_exc()[-1200:],
            rooms=[],
            hits=[],
            **({'没搜成': 1} if lost(x) else {}),
        )
    o['sec'] = round(runsec() - t0, 1)
    json.dump(o, open(f'{PO}/chain/{z.tag or ch}_{seg[0]}{ft(z)}.json', 'w'), ensure_ascii=False)
    return o


def tellc(o):
    h = f"{o['ch']} {o.get('j0')}-{o.get('j1')} "
    p = []
    if 'bad' in o:
        return h + '坏 ' + o['bad']
    for l in o['rooms']:
        if 'err' in l:
            p.append(f"{l['room']}:{'没搜成（程序被杀）' if '没搜成' in l else '不合'}")
            continue
        if 'N' not in l:
            p.append(f"{l['room']}:跳")
            continue
        p.append(
            f"{l['room']}〔{l['N']}帧 起点{l['roots']} "
            + (f"从第{l['tail']}帧起 " if l.get('tail') else '')
            + (f"只前{l['good']} " if l['good'] else '')
            + (f"出房{l.get('rl') or l['leads']}" if l['ex'] else '长房')
            + f" 合并{l.get('合并活', 0)}/{l.get('合并测', 0)}@{l['moff']}"
            + (f" 出房活{l['出房活']}/{l['出房测']}" if '出房测' in l else '')
            + f" {l.get('t', l['sec'])}s〕"
        )
    return h + ' '.join(p) + (f" 做成{[x[0] for x in o['hits']]}" if o['hits'] else '') + f" | {o['sec']}s"


def main():
    p = argparse.ArgumentParser()
    p.add_argument('ch')
    p.add_argument('segs')
    p.add_argument('--width', type=int, default=80000)
    p.add_argument('--roots', type=int, default=300)
    p.add_argument('--B', type=float, default=16)
    p.add_argument('--n', type=int, default=1500)
    p.add_argument('--sec', type=float, default=90)
    p.add_argument('--total', type=float, default=900)
    p.add_argument('--long', type=int, default=400)
    p.add_argument('--plan')
    p.add_argument('--tag')
    p.add_argument('--wave', type=int, default=0)
    p.add_argument('--slack', type=int, default=12)
    p.add_argument('--tail', type=int, default=1)
    p.add_argument('--x')
    p.add_argument('--cs', type=int, default=1)
    p.add_argument(
        '--frm', type=int, default=0
    )  # 起头那间从出房前这么多帧起搜（0：从进房起，太长的从出房前 long 帧起）。--long：多长的房间还整间搜到出房
    z = p.parse_args()
    z.lead = 1
    z.keep = 500
    st = CH[z.ch]['start']
    plan = os.path.abspath(z.plan) if z.plan else f'{DATA}/{z.ch}.json'
    H = expand(json.load(open(plan))['inputs'])
    tol = z.ch in TOL
    [os.makedirs(f'{PO}/{d}', exist_ok=True) for d in ('chain', 'hits', 'local')]
    S = [tuple(int(v) for v in (x.split('-') if '-' in x else (x, x))) for x in z.segs.split(',')]
    with ProcessPoolExecutor(int(os.environ.get('JOB_THREADS', 1))) as ex:
        g9 = 0
        for o in ex.map(wchain, [(z.ch, st, H, g, tol, plan, z) for g in S]):
            print(tellc(o), flush=True)
            g9 += gone(o)
    if g9:
        sys.exit(7)


if __name__ == '__main__':
    main()
