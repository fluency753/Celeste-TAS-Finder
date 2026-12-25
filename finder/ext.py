"""轻量模型自己不会算的东西，从人类那一遍真模拟器里读来：首领每帧在哪、会动的灰尘球和刀片每帧在哪、慢动作时每帧多长。
这些只跟时间走，不跟人走（首领是“上一次碰它之后”才算数）。每章第一次用时跑一遍，存在 work/ext/。"""

import os, pickle, bisect, struct, fcntl, time, tempfile, math
from clk import runsec
from core import *
import held, seek, cas, osh

XD = os.environ.get('EXTD', WORK + '/ext')
MOV = [
    'DustTrackSpinner',
    'DustRotateSpinner',
    'BladeTrackSpinner',
    'BladeRotateSpinner',
    'StarTrackSpinner',
    'StarRotateSpinner',
]
f32 = lambda x: struct.unpack('f', struct.pack('f', x))[0]


XS = [
    'ClutterBlockBase',
    'ClutterDoor',
    'ClutterSwitch',
    'MrOshiroDoor',
    'LockBlock',
    'CrumbleWallOnRumble',
    'TempleCrackedBlock',
    'TheoCrystalPedestal',
    'Curtain',
    'IntroCrusher',
    'LightningBreakerBox',
    'BridgeFixed',
    'Plateau',
    'RidgeGate',
    'ResortRoofEnding',
    'FloatySpaceBlock',
    'StarJumpBlock',
    'CassetteBlock',
    'TempleGate',
]


