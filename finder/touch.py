"""底稿里在哪几处碰到剧情：走进触发框、越过某个人、星星跳跃到顶、冲着碰到水晶之心……条件照模拟器源码里各自的判定写，cut.py、chain.py、find.py 都用。"""

from core import *
from paths import DATA

ROW = lambda f: f if len(f) > 7 else f + [None] * (8 - len(f))


def conds(ch, room, what):
    """这一间里这段剧情是碰到什么开始的：[(种类, 数, 数, …)]。种类见 cpp/lite2.hpp 的 evK；照模拟器源码里各自的判定写的"""
    r = next((r for r in json.load(open(f'{DATA}/{ch}.map'))['rooms'] if r['name'] == room), None)
    if not r:
        return []
    E = r.get('entities') or []
    npc = lambda n: [e for e in E if e['type'] == 'npc' and (e.get('attrs') or {}).get('npc', '').lower() == n]
    w = str(what).split(':')[-1]
    box = lambda e: (1, e['x'], e['y'], e['width'], e['height'])
    X = {
        'NPC09_Granny_Outside': ('granny_09_outside', 48),
        'CS04_Granny': ('granny_04_cliffside', 40),
        'CS06_Granny': ('granny_06_intro', 60),
        'CS06_BossEnd': ('badeline_06_crying', 32),
        'CS05_TheoInMirror': ('theo_05_inmirror', 64),
        'CS03_OshiroHallway1': ('oshiro_03_hallway', 60),
        'CS03_OshiroHallway2': ('oshiro_03_hallway2', 60),
        'CS03_TheoEscape': ('theo_03_escaping', 100),
    }
    if w in X:
        return [(2, e['x'] - X[w][1]) for e in npc(X[w][0])]
    if w == 'NPC09_Granny_Inside':
        return [(3, e['x'], 48) for e in npc('granny_09_inside')]
    if w == 'CS06_StarJumpEnd':
        return [(4, r['y'] + 160)]
    if w == 'NPC04_Theo':
        return [(2, e['x'] - 32 - 16) for e in E if e['type'] == 'gondola']
    if w == 'CS05_Badeline':
        return [
            (5, float(x), float(y), 70)
            for e in npc('evil_05')
            for x, y in [(e['x'], e['y'])] + [tuple(n) for n in e.get('nodes') or []]
        ]
    if w == 'CS04_MirrorPortal':
        return [(7, e['x'] - 60, e['y'] - 32, 120, 64) for e in E if e['type'] == 'templeMirrorPortal']
    if w == 'heart':
        return [(8,)]
    if w == 'NPC10_Gravestone':
        return [(9, e['x'] - 24, e['y'] - 8, 32, 8) for e in npc('gravestone_10')]
    V = {
        'CS05_Reflection1': 'ch5_mirror_reflection',
        'CS05_SaveTheo': 'ch5_found_theo',
        'CS06_BossIntro': 'ch6_boss_intro',
        'CS02_DreamingPhonecall': 'end_oldsite_dream',
        'time_jump': 'ch9_goto_the_future',
    }
    return [
        box(e)
        for e in r.get('triggers') or []
        if e['type'] == 'eventTrigger' and (e.get('attrs') or {}).get('event') == V.get(w, w)
    ]


def met(c, f):
    """底稿这一帧（位置带小数）成不成立；蹲没蹲不知道，站着、蹲着有一样成立就算"""
    if f[1] is None:
        return False
    x, y = round(f[1]), round(f[2])
    k = c[0]
    if k in (1, 7):
        return x + 4 > c[1] and x - 4 < c[1] + c[3] and y - 2 * (k == 7) > c[2] and y - 11 < c[2] + c[4]
    if k == 9:
        return bool(f[5] == 'Normal' and f[7] and x + 4 > c[1] and x - 4 < c[1] + c[3] and c[2] < y < c[2] + c[4] + 4)
    if k == 2:
        return x > c[1]
    if k == 3:
        return abs(x - c[1]) < c[2]
    if k == 4:
        return y <= c[1]
    if k == 5:
        return (x - c[1]) ** 2 + (y - c[2]) ** 2 <= c[3] ** 2
    return False


def after(H, t, c=None, f=None):
    """碰到以后接着按什么：照抄底稿到第 c 帧。碰到以后、按下暂停之前那一两帧只留方向键——底稿这时多半正冲着，按着的冲刺键、跳键换到别的走法手里会再冲一次、再跳一次，那几帧冻结把暂停吃掉，剧情就跳不过去"""
    i, p = t['i'], t.get('p')
    e = len(H) if c is None else c + 1
    if t.get('auto') and f:  # 飞上山顶那次：碰到时按着的跳要一直按住，跳势才算进起飞高度
        h = [k for k in ('J', 'K') if k in f[-1].split(',')[1:]]
        return [
            x if not h or q >= 25 or h[0] in x.split(',')[1:] else ','.join([x, h[0]])
            for q, x in enumerate(H[i + 1 : e])
        ]
    if not p or p > e:
        return H[i + 1 : e]
    return [
        ','.join(['1'] + [k for k in x.split(',')[1:] if k in ('L', 'R', 'U', 'D') or k[:2] == 'A:'])
        for x in H[i + 1 : p]
    ] + H[p:e]


def passed(t, x):
    """剧情真的跳过去了没有（x：模拟器的回答，从这一间进房以后放起）：交还操作的事件不比底稿少"""
    return (
        t.get('end') is None or sum(v[1] in ('cutscene_end', 'time_jump') for v in x.get('events') or []) >= t['ends']
    )


