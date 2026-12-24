"""底层：模拟器进程、按键展开、读人类路线、存检查点、换字段。路径都在 paths.py。"""

import json, os, re, subprocess, tempfile, itertools, hashlib
from paths import ROOT, SIM, MAPS, STARTS, DATA, WORK, FP, CHAPTERS

T = 170000  # 计时的一帧
CH = {}
for l in open(CHAPTERS, encoding='utf-8'):
    f = l.split('#')[0].split()
    if len(f) >= 6:
        CH[f[0]] = dict(tas=f'{DATA}/tas/{f[1]}', start=f'{STARTS}/{f[2]}.json', line=f[3], sid=f[4], side=f[5])
TOL = {'6A'}  # 这一章的人类路线里有保存退出，不能一死就停


class Sim:
    def __init__(self, st):
        self.p = subprocess.Popen(
            [SIM, 'serve'],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            env=dict(os.environ, DOTNET_EnableDiagnostics='0', CELESTE_SIM_MAPS=MAPS, DOTNET_gcServer='0'),
        )
        self.ask({'state': st})

    def ask(self, q):
        self.p.stdin.write(json.dumps(q).encode() + b'\n')
        self.p.stdin.flush()
        l = self.p.stdout.readline()
        if not l:
            raise RuntimeError('模拟器退出')
        return json.loads(l)

    def close(self):
        try:
            self.p.stdin.close()
            self.p.wait(10)
        except Exception:
            self.p.kill()

    def __enter__(self):
        return self

    def __exit__(self, *a):
        self.close()


def expand(inp):
    o = []
    for s in inp:
        n, _, k = s.partition(',')
        o += ['1,' + k if k else '1'] * int(n)
    return o


def pack(f):
    o = []
    for s in f:
        if o and o[-1][1] == s:
            o[-1][0] += 1
        else:
            o.append([1, s])
    return [f'{n}{s[1:]}' for n, s in o]


def human(ch):
    return expand(json.load(open(f'{DATA}/{ch}.json'))['inputs'])


def tasplan(tas, ch, line=None):
    import tasfile

    try:
        return expand(tasfile.convert(tas, int(line or CH[ch]['line']), 'Precise' if ch == '6A' else 'Ignore'))
    except (ValueError, IndexError, KeyError):
        return None


def req(fr, ch, **k):
    q = dict(inputs=pack(fr), stop_on_death=ch not in TOL, stop_on_room=False, stop_on_cutscene=False, time=True)
    q.update(k)
    return q


def events(r):
    """换房、进房、死亡。每项 (类型, 帧下标, 说明, 计时帧)"""
    f0 = r['frames'][0][0]
    n = len(r['times'])
    o = []
    for e in r.get('events') or []:
        if e[1] in ('room', 'entered', 'death', 'heart'):
            i = e[0] - f0
            o.append((e[1], i, e[2], round(r['times'][min(max(i, 0), n - 1)] / T)))
    return o


def rooms(r):
    """每次换房 [开始换房下标, 目标房, 进房下标, 开始换房计时, 进房计时]；遇到死亡就停"""
    o = []
    for t, i, d, c in events(r):
        if t == 'room':
            o.append([i, d, None, c, None])
        elif t == 'entered' and o and o[-1][2] is None:
            o[-1][2], o[-1][4] = i, c
        elif t == 'death':
            break
    return o


def state_at(s, fr, i):
    r = s.ask(
        dict(
            inputs=pack(fr[: i + 1]),
            stop_on_death=False,
            stop_on_room=False,
            stop_on_cutscene=False,
            rows='last',
            player=True,
            clock=True,
            time=True,
            digest=True,
        )
    )
    if not r.get('player'):
        raise RuntimeError('那一帧没有人物')
    return r


def ckpt(st, fr, path):
    with open(path, 'w') as f:
        f.write(
            '{"format":"celeste-sim-checkpoint/1","inputs":' + json.dumps(pack(fr)) + ',"base":' + open(st).read() + '}'
        )
    return path


NOSET = re.compile(
    r'^(MInput\.|Engine\.|Input\.(?!Jump\.bufferCounter|Dash\.bufferCounter|CrouchDash\.bufferCounter|Grab\.bufferCounter))'
)
G6 = ['x', 'y', 'vx', 'vy', '其余', '时钟']


def differ(c, h):
    """c、h 两份人物字段里不同的字段名（去掉位置、速度、不能改的）"""
    return [
        k
        for k in h
        if k in c and c[k] != h[k] and k not in ('Position', 'movementCounter', 'Speed') and not NOSET.match(k)
    ]


def mix(c, h, S, extra=None):
    """在 c 上把 S 里的组换成 h 的值，返回 set 用的字典。extra：另外要换的单个字段名"""
    P, M, V = list(c['Position']), list(c['movementCounter']), list(c['Speed'])
    if 'x' in S:
        P[0], M[0] = h['Position'][0], h['movementCounter'][0]
    if 'y' in S:
        P[1], M[1] = h['Position'][1], h['movementCounter'][1]
    if 'vx' in S:
        V[0] = h['Speed'][0]
    if 'vy' in S:
        V[1] = h['Speed'][1]
    o = {'Position': P, 'movementCounter': M, 'Speed': V}
    for k in (differ(c, h) if '其余' in S else (extra or [])):
        o[k] = h[k]
    return o


def judge(r, end):
    """(走过几次换房, 到没到同一个结尾, 错误, 死因, 计时)"""
    if r.get('ok') is False or r.get('error'):
        return dict(n=-1, ok=False, err=str(r.get('error'))[:200])
    n = 0
    dead = False
    for e in r.get('events') or []:
        if e[1] == 'death':
            dead = True
            break
        if e[1] == 'room':
            n += 1
    d = r.get('deathCauses') or []
    return dict(
        n=n,
        ok=(not dead) and [r.get('stop'), r.get('detail')] == end,
        dead=dead,
        cause=d[0][1:4] if d else None,
        stop=[r.get('stop'), r.get('detail')],
        t=r.get('time'),
    )


def batch(s, tail, ch, sets, clocks, size=64, **k):
    out = []
    for a in range(0, len(sets), size):
        b = []
        for st, ck in zip(sets[a : a + size], clocks[a : a + size]):
            q = req(tail, ch, rows='last', death_cause=True, **k)
            if st:
                q['set'] = st
            if ck:
                q['set_clock'] = ck
            b.append(q)
        r = s.ask({'batch': b})
        out += r.get('results') or [{'ok': False, 'error': str(r)[:300]}] * len(b)
    return out