def load(ch, st, H, tol, tag=None):
    p = f'{XD}/v5_{tag or ch}_{hashlib.sha1(chr(10).join(H).encode()).hexdigest()[:8]}.pkl'
    if os.path.exists(p):
        return pickle.load(open(p, 'rb'))
    lk9 = turn(p)  # 函数返回时自动放开
    if os.path.exists(p):
        return pickle.load(open(p, 'rb'))
    with Sim(st) as s:
        r = s.ask(
            dict(
                req(H, ch),
                stop_on_death=not tol,
                track_fields=osh.fields(
                    ch,
                    cas.fields(
                        ch,
                        seek.fields(
                            ch,
                            held.fields(
                                ch,
                                dict(
                                    {
                                        'Player': [
                                            'Scene.TimeActive',
                                            'Scene.Wind',
                                            'StrawberryCollectResetTimer',
                                            'playFootstepOnLand',
                                            'StateMachine.State',
                                            'Speed.X',
                                        ]
                                        + (
                                            ['Scene.Camera.Left', 'Scene.Camera.Top', 'Scene.CameraLockMode']
                                            if ch[0] == '6'
                                            else (
                                                ['Inventory.NoRefills', 'Scene.CoreMode']
                                                if ch[0] in '89'
                                                else ['Inventory.DreamDash'] if ch[0] == '2' else []
                                            )
                                        )
                                        + ['actualDepth'],
                                        'DashBlock': ['Collidable'],
                                        **(
                                            {'Snowball': ['Collidable', 'atY', 'sine.Counter', 'resetTimer']}
                                            if ch[0] in '479'
                                            else {}
                                        ),
                                        'Refill': ['Collidable', 'respawnTimer'],
                                        'FlyFeather': ['Collidable', 'respawnTimer'],
                                        'WindController': ['targetSpeed', 'actualDepth'],
                                        **(
                                            {
                                                'FireBall': [
                                                    'percent',
                                                    'index',
                                                    'amount',
                                                    'broken',
                                                    'speedMult',
                                                    'actualDepth',
                                                ]
                                            }
                                            if ch[0] == '8'
                                            else {}
                                        ),
                                        **(
                                            {
                                                'FallingBlock': ['movementCounter', 'Collidable', 'finalBoss'],
                                                'FinalBossMovingBlock': ['movementCounter', 'Collidable'],
                                                'FinalBossBeam': ['angle', 'followTimer', 'activeTimer'],
                                                'FinalBossShot': [
                                                    'anchor',
                                                    'speed',
                                                    'appearTimer',
                                                    'cantKillTimer',
                                                    'sineMult',
                                                    'sine.Counter',
                                                ],
                                            }
                                            if ch[0] == '6'
                                            else {}
                                        ),
                                        **(
                                            {
                                                'Seeker': ['Collidable', 'State.State', 'Speed', 'movementCounter'],
                                                'TouchSwitch': ['Switch.Activated'],
                                            }
                                            if ch[0] == '5'
                                            else {}
                                        ),
                                        **(
                                            {
                                                'Puffer': [
                                                    'Collidable',
                                                    'state',
                                                    'movementCounter',
                                                    'lastSpeedPosition',
                                                    'hitSpeed',
                                                    'cannotHitTimer',
                                                    'cantExplodeTimer',
                                                    'goneTimer',
                                                    'startPosition',
                                                    'anchorPosition',
                                                    'idleSine.Counter',
                                                    'idleSine.counter',
                                                ]
                                            }
                                            if ch[0] == '9'
                                            else {}
                                        ),
                                        'MovingPlatform': ['movementCounter', 'addY', 'sinkTimer', 'start'],
                                        'FinalBoss': ['Collidable']
                                        + (
                                            [
                                                'avoidPos',
                                                'floatSine.Value',
                                                'floatSine.ValueOverTwo',
                                                'Sprite.Position',
                                                'facing',
                                                'scaleWiggler.Counter',
                                                'patternIndex',
                                            ]
                                            if ch[0] == '6'
                                            else []
                                        ),
                                        'BadelineBoost': ['Collidable'],
                                    },
                                    **{k: ['Collidable'] for k in MOV},
                                    **{'Bumper': ['Collidable', 'actualDepth']},
                                    **{
                                        k: ['Collidable', 'movementCounter', 'Width', 'Height', 'Type', 'Depth']
                                        for k in XS
                                    },
                                    **(
                                        {
                                            'HeartGemDoor': ['actualDepth'],
                                            'Solid': [
                                                'Collidable',
                                                'movementCounter',
                                                'Width',
                                                'Height',
                                                'Type',
                                                'Depth',
                                            ],
                                        }
                                        if ch[0] in '89'
                                        else {}
                                    ),
                                    **(
                                        {
                                            'DreamBlock': [
                                                'Collidable',
                                                'movementCounter',
                                                'Width',
                                                'Height',
                                                'Type',
                                                'Depth',
                                            ]
                                        }
                                        if ch[0] in '27'
                                        else {}
                                    ),
                                    **(
                                        {
                                            'AngryOshiro': [
                                                'Collidable',
                                                'state.State',
                                                'Collider.Position',
                                                'Sprite.CurrentAnimationID',
                                            ],
                                            'Spring': ['Collidable'],
                                            'Spikes': ['Collidable'],
                                        }
                                        if ch[0] == '3'
                                        else {}
                                    ),
                                    **(
                                        {
                                            'TheoCrystal': [
                                                'Speed',
                                                'Hold.Holder',
                                                'Hold.cannotHoldTimer',
                                                'noGravityTimer',
                                                'movementCounter',
                                                'prevLiftSpeed',
                                                'LiftSpeed',
                                                'liftSpeedTimer',
                                                'Hold.gravityTimer',
                                                'OnPedestal',
                                            ]
                                        }
                                        if ch[0] == '5'
                                        else {}
                                    ),
                                ),
                            ),
                        ),
                    ),
                ),
            )
        )
    own = seek.take(ch, r)
    own.update(held.take(ch, r))
    own.update(cas.take(ch, r))
    own.update(osh.take(ch, r))
    hd = {v[0][1]: v[0][3] for k, v in (r.get('tracked') or {}).items() if '.HeartGemDoor' in k and v}
    pz = {
        q[0]: q[-1]
        for k, v in (r.get('tracked') or {}).items()
        if re.split('[@$~]', k.split('.')[-1])[0] == 'Player'
        for q in v
        if len(q) > 9 and q[-1] is not None
    }  # 水晶之心大门：上下两块普通实心块，跟着门更新（和人物同深度，谁先谁后看 actualDepth）
    f0 = r['frames'][0][0]
    X = dict(
        ta={},
        boss={},
        mov={},
        bump={},
        bb={},
        theo={},
        wind={},
        wto={},
        mp={},
        fb={},
        ts={},
        sc={},
        sk={},
        pf={},
        pl={},
        xs={},
        os={},
        sm={},
        st={},
        bv={},
        bk={},
        db={},
        co={},
        cam={},
        snow={},
        rf={},
        nd={},
        swx=[],
        xy={},
        ord={},
        hot={},
        bo={},
        bm={},
        sh={},
        snb={},
        tm=r['times'],
    )
    X.update(own)
    X['pd'] = {i - f0: v for i, v in pz.items()}
    for k, v in (r.get('tracked') or {}).items():
        t = re.split('[@$~]', k.split('.')[-1])[0]
        if t == 'TouchSwitch':  # 不是人碰亮的开关（追踪怪、西奥、爆炸）：记下哪一帧亮的
            for a, b in zip(v, v[1:]):
                if b[3] and not a[3]:
                    f = r['frames'][b[0] - f0]
                    g = r['frames'][a[0] - f0]
                    w = 19 if f[5] == 'StarFly' else 12
                    if not any(
                        z[1] is not None and abs(z[1] - b[1]) <= w + 1 and -9 - (w - 12) <= z[2] - b[2] <= 19 + (w - 12)
                        for z in (f, g)
                    ):
                        X['swx'].append((b[0] - f0, b[1], b[2]))
            continue
        if t == 'Solid' and (not v or v[0][1] not in hd):
            continue
        if t == 'DreamBlock' and len({(q[1], q[2]) for q in v}) < 2:
            continue  # 不动的果冻块模型自己有
        if t in XS or t in (
            'Solid',
            'DreamBlock',
        ):  # 别的实心块（杂物堆、门、锁、浮空块、磁带块、神庙门……）：只记变化的那几帧 [起, 止, x, y, 高, 有没有]
            if t == 'TempleGate' and v and v[0][7] in ('TouchSwitches', 'HoldingTheo'):
                continue
            L = []
            for q in v:
                i = q[0] - f0
                m = q[4] or [0, 0]
                z = (
                    q[1] + m[0],
                    q[2] + m[1],
                    q[6],
                    1 if q[3] else 0,
                    int(q[1]),
                    int(q[2]),
                    m[0],
                    m[1],
                    hd[v[0][1]] > pz.get(q[0], 0) if t == 'Solid' else (q[8] or 0) > 0,
                )  # 最后一样：比人物先更新
                if L and L[-1][1] == i - 1 and L[-1][2:] == z:
                    L[-1] = (L[-1][0], i) + z
                else:
                    L.append((i, i) + z)
            X['xs'][k] = (v[0][5], L)
            continue
        if t in ('Spring', 'Spikes'):  # 长在杂物堆上的弹簧和刺：杂物清掉以后就碰不到了
            L = []
            for q in v:
                i = q[0] - f0
                if not q[3]:
                    if L and L[-1][1] == i - 1:
                        L[-1][1] = i
                    else:
                        L.append([i, i])
            if L:
                X['sm'][k] = (t, v[0][1], v[0][2], L)
            continue
        for q in v:
            i = q[0] - f0
            if t in ('WindController', 'FireBall', 'Bumper') and q[-1] is not None and q[0] in pz:
                X['ord'].setdefault(i, {})[t[0]] = int(q[-1] > pz[q[0]])  # 和人物同深度：这一帧里谁先更新
            if t == 'Player':
                X['ta'][i] = q[3]
                X['xy'][i] = (q[1], q[2])
                if len(q) > 4 and q[4]:
                    X['wind'][i] = q[4]
                if len(q) > 5 and q[5] is not None:
                    X['sc'][i] = q[5]
                if len(q) > 6 and q[6] is not None:
                    X['pl'][i] = q[6]
                if len(q) > 8:
                    X['st'][i] = q[7]
                    q[7] == 7 and X['bv'].update({i: q[8]})
                if ch[0] in '289' and len(q) > 10 and not q[9]:
                    X['nd' if ch[0] == '2' else 'rf'][i] = 1
                if ch[0] in '89' and len(q) > 11:
                    X['hot'][i] = int(q[10] != 'Cold')
                if ch[0] == '6' and len(q) > 11 and q[11] not in (None, 'None', 0):
                    X['cam'][i] = (int(q[9]), int(q[10]), 1 if q[11] == 'FinalBoss' else 2)
            elif t == 'WindController':
                X['wto'][i] = q[3]
            elif t == 'AngryOshiro':
                X['os'][i] = (q[1], q[2], *(q[5] or [3, 4]), q[4] + (10 if q[6] == 'respawn' else 0), 1 if q[3] else 0)
            elif t == 'Seeker':
                X['sk'].setdefault(k, {})[i] = tuple(q[1:7])
            elif t == 'Puffer':
                X['pf'].setdefault(k, {})[i] = tuple(q[1:15])
            elif t == 'FireBall':
                X['fb'].setdefault(k, {})[i] = tuple(q[1:8])
            elif t == 'FinalBossMovingBlock' or (t == 'FallingBlock' and q[5]):
                X['ts'].setdefault(k, {})[i] = (q[1], q[2], (q[3] or [0, 0])[0], (q[3] or [0, 0])[1], 1 if q[4] else 0)
            elif t == 'MovingPlatform' and q[6]:
                X['mp'].setdefault(tuple(q[6]), {})[i] = (
                    q[1],
                    q[2],
                    (q[3] or [0, 0])[0],
                    (q[3] or [0, 0])[1],
                    q[4] or 0,
                    q[5] or 0,
                )
            elif t == 'FinalBoss':  # 换房时两间的首领都在：算老的那个
                i in X['boss'] or X['bk'].update({i: k})
                X['boss'].setdefault(i, (q[1], q[2], bool(q[3])))
                if len(q) > 4:
                    X['bo'].setdefault(
                        i, (*q[4], q[5], q[6], *(q[7] or (0, 0)), q[8] or -1, q[9] or 0, q[10])
                    )  # 躲人的偏移、上下摆动、精灵在哪、朝向、抖动、花样
            elif t == 'FinalBossBeam':
                X['bm'][i] = (
                    k,
                    2 if q[4] > 0 else 3 if q[5] > 0.1199 else 4 if q[5] > 0 else 0,
                    q[3],
                )  # 激光：2 跟着人转 3 锁死 4 有伤害
            elif t == 'FinalBossShot':
                X['sh'].setdefault(k, {})[i] = (*q[3], *q[4], *q[5:9])
            elif t == 'DashBlock' and q[3]:
                z = X['db'].setdefault(k, [q[1], q[2], i, i])
                z[3] = i
            elif t == 'Snowball':  # 每次从右边重新出来算新的一个；人类踩掉以后它还在原路上飞，换个走法仍可能踩到
                X['snb'][i] = [q[1], q[4], q[5], q[6], int(bool(q[3])), q[2]] if len(q) > 6 else None
                z = X['snow'].get(i - 1)
                X['snow'][i] = (
                    q[1],
                    q[2],
                    (z[2] if z and q[1] < z[0] + 50 else (z[2] if z else 0) + 1) if q[3] or z else 0,
                )
            elif t in ('Refill', 'FlyFeather'):  # 能碰的那几段 [起, 止]，和冷却中每帧还剩多久
                z = X['co'].setdefault(k, (0 if t == 'Refill' else 1, q[1], q[2], [], {}))
                if not q[3]:
                    z[4][i] = q[4] or 0
                elif z[3] and z[3][-1][1] == i - 1:
                    z[3][-1][1] = i
                else:
                    z[3].append([i, i])
            elif t == 'BadelineBoost':
                X['bb'].setdefault(i, (q[1], q[2], bool(q[3])))
                X['bk'].setdefault(i, k)
            elif t == 'TheoCrystal':
                if q[12]:
                    continue  # 还嵌在石台上的，碰不到也拿不了
                z = (
                    [1 if q[4] else 0, q[1], q[2]]
                    + list(q[3] or [0, 0])
                    + [q[5] or 0, q[6] or 0]
                    + list(q[7] or [0, 0])
                    + list(q[8] or [0, 0])
                    + list(q[9] or [0, 0])
                    + [q[10] or 0, q[11] or 0]
                )
                if i not in X['theo'] or z[0]:
                    X['theo'][i] = z  # 正被抱着的优先
            elif t == 'Bumper':
                X['bump'].setdefault(i, []).append((q[1], q[2]))
            elif t in MOV and q[3]:
                X['mov'].setdefault(i, []).append((q[1], q[2], int('Rotate' in t)))
    c, ps = 1, None  # 大堂经理第几次出来：踩过一次以后，下次再冲过来还能踩
    for i in sorted(X['os']):
        z = X['os'][i]
        s = z[4] % 10
        c += s == 0 and ps in (2, 5)
        ps = s
        X['os'][i] = z + ((c - 1) % 250 + 1,)
    os.makedirs(XD, exist_ok=True)
    q = f'{p}.{os.getpid()}'
    pickle.dump(X, open(q, 'wb'))
    os.replace(q, p)
    return X