def touches(ch, st, H, rh, mh):
    """底稿碰到剧情的每一处：第几间、哪一帧条件头一次成立（i）、事件那一帧（v）、交还操作的那一帧（end，没有就是到此为止）"""
    F = [ROW(f) for f in rh['frames']]
    f0 = F[0][0]
    first = json.load(open(st)).get('level', {}).get('room')
    O = []
    ev = rh.get('events') or []
    jumped = None
    for n, q in enumerate(ev):
        if q[1] not in ('cutscene', 'time_jump', 'heart') or 'HeartGem' in str(q[2]) and q[1] == 'cutscene':
            continue
        v = q[0] - f0
        j = max([k + 1 for k, m in enumerate(mh) if m[2] is not None and m[2] <= v] or [0])
        e = mh[j - 1][2] + 1 if j else 0
        nm = q[2] if q[1] == 'cutscene' else q[1]
        room = mh[j - 1][1] if j else first
        z = next((w[0] - f0 for w in ev[n + 1 :] if w[1] == 'cutscene_end'), None)
        nx = next((w[0] - f0 for w in ev[n + 1 :] if w[1] in ('cutscene', 'room', 'time_jump')), 10**9)
        if jumped:
            room = jumped
        if nm == 'time_jump':
            jumped = q[2]
            z = nx = v + 1  # 跳到另一间房，位置按房间平移，下一帧就能动
        o = dict(
            n=len(O),
            j=j,
            room=room,
            剧情=nm,
            v=v,
            end=z if z is not None and z <= nx else None,
            to=q[2] if nm == 'time_jump' else room,
            i=None,
            cond=None,
            p=next((w[0] - f0 for w in ev[n + 1 :] if w[1] == 'pause' and w[0] - f0 <= v + 3), None),
            ends=0,
        )
        O.append(o)
        o['ends'] = sum(
            w[1] in ('cutscene_end', 'time_jump') and e <= w[0] - f0 <= (o['end'] or 0) for w in ev
        )  # ends：从这一间进房到交还操作，底稿里有几次“交还”
        for c in conds(ch, room, nm):
            if c[0] == 8 or nm == 'time_jump' and F[v][1] is None and not any(met(c, F[k]) for k in range(e, v)):
                o.update(i=v, cond=list(c))
                break  # 时间跳跃的那一帧人物已经不在了，量不到位置
            i = next((i for i in range(max(e, v - 3), min(v + 1, len(F))) if met(c, F[i])), None)
            if i is not None and i > e and not met(c, F[i - 1]):
                o.update(i=i, cond=list(c))
                break
    return sorted(O + boosts(ch, F, mh, rh['times'], first, O), key=lambda o: o['i'] if o['i'] is not None else o['v'])


def boosts(ch, F, mh, Tm, first, O):
    """碰巴德琳弹射：碰到以后过固定的几帧被弹出去，弹出去的速度也固定，早碰到几帧就早弹几帧。和碰到剧情一样，在那里分一截"""
    R = {
        r['name']: r
        for r in json.load(open(f'{DATA}/{ch}.map'))['rooms']
        if any(e['type'] == 'badelineBoost' for e in r.get('entities') or [])
    }
    o = []
    k9 = {}
    for i in range(1, len(F)):
        if F[i][5] != 'Dummy' or F[i - 1][5] in ('Dummy', 'SummitLaunch'):
            continue  # 往山顶飞的路上（SummitLaunch）不归人管
        j = max([k + 1 for k, m in enumerate(mh) if m[2] is not None and m[2] <= i] or [0])
        room = mh[j - 1][1] if j else first
        if room not in R or any(abs(q['v'] - i) <= 3 for q in O):
            continue  # 登顶那段剧情也会变成这个状态
        k = next((q for q in range(i, len(F)) if F[q][5] != 'Dummy'), None)
        n = k9.get(j, 0)
        k9[j] = n + 1
        end = (
            next(
                (
                    q
                    for q in range(k, min(k + 12, len(F) - 1))
                    if Tm[q] > Tm[q - 1] and Tm[q + 1] > Tm[q] and F[q][5] != 'Dummy'
                ),
                None,
            )
            if k
            else None
        )
        fly = k is not None and F[k][5] == 'SummitLaunch'  # 这一间最后一次：一路飞进下一间，中间不归人管
        cd = [10, n]
        if (
            fly
        ):  # 弹射停在最后一个节点；飞到哪条线算完：对着它的 SummitBackgroundManager 的 y，没有就是房顶 + 5（整数 y ≤ 线，所以 + 0.5）
            r = R[room]
            P = [
                tuple((e.get('nodes') or [[e['x'], e['y']]])[-1]) for e in r['entities'] if e['type'] == 'badelineBoost'
            ]
            bx, by = min(P, key=lambda q: abs(q[0] - F[i][1]) + abs(q[1] - F[i][2]))
            L = [
                e['y']
                for e in r['entities']
                if e['type'] == 'SummitBackgroundManager' and abs(e['x'] - bx) <= 16 and e['y'] < by
            ]
            cd = [11, n, by, (max(L) if L else r['y'] + 5) + 0.5]
        o.append(
            dict(
                n=f'b{len(o)}',
                j=j,
                room=room,
                剧情='巴德琳弹射',
                auto=fly,
                v=i,
                end=None if fly else end,
                to=room,
                i=i,
                cond=cd,
                p=None,
                ends=0,
            )
        )
    return o