def ramp(a):  # 碰完首领：0.75（最后一下 0.5）倍，之后 0.35 秒线性回到 1
    o = [a]
    tl = f32(0.35)
    dt = f32(0.0166667)
    while tl > 0:
        tl = f32(tl - dt)
        e = f32(1 - f32(max(0, tl) / f32(0.35)))
        o.append(f32(a + f32((1 - a) * e)))
    return o


R7, R5 = ramp(0.75), ramp(0.5)


def rates(X, idx):
    ta = X['ta']
    o = []
    for a, b in zip(idx, idx[1:]):
        if a not in ta or b not in ta:
            o.append(1.0)
            continue
        q = (ta[b] - ta[a]) / 0.0166667
        pl = X.get('pl', {})
        u, v = pl.get(a), pl.get(b)
        if (
            u is not None and v is not None and abs(u) < 30 and abs((u - v) / 0.0166667 - q) < 0.02
        ):  # 这个计时器数值小，精度高得多
            q = (u - v) / 0.0166667
            o.append(1.0 if abs(q - 1) < 5e-4 or q <= 0 else q)
            continue
        if abs(q - 1) < 0.004 or q <= 0:
            o.append(1.0)
            continue
        z = min(R7 + R5, key=lambda z: abs(z - q))
        o.append(z if abs(z - q) < 0.003 else q)  # 不是首领那种慢动作：直接用量到的
    return o


def wnd(X, i):
    """那一刻的风速和目标风速 [wx, wy, tx, ty]；没风就 None"""
    a, b = X.get('wind', {}).get(i), X.get('wto', {}).get(i)
    if not a or not b or not any(list(a) + list(b)):
        return None
    return [a[0], a[1], b[0], b[1]]


def pushfrom(F, Tm, e, a):
    """从哪一帧开始推到窗口起点：一般是进房；中间有模型不会算的（跳进场、45 帧以上的剧情），就改从它演完那一帧开始"""
    e2 = e
    i = e
    INT = ('IntroJump', 'IntroWalk', 'IntroWakeUp', 'IntroRespawn')
    while i < a:
        if F[i][5] not in INT + ('Dummy',):
            i += 1
            continue
        k = i
        while k < len(F) and F[k][5] in INT + ('Dummy',):
            k += 1
        if k - i > 45 or F[i][5] in INT:
            q = next(
                (
                    q
                    for q in range(max(k, 1), a)
                    if Tm[q] > Tm[q - 1] and q + 1 < len(Tm) and Tm[q + 1] > Tm[q] and F[q][5] == 'Normal'
                ),
                None,
            )
            e2 = a if q is None else q + 1
        i = k
    return e2


def pre(Tm, e, a):
    """进房到窗口起点之间，每个计时帧对应的人类帧下标（不含窗口起点那一刻）"""
    b = Tm[e - 1] if e else 0
    n = round(((Tm[a - 1] if a else 0) - b) / T)
    q = max(0, e - 1)
    o = []
    for t in range(max(0, n)):
        while q + 1 < len(Tm) and Tm[q + 1] <= b + t * T + 5:
            q += 1
        o.append(q)
    return o


def mprow(X, pr, idx, J, path):
    """来回移动的平台：从进房起每帧的基准位置（去掉踩下去的那几像素）；进房和窗口起点两刻的状态"""
    al = pr + list(idx)
    L = [(k, v) for k, v in X.get('mp', {}).items() if al[0] in v and idx[0] in v]
    if not L:
        return
    with open(path + 'm', 'w') as f:
        last = {}
        for t, i in enumerate(al):
            r = []
            for k, v in L:
                z = v.get(i)
                if z:
                    last[k] = (z[0] + z[2], z[1] + z[3] - (v.get(al[t - 1], z)[4] if t else z[4]))
                r += [f'{last[k][0]:.6f}', f'{last[k][1]:.6f}']
            f.write(' '.join(r) + '\n')
    J['mp'] = dict(
        f=path + 'm',
        off=len(pr),
        s=[list(k) for k, v in L],
        e=[list(v[al[0]]) for k, v in L],
        a=[list(v[idx[0]]) for k, v in L],
    )


def pauses(X, Tm):
    """计时在走、人物没更新的帧：暂停，以及取消暂停后的那一小段（拿人物身上一个每次更新都会减的计时器来认）"""
    sc, st = X['sc'], X.get('st') or {}
    return {
        i: int(st.get(i) == 0 and st.get(i - 1) not in (0, None))
        for i in range(1, len(Tm))
        if Tm[i] > Tm[i - 1] and i in sc and i - 1 in sc and sc[i] == sc[i - 1]
    }


def keyinfo(J, idx, H, PZ, pr=(), e=None):
    """每个计时帧里有几下按键（多出来的是冻结），哪几帧在暂停"""
    J['kc'] = [1] + [b - a for a, b in zip(idx, idx[1:])]
    if len(idx) > 1 and J.get('a') == 0:
        J['kc'][1] = idx[1] + 1  # 章首：第 0 行是第一帧之前
    z = [[t, H[i], PZ[i]] for t, i in enumerate(idx) if t and i in PZ and i - idx[t - 1] == 1]
    if z:
        J['pz'] = z
    if pr:  # 进房到窗口起点那一段：同样每帧几下按键、哪几帧在暂停
        al = list(pr) + [idx[0]]
        J['kcp'] = [1] + [b - a for a, b in zip(al, al[1:])]
        J['pzp'] = [[t, PZ[i]] for t, i in enumerate(al) if t and i in PZ and i - al[t - 1] == 1]
        if len(al) > 1 and e == 0:
            J['kcp'][1] = al[1] + 1


def coo(X, i):
    """那一刻还没恢复的水晶、羽毛：[哪一种, x, y, 还剩几秒]；一次性的用掉以后就没了，算很久"""
    o = []
    for t, x, y, L, D in X.get('co', {}).values():
        if any(a <= i <= b for a, b in L):
            continue
        if i in D or (min([a for a, b in L] + list(D)) <= i):
            o.append([t, x, y, D.get(i) or 1e6])
    return o


def tsrow(X, pr, idx, J, path):
    """首领战里会动的实心块：从进房起每帧的整数位置和这一帧动了多少"""
    al = pr + list(idx)
    L = [v for v in X.get('ts', {}).values() if al[0] in v or idx[0] in v]
    al += more(X, idx)
    if not L:
        return
    with open(path + 's', 'w') as f:
        for i, o in zip(al, al[:1] + al):
            f.write(
                ' '.join(
                    (
                        '{} {} {:.9g} {:.9g} {}'.format(
                            int(v[i][0]),
                            int(v[i][1]),
                            *((v[i][k] - v[o][k]) + (v[i][k + 2] - v[o][k + 2]) if o in v else 0 for k in (0, 1)),
                            v[i][4],
                        )
                        if i in v
                        else '0 0 0 0 0'
                    )
                    for v in L
                )
                + '\n'
            )
    J['ts'] = dict(f=path + 's', off=len(pr), s=[list(v[min(v)][:2]) for v in L])


def xsrow(X, pr, idx, J, path):
    """别的实心块：整个窗口里不变的直接当墙（st），会变的按帧给（dy）；从窗口附近挑最近的 14 块"""
    al = pr + list(idx)
    a0, a1 = min(al), max(al)
    P = [X['xy'][i] for i in al if X['xy'].get(i)]
    st, dy, of, dm, ds = [], [], [], [], []
    for k, (w, L) in X.get('xs', {}).items():
        S = [z for z in L if z[1] >= a0 and z[0] <= a1]
        if not S or not w:
            continue
        dr = 'DreamBlock' in k
        S.sort()
        on = [z for z in S if z[5]]
        if dr:
            dm.append([L[0][2], L[0][3], w, L[0][4]])  # 会动的果冻块：地图里那块不动的去掉
        if not on:
            'Clutter' in k or of.append([float(S[0][6]), float(S[0][7]), w, S[0][4]])
            continue
        d = min(
            max(abs(x - (z[2] + w / 2)) - w / 2, abs(y - 6 - (z[3] + z[4] / 2)) - z[4] / 2)
            for z in (on[0], on[-1])
            for x, y in P[::3]
        )
        if len(on) == 1 and on[0][0] <= a0 + 2 and on[0][1] >= a1:
            S = on
        if len(S) == 1 and S[0][0] <= a0 + 2 and S[0][1] >= a1:
            (ds if dr else st).append([S[0][6], S[0][7], w, S[0][4]])
            continue
        dy.append((d, w, S, 1 if dr else 2 if 'FloatySpace' in k else 0))  # 1 果冻块；2 漂浮块：先竖着挪再横着挪
    dy.sort(key=lambda v: v[0])
    dy = [v for v in dy if v[0] < 200][:14]
    J['xs'] = dict(
        st=[[float(v[0]), float(v[1]), v[2], v[3]] for v in st],
        off=len(pr),
        dy=[float(v[1]) for v in dy],
        of=of,
        dr=[v[3] for v in dy],
        dm=dm,
        ds=ds,
    )
    if dy:
        J['xs']['f'] = path + 'x'
        zs = []
        pre = []
        for d, w, S, _ in dy:
            k = 0
            r = []
            for i in al:
                while k + 1 < len(S) and S[k][1] < i:
                    k += 1
                r.append(S[k] if S[k][0] <= i <= S[k][1] else None)
            pre.append([1 if z and z[10] and (not t or not r[t - 1] or r[t - 1][10]) else 0 for t, z in enumerate(r)])
            zs.append(
                [(r[t + 1] or z) if z and z[10] and t + 1 < len(r) else z for t, z in enumerate(r)]
            )  # 比人物先更新的（没实的磁带块，深度 8990）：人物看到的已经是下一行的样子
        with open(path + 'x', 'w') as f:
            for t in range(len(al)):
                o = []
                for r in zs:
                    z = r[t]
                    q = (r[t - 1] if t else z) or z
                    o.append(
                        '{} {} {:.9g} {:.9g} {} {} {}'.format(
                            z[6],
                            z[7],
                            z[6] - q[6] + (z[8] - q[8]),
                            z[7] - q[7] + (z[9] - q[9]),
                            z[4],
                            z[5],
                            pre[len(o)][t],
                        )
                        if z
                        else '0 0 0 0 0 0 0'
                    )
                f.write(' '.join(o) + '\n')
    m = [
        [0 if t == 'Spring' else 1, x, y]
        for k, (t, x, y, L) in X.get('sm', {}).items()
        if any(a <= idx[0] + 2 and b >= idx[min(len(idx) - 1, 40)] for a, b in L)
    ]
    if m:
        J['smoff'] = m
    if any(i in X.get('os', {}) for i in al):
        with open(path + 'o', 'w') as f:
            for i in al:
                z = X['os'].get(i)
                f.write(
                    f'{z[0]:.6f} {z[1]:.6f} {z[2]:.4f} {z[3]:.4f} {z[4]} {z[5]} {z[6]}\n' if z else '0 0 0 0 0 0 0\n'
                )
        J['os'] = dict(f=path + 'o', off=len(pr))


def skrow(X, pr, idx, J, path):
    """追踪怪、河豚：从进房起每帧的状态"""
    al = pr + list(idx)
    L = [v for v in X.get('sk', {}).values() if al[0] in v or idx[0] in v]
    if L:
        with open(path + 'k', 'w') as f:

            def one(z):
                s, m = z[4] or (0, 0), z[5] or (0, 0)
                return f'{z[0]} {z[1]} {int(z[3] or 0)} {1 if z[2] else 0} {"-10 16" if z[3] == 3 and s[0] > 0 else "-6 16" if z[3] == 3 and s[1] < 0 else "-6 12"} {m[0]:.9g} {m[1]:.9g}'

            for i in al:
                f.write(' '.join(one(v[i]) if i in v else '0 0 0 0 0 0 0 0' for v in L) + '\n')
        J['sk'] = dict(f=path + 'k', off=len(pr))
    L = [v for v in X.get('pf', {}).values() if al[0] in v or idx[0] in v]
    S = dict(Idle=0, Hit=1, Gone=2)
    if L:

        def one(v, i):
            if i not in v:
                return [0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 0, 9, 0, 0, 0, 2]
            z = v[i]
            p = lambda k, d=(0, 0): z[k] or d
            return [
                float(q or 0)
                for q in (
                    z[0],
                    z[1],
                    *p(4),
                    *p(11, (z[0], z[1])),
                    *p(6),
                    z[7],
                    z[8],
                    z[9],
                    z[12] if z[12] is not None else z[13],
                    p(5, (z[0], z[1]))[1],
                    *p(10)[:2],
                )
            ] + [S.get(z[3], 0)]

        J['pf'] = dict(e=[one(v, al[0]) for v in L], a=[one(v, idx[0]) for v in L])


def more(X, idx, n=14):
    """窗口末尾以后再多给几帧：人比人类早碰到首领时，要用到人类后面那几帧（只到同一个首领为止）"""
    tm = X.get('tm')
    bk = X.get('bk', {})
    o = []
    if not tm or idx[-1] not in bk:
        return o
    b = tm[idx[-1]]
    q = idx[-1]
    for t in range(1, n + 1):
        while q + 1 < len(tm) and tm[q + 1] <= b + t * T + 5:
            q += 1
        if bk.get(q) != bk[idx[-1]] or (o and o[-1] == q):
            break
        o.append(q)
    return o


def bhits(X, al, far=60):
    """碰首领、碰巴德琳弹射的每一下：[碰到、弹开（都是 al 里的行号，可以超出末尾）、弹开那一刻的横速]"""
    st, tm, bk = X.get('st') or {}, X['tm'], X.get('bk', {})
    i0 = al[0]
    i = i0
    o = []
    row = lambda i: round((tm[i] - tm[i0]) / T)
    while st.get(i) in (11, 22) and st.get(i - 1) == st.get(i):
        i -= 1
    while i in st and i <= al[-1] + far and (i <= al[-1] or bk.get(i) == bk.get(al[-1])):
        if st[i] in (11, 22) and st.get(i - 1) != st[i]:
            k = i + 1
            while st.get(k) == st[i]:
                k += 1
            if st.get(k) == 7:
                o.append([row(i), row(k), X['bv'].get(k) or 0.0])
            i = k
        i += 1
    return o


def fight(X, al, fu, r, a0, B=56):
    """首领的激光和子弹（只跟首领到位多久有关的那部分）。r：每行 [激光走到哪一步, 要紧不要紧, 首领上下摆动 x, y, 子弹们]；a、e：窗口起点、进房那一刻的 [躲人偏移 x, y, 激光方向 x, y（正好起手那一帧由模型自己算）, 精灵在哪 x, y, 上一帧精灵在哪 x, y, 朝向, 转身后几帧, 每颗子弹 [哪一格, 出手点离首领多远 x, y, 方向 x, y]]
    激光：1 起手 2 跟着人转 3 锁死 4 有伤害。子弹（四格轮着用）：[哪一格, 1 对准人出手 2 同上一颗 3 还贴着首领 4 定下出手点 5 飞出来还打不死人 6 打得死, 飞了多远, 偏了多少, 要紧不要紧]"""
    M, O, C, n = X.get('bm', {}), X.get('bo', {}), X['boss'], len(fu)
    L = [M.get(i) for i in fu]
    ph = [z[1] if z else 0 for z in L]
    on = [bool(C.get(i) and C[i][2]) for i in fu]
    o = [O.get(i) or (0,) * 6 + (-1, 0, 0) for i in fu]
    dt = [f32(0.0166667) * z for z in r]
    H = [X['xy'].get(i) or (1e9, 1e9) for i in fu]
    nr = [0] * n
    t = 0
    near = lambda t, d: min((d(H[q][0], H[q][1] - 5.5) for q in range(t, min(n, t + 4))), default=1e9)
    while t < n:
        k = t + 1
        if L[t]:
            while k < n and L[k] and L[k][0] == L[t][0]:
                k += 1
            A = [q for q in range(t, k) if ph[q] == 4]
            if not A:
                ph[t:k] = [0] * (k - t)  # 人类那一遍还没射出来就碰到首领了：早到的更碰不上，不算
            else:
                if t:
                    ph[t - 1] = 1

                def d(q):
                    ox, oy = C[fu[q]][0] + o[q][4], C[fu[q]][1] - 20 + o[q][5]
                    u, v = math.cos(L[q][2]), math.sin(L[q][2])
                    return lambda x, y: abs((y - oy) * u - (x - ox) * v) if (x - ox) * u + (y - oy) * v > -B else 1e9

                if min(near(q, d(q)) for q in A) < B:
                    nr[max(0, t - 1) : A[-1] + 1] = [1] * (A[-1] + 1 - max(0, t - 1))
        t = k
    R = [[] for _ in fu]
    Z = []
    pc = (-99, 0)
    for k, v in enumerate(sorted((v for v in X.get('sh', {}).values()), key=lambda v: min(v))):
        T9 = [t for t in range(n) if fu[t] in v]
        if not T9:
            continue
        t1 = T9[0]
        ax, ay, vx, vy, ap, ca, mu, ct = v[fu[t1]]
        u, w = vx / 100, vy / 100
        k4 = len(Z) % 4
        new = ap > 0.083 and t1 > 0
        cp = o[t1][8] in (3, 4, 5) and t1 - pc[0] < 13 and not pc[1]
        pc = (t1, cp)
        D = 0.0
        E = {}
        m0 = mu if mu >= 1 or t1 == 0 else max(0.0, mu - 2 * dt[t1 - 1])
        E[t1] = (
            (3, 0.0, 0.0) if ap > 0 else (4, 0.0, 0.0) if mu == 0 else (5 if ca > 0 else 6, 0.0, m0 * math.sin(ct) * 3)
        )
        for t in range(t1 + 1, n):
            if not on[t] or t > t1 + 240 or (t > T9[-1] + 12 and E[T9[-1]][0] == 6):
                break  # 首领被碰到子弹就没了；出了画面的也没了
            q = dt[t - 1]
            ct += 6.2831854820251465 * 1.4 * q
            if ap > 0:
                ap -= q
                E[t] = (3 if ap > 0 else 4, 0.0, 0.0)
                continue
            if ca > 0:
                ca -= q
            D += 100 * q
            E[t] = (5 if ca > 0 else 6, D, mu * math.sin(ct) * 3)
            mu = min(1.0, mu + 2 * q)
        Y = [t for t in T9 if t in E and E[t][0] >= 4]
        tl = Y[-1] if Y else None
        c = C[fu[t1]]
        g = 0
        if Y and E[tl][1] > 9:
            u, w = [
                (v[fu[tl]][q] - v[fu[Y[0]]][q]) / (E[tl][1] - E[Y[0]][1]) for q in (0, 1)
            ]  # 坐标大，每帧加上去的零头会被舍掉一点：用实际走出来的方向
        a = (0.0, 0.0) if tl is None else tuple(v[fu[tl]][q] - (u, w)[q] * E[tl][1] - c[q] for q in (0, 1))
        for z in range(max(0, t1 - new), n):
            R[z] = [y for y in R[z] if y[0] != k4]
        for t in sorted(E, reverse=True):
            s, D, y = E[t]
            x9, y9 = c[0] + a[0] + u * D - w * y, c[1] + a[1] + w * D + u * y
            g = g or (tl is not None and s > 3 and near(t, lambda x, y: max(abs(x - x9), abs(y - y9))) < B)
            R[t].append([k4, s, D, y, int(g)])
        if new:
            R[t1 - 1].append([k4, 2 if cp else 1, 0.0, 0.0, int(g)])
        Z.append((k4, set(E) | ({t1 - 1} if new else set()), [k4, *a, u, w]))
    if 4 not in ph and not Z:
        return None

    def st(r):
        z = o[r]
        return [
            *z[:2],
            *((math.cos(L[r][2]), math.sin(L[r][2])) if ph[r] > 1 else (0, 0)),
            *z[4:6],
            *o[max(0, r - 1)][4:6],
            z[6],
            min(99, round((1 - z[7]) * 36)) if z[7] > 0 else 99,
            [q for k4, E, q in Z if r in E and any(y[0] == k4 for y in R[r])],
        ]

    return dict(
        r=[[p, g, f32(z[2] * 3), f32(z[3] * 4), [y for q in s for y in q]] for p, g, z, s in zip(ph, nr, o, R)],
        a=st(a0),
        e=st(0),
    )


def dbs(X, i):
    return [[z[0], z[1]] for z in X.get('db', {}).values() if z[2] <= i <= z[3]]


def fbrow(X, i):
    return [[float(z or 0) for z in v[i]] for v in X.get('fb', {}).values() if i in v]


def extra(X, idx, J, path, pr=()):
    """往窗口里加 boss、trk、dts 三样；idx：第 t 个计时帧对应的人类帧下标"""
    al = list(pr) + list(idx)
    fu = al + more(X, idx)
    J['bs0'] = len(pr)
    r = rates(X, fu)
    if any(z != 1 for z in r):
        J['dts'] = [f32(f32(0.0166667) * z) for z in r]
    od = X.get('ord', {}).get(idx[min(1, len(idx) - 1)], {})
    J['ord'] = [od.get(k, -1) for k in 'WBF']  # 风、弹跳球、火球比人物先更新没有（-1 不知道）
    if idx[0] in X.get('hot', {}):
        J['hota'] = X['hot'][idx[0]]
        J['hote'] = X['hot'].get(al[0], J['hota'])  # 冷热
    if len(pr):
        J['prx'] = [list(X['xy'].get(i) or (0, 0)) for i in al[: len(pr) + 1]]  # 进房到窗口起点，人类每帧在哪
    J['dba'], J['dbe'] = dbs(X, idx[0]), dbs(X, al[0])
    J['coa'], J['coe'] = coo(X, idx[0]), coo(X, al[0])
    J['rfa'], J['rfe'] = X.get('rf', {}).get(idx[0], 0), X.get('rf', {}).get(al[0], 0)
    if idx[0] in X.get('nd', {}):
        J['nodd'] = 1
    sx = [[x, y, next(t for t, q in enumerate(fu) if q >= i)] for i, x, y in X.get('swx', []) if al[0] <= i <= fu[-1]]
    if sx:
        J['swx'] = sx
    if any(i in X.get('snow', {}) for i in al):
        J['snow'] = [X['snow'].get(i) or (0, 0, 0) for i in fu]
    if any(i in X.get('cam', {}) for i in al):
        J['cam'] = [X['cam'].get(i) or (0, 0, 0) for i in fu]
    b = [X['bb'].get(i) for i in fu]
    if any(b):
        J['bh'] = bhits(X, al)
    if any(b):
        J['bb'] = [[z[0], z[1], 1 if z[2] else 0] if z else [0, 0, 0] for z in b]
    b = [X['boss'].get(i) for i in fu]
    if any(b):
        J['boss'] = [[z[0], z[1], 1 if z[2] else 0] if z else [0, 0, 0] for z in b]
    if any(b):
        J['bh'] = bhits(X, al)
    b = fight(X, al, fu, r, len(pr)) if any(b) else None
    if b:
        J['bf'] = b
    m = [X['bump'].get(i, []) for i in fu]
    if any(m):
        with open(path + 'b', 'w') as f:
            for t, z in enumerate(m):
                f.write(str(t) + ''.join(f' {x:.6f} {y:.6f}' for x, y in z) + '\n')
        J['bpos'] = path + 'b'
    m = [X['mov'].get(i, []) for i in fu]
    if any(m):
        with open(path, 'w') as f:
            for t, z in enumerate(m):
                f.write(str(t) + ''.join(f' {x:.4f} {y:.4f} {r}' for x, y, r in z) + '\n')
        J['trk'] = path
    wv = wnd(X, idx[0]) or (
        [0, 0, 0, 0] if any(any(X.get('wind', {}).get(i) or ()) for i in idx) else None
    )  # 进来时没风、窗口里起风的也算
    if wv:
        J['wnd'] = wv
    elif idx[0] in X.get('wind', {}) and not any(any(X['wto'].get(i) or ()) for i in idx):
        J['nw'] = 1
    wt = [X.get('wto', {}).get(i) or [0, 0] for i in al]
    if any(any(z) for z in wt) and any(z != wt[0] for z in wt):
        J['wtt'] = [[z[0], z[1]] for z in wt]
        J['wt0'] = len(pr)
    mprow(X, list(pr), idx, J, path)
    tsrow(X, list(pr), idx, J, path)
    skrow(X, list(pr), idx, J, path)
    xsrow(X, list(pr), idx, J, path)
    if X.get('fb'):
        z = fbrow(X, idx[0])
        if z:
            J['fba'] = z
            J['fbe'] = fbrow(X, al[0]) or z
            J['fbt'] = path + 'f'
            V = [v for v in X['fb'].values() if idx[0] in v]
            with open(path + 'f', 'w') as f:  # 每个球每帧走到哪（模型自己累加会差最后一两位，踩冰球时差出一个像素）
                for i in al:
                    f.write(' '.join(f'{v[i][2]:.9g}' if i in v else '9' for v in V) + '\n')
    th = X.get('theo', {}).get(idx[0])
    if th:
        J['tha'] = th
    held.extra(X, idx, J, path, pr)
    seek.extra(X, idx, J, path, pr)
    cas.extra(X, idx, J, path, pr)
    osh.extra(X, idx, J, pr, fu)
    sb = X.get('snb') or {}
    if any(i in sb for i in fu) and None not in sb.values():
        J['snb'] = dict(
            zip('ea', [sb.get(i) or ([1] if i + 1 in sb and i in X['ta'] else []) for i in (al[0], idx[0])])
        )  # 雪球：进房、窗口起点那两刻；[1] 是下一帧出来
    return J


SPF = {
    'CrystalStaticSpinner': ['offset', 'Visible', 'Collidable'],
    'Player': [
        'level.Camera.Position',
        'level.CameraOffset',
        'CameraAnchor',
        'CameraAnchorLerp',
        'CameraAnchorIgnoreX',
        'CameraAnchorIgnoreY',
        'level.CameraLockMode',
        'level.CameraUpwardMaxY',
    ],
    'CameraTargetTrigger': ['Width', 'Height', 'Triggered', 'Target', 'LerpStrength', 'PositionMode', 'XOnly', 'YOnly'],
    'CameraAdvanceTargetTrigger': [
        'Width',
        'Height',
        'Triggered',
        'Target',
        'LerpStrength',
        'PositionModeX',
        'XOnly',
        'YOnly',
        'PositionModeY',
    ],
    'CameraOffsetTrigger': ['Width', 'Height', 'Triggered', 'CameraOffset'],
    'Killbox': ['Width', 'Collidable'],
    'FinalBoss': ['CameraYPastMax'],
    'BadelineBoost': ['Collidable'],
    'Seeker': ['Collidable'],
    'AngryOshiro': ['Collidable'],
    'OshiroTrigger': ['State'],
    'WindAttackTrigger': ['Width'],
    'Snowball': ['Collidable'],
}
PMODE = dict(
    NoEffect=0, HorizontalCenter=1, VerticalCenter=2, TopToBottom=3, BottomToTop=4, LeftToRight=5, RightToLeft=6
)


class turn:
    """录东西要排队：同一份只让一个进程录，别的等它录好直接用；全机器同时最多录 3 份。好几个进程一起录同一间大房，内存会撑爆。
    等太久（拿着锁的那个可能被暂停了）就不等了。锁随对象一起放开"""

    def __init__(s, p, slots=3, wait=150):
        s.L = []
        t = runsec()
        a = [f'/tmp/rec_{int(hashlib.sha1(p.encode()).hexdigest(), 16) % 251}.lock']
        b = [f'/tmp/rec_slot{i}.lock' for i in range(slots)]
        for g in (a, b):
            while runsec() - t < wait and not os.path.exists(p):
                for n in g:
                    f = open(n, 'a')
                    try:
                        fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
                        s.L.append(f)
                        break
                    except OSError:
                        f.close()
                else:
                    time.sleep(0.3)
                    continue
                break

    def __enter__(s):
        return s

    def __exit__(s, *a):
        [f.close() for f in s.L]


def spload(ch, st, H, e, ih, tol, tag=None, step=250):
    """一间房里的圆刺：每颗的节拍 offset、每帧看不看得见、能不能碰；每帧的镜头；镜头触发器。只跑这一间，存在 ext 目录。b：第一行对应的帧下标。
    分成一截一截录，每截从检查点接着放：一千多颗刺的房间一口气录要 2.5 GB"""
    p = f'{XD}/s4_{tag or ch}_{e}_{hashlib.sha1(chr(10).join(H[:ih + 1]).encode()).hexdigest()[:10]}.pkl'
    if os.path.exists(p):
        return pickle.load(open(p, 'rb'))
    with turn(p):
        if os.path.exists(p):
            return pickle.load(open(p, 'rb'))
        b = max(0, e - 1)
        N = ih + 1 - b
        O = dict(b=b, e=e, n=0, s=[], cam=[None] * N, tr=[], kb=[], lk={})
        SS = {}
        TT = {}
        KK = {}
        lk = None
        c = b
        sk = False
        with tempfile.TemporaryDirectory(dir='/tmp') as d:
            while c <= ih:
                h = min(ih + 1, c + step)
                with Sim(ckpt(st, H[:c], f'{d}/s.json') if c else st) as s:
                    r = s.ask(dict(req(H[c:h], ch), stop_on_death=not tol, track_fields=SPF))
                fr = r.get('frames') or []
                T9 = r.get('tracked') or {}
                if not fr:
                    break  # 上一截里已经吃心、进了章末过场，从这里没法再接着放；后面计时早就停了，用不着
                fr = fr[: N - (c - b)]
                o9 = c - b - fr[0][0]
                T9 = {k: v if v[-1][0] + o9 < N else [q for q in v if q[0] + o9 < N] for k, v in T9.items()}
                for k, v in T9.items():
                    t = re.split('[@$~]', k.split('.')[-1])[0]
                    if t == 'CrystalStaticSpinner' and '@' in k:
                        z = SS.setdefault(
                            k, [v[0][1], v[0][2], v[0][3], bytearray(N), bytearray(N), v[0][0] + o9, 0, False]
                        )
                        x, y, V, C = z[0], z[1], z[3], z[4]
                        mv = z[7]
                        for q in v:
                            i = q[0] + o9
                            V[i] = bool(q[4])
                            C[i] = bool(q[5])
                            mv = mv or q[1] != x or q[2] != y
                        z[6] = v[-1][0] + o9
                        z[7] = mv
                    elif t in ('Seeker', 'AngryOshiro', 'OshiroTrigger', 'WindAttackTrigger', 'Snowball'):
                        sk = True
                    elif t == 'Player':
                        for q in v:
                            O['cam'][q[0] + o9] = tuple(q[3:11])
                    elif t in ('CameraTargetTrigger', 'CameraAdvanceTargetTrigger', 'CameraOffsetTrigger'):
                        if k not in TT:
                            q = v[0]
                            k9 = ['CameraTargetTrigger', 'CameraOffsetTrigger', 'CameraAdvanceTargetTrigger'].index(t)
                            if k9 == 1:
                                a = [1, q[1], q[2], q[3], q[4], q[6][0], q[6][1], 0, 0, 0, 0, 0, 0]
                            else:
                                ls = q[7] if k9 else [q[7], q[7]]
                                a = [
                                    k9,
                                    q[1],
                                    q[2],
                                    q[3],
                                    q[4],
                                    q[6][0],
                                    q[6][1],
                                    ls[0],
                                    ls[1],
                                    PMODE[q[8]],
                                    PMODE[q[11]] if k9 else PMODE[q[8]],
                                    int(bool(q[9])),
                                    int(bool(q[10])),
                                ]
                            TT[k] = (a, bytearray(N))
                        for z in v:
                            TT[k][1][z[0] + o9] = bool(z[5])
                    elif t == 'Killbox':
                        if k not in KK:
                            KK[k] = ([v[0][1], v[0][2], v[0][3]], bytearray(N))
                        for z in v:
                            KK[k][1][z[0] + o9] = bool(z[4])
                    elif t in ('FinalBoss', 'BadelineBoost') and lk in (None, k):
                        if lk is None:
                            lk = k
                            O['lk'] = dict(
                                mx=140.0 if t == 'FinalBoss' else 0.0, my=v[0][3] if t == 'FinalBoss' else 160.0, p={}
                            )
                        O['lk']['p'].update({q[0] + o9: (q[1], q[2]) for q in v})
                O['n'] = c - b + len(fr)
                del r, T9
                if c == b and not SS and not sk:
                    break  # 这间没有圆刺也没有追踪怪，后面不用录了
                if len(fr) != h - c:
                    break  # 少了是停在半路，多了是吃心以后自己放完了过场
                c = h
        n = O['n']
        O['cam'] = O['cam'][:n]
        O['s'] = [(x, y, f, bytes(V[:n]), bytes(C[:n]), i0, i1, mv) for x, y, f, V, C, i0, i1, mv in SS.values()]
        O['tr'] = [(a, bytes(In[:n])) for a, In in TT.values()]
        O['kb'] = [(a, bytes(In[:n])) for a, In in KK.values()]
        if b == 0 and e == 0:  # 章首：起点那一刻从起点文件里读
            try:
                d = json.load(open(st))
                l = d.get('base', d)['level']
                O['cam0'] = (
                    l['camera'],
                    l['cameraOffset'],
                    [0, 0],
                    [0, 0],
                    False,
                    False,
                    ['None', 'BoostSequence', 'FinalBoss', 'FinalBossNoY', 'Lava'][l['cameraLockMode']],
                    l['cameraUpwardMaxY'],
                )
            except Exception:
                pass
        os.makedirs(XD, exist_ok=True)
        q = f'{p}.{os.getpid()}'
        pickle.dump(O, open(q, 'wb'))
        os.replace(q, p)
        return O


def sprow(X, idx, J, a, B=18.0, cap=128, every=False, lead=3):
    """往窗口里加圆刺的真时刻表。挑哪几颗：人类路线前后几帧、旁边够得着，而且人走到之前十来帧还没一直生效的；别的照旧当一直有效。every：全要（对拍用）"""
    SP = X.get('sp')
    sk = 'sk9' in J or 'osh' in J or 'snb' in J  # 有追踪怪、大堂经理的房间：没有要紧的圆刺也要算镜头
    if not SP or not (SP['s'] or sk and SP['n']):
        return
    import numpy as np

    n = len(idx) - 1
    i0 = idx[0] - SP['b'] if a else -1
    ii = np.clip(np.array(idx) - SP['b'], 0, SP['n'] - 1)
    P = np.array([r[:4] for r in J['rows']], dtype=float)
    S = SP['s']
    cam = SP['cam'][i0] if i0 >= 0 else SP.get('cam0')
    if cam is None or i0 >= SP['n']:
        return
    x = np.array([s[0] for s in S], dtype=float)
    y = np.array([s[1] for s in S], dtype=float)
    V = np.array([np.frombuffer(s[3], np.uint8) for s in S]).reshape(len(S), -1)[:, ii] if S else np.zeros((0, n + 1))
    C = np.array([np.frombuffer(s[4], np.uint8) for s in S]).reshape(len(S), -1)[:, ii] if S else V

    def band(v):
        q = np.maximum(1.5, np.abs(v) / 60)
        z = q.copy()
        [np.maximum(z, np.roll(np.pad(q, 4, mode='edge'), d)[4:-4], out=z) for d in (-1, 1, 2)]
        return B + 2.5 * z

    D = (np.abs(x[:, None] - P[:, 0]) < band(P[:, 2]) + 16) & (np.abs(y[:, None] - P[:, 1] + 6.0) < band(P[:, 3]) + 16)
    t0 = np.where(D.any(1), D.argmax(1), 10**6)
    t1 = np.where(D.any(1), n - D[:, ::-1].argmax(1), -1)
    L = []
    c0 = np.array([[c[0][0], c[0][1]] if c else [0, 0] for c in (SP['cam'][i] for i in ii)], dtype=float)
    for k in range(len(S)):
        s = S[k]
        gone = next((t for t in range(1, n + 1) if ii[t] > s[6]), -1) if s[6] < ii[-1] else -1
        if s[7] or s[5] > max(i0, 0):
            continue  # 跟着实心块动的、后来才有的，不管
        if t1[k] < 0:
            if every:
                L.append((9, k, 0, n + 4, 0, gone))
            continue
        lo, hi = max(0, int(t0[k]) - 12), min(n, int(t1[k]) + 3)
        on = C[k, lo : hi + 1].all()
        q = np.nonzero(V[k, : int(t0[k]) + 1] == 0)[0]
        tv = int(q[-1]) + 1 if len(q) else 0
        sl = min(
            (x[k] - c0[lo : hi + 1, 0] + 16).min(),
            (c0[lo : hi + 1, 0] + 336 - x[k]).min(),
            (y[k] - c0[lo : hi + 1, 1] + 16).min(),
            (c0[lo : hi + 1, 1] + 196 - y[k]).min(),
        )
        if on and not every and not (sl < 20 and tv > max(0, int(t0[k]) - 30)):
            continue
        L.append((0 if not on else 1, k, max(0, int(t0[k]) - 6), hi, max(0, tv - 40), gone))
    if not L and not sk:
        return
    L.sort()
    L = L[:cap]
    L.sort(key=lambda v: v[2])
    ta = X['ta']
    pad = 16
    i = idx[0]
    T0 = ta.get(i) or 0
    ts = []
    while len(ts) < pad:  # 窗口起点之前几帧的时钟：有就用真的（冻结时不走，只取变过的），到头了往前推
        i -= 1
        v = ta.get(i) if i >= 0 else f32((ts[-1] if ts else T0) - f32(0.0166667))
        if v is not None and v != (ts[-1] if ts else T0):
            ts.append(v)
    tm = X.get('tm')
    fu = []
    q = idx[-1]
    for t in range(1, 15):  # 窗口末尾以后再多给几帧：首领被提前碰到时，慢动作和锁镜头的东西整体提前
        if not tm:
            break
        while q + 1 < len(tm) and tm[q + 1] <= tm[idx[-1]] + t * T + 5:
            q += 1
        if ta.get(q) is None:
            break
        fu.append(q)
    ts = ts[::-1] + [ta.get(i) or 0 for i in list(idx) + fu]
    while len(ts) < pad + n + 1 + 16:
        ts.append(f32(ts[-1] + f32(0.0166667)))
    near = lambda q, w: w or bool(
        (
            (P[:, 0] > q[1] - 60) & (P[:, 0] < q[1] + q[3] + 60) & (P[:, 1] > q[2] - 60) & (P[:, 1] < q[2] + q[4] + 70)
        ).any()
    )  # 路线旁边的触发器
    J['sp'] = dict(
        pad=pad,
        ta=ts,
        s=[
            [S[k][0], S[k][1], S[k][2], S[k][3][max(i0, 0)], S[k][4][max(i0, 0)], r0, r1, f0, g]
            for _, k, r0, r1, f0, g in L
        ],
        cam=cam[0],
        cof=cam[1],
        anc=cam[2],
        lrp=cam[3],
        ig=int(bool(cam[4])) | int(bool(cam[5])) << 1,
        lk=['None', 'BoostSequence', 'FinalBoss', 'FinalBossNoY', 'Lava'].index(cam[6]),
        cuy=cam[7],
        tr=[q + [w[i0] if i0 >= 0 else 0] for q, w in SP['tr'] if near(q, i0 >= 0 and w[i0])],
        kb=[q + [w[i0] if i0 >= 0 else 0] for q, w in SP['kb']],
    )
    if sk:
        J['sp']['cam9'] = 1
    if J['sp']['lk'] and SP['lk']:
        p = SP['lk']['p']
        z = [p.get(i) for i in [int(ii[0])] * pad + [int(i) for i in ii] + [i - SP['b'] for i in fu]]
        z += [z[-1]] * (len(ts) - len(z))
        z = [z[t] or (z[t - 1] if t else None) for t in range(len(z))]
        z0 = next((q for q in z if q), (0, 0))
        J['sp'].update(lkp=[q or z0 for q in z], mxo=SP['lk']['mx'], myo=SP['lk']['my'])
