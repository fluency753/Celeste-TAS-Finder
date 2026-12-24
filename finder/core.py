"""底层：模拟器进程、按键展开、读人类路线、存检查点、换字段。路径都在 paths.py。"""

import json, os, re, subprocess, tempfile, itertools, hashlib, atexit
from paths import ROOT, SIM, MAPS, STARTS, DATA, WORK, FP, CHAPTERS

T = 170000  # 计时的一帧
CH = {}
for l in open(CHAPTERS, encoding='utf-8'):
    f = l.split('#')[0].split()
    if len(f) >= 6:
        CH[f[0]] = dict(tas=f'{DATA}/tas/{f[1]}', start=f'{STARTS}/{f[2]}.json', line=f[3], sid=f[4], side=f[5])
TOL = {'6A'}  # 这一章的人类路线里有保存退出，不能一死就停
KEEP = int(os.environ.get('SIM_KEEP', 2))  # 用完的模拟器留几个接着用：新开一个要重新热身，很慢
WHOLE = WORK + '/whole'  # 整份稿子放一遍的结果记在这里
_idle = []  # 留着的模拟器
_ck = set()  # 我们自己写出来的检查点
_wk = {}


def _spawn():
    return subprocess.Popen(
        [SIM, 'serve'],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        env=dict(os.environ, DOTNET_EnableDiagnostics='0', CELESTE_SIM_MAPS=MAPS, DOTNET_gcServer='0'),
    )


def _end(p):
    try:
        p.stdin.close()
        p.wait(10)
    except Exception:
        p.kill()


def _forget():  # 分出来的子进程：父进程留着的模拟器不归我用，只关掉手里这一份管道
    for p in _idle:
        for f in (p.stdin, p.stdout):
            try:
                f.close()
            except Exception:
                pass
    _idle.clear()


os.register_at_fork(after_in_child=_forget)
atexit.register(lambda: [_end(_idle.pop()) for _ in range(len(_idle))])


def _whole(st, q):
    """每个任务开头都要从起点把整份稿子放一遍，结果又都一样：同一个起点、同一份稿子、同一个模拟器只放一次，记在 WHOLE 里。
    返回记在哪个文件；不是这种问法就返回 None"""
    if (
        st in _ck
        or 'inputs' not in q
        or set(q) - {'inputs', 'stop_on_death', 'stop_on_room', 'stop_on_cutscene', 'time'}
    ):
        return None
    if st not in _wk:
        _wk[st] = json.dumps(
            [
                [p, os.stat(p).st_size, os.stat(p).st_mtime_ns]
                for p in (SIM, os.path.join(os.path.dirname(SIM), 'celeste-sim.dll'), os.path.abspath(st))
                if os.path.exists(p)
            ]
        )
    return f"{WHOLE}/{hashlib.sha1((_wk[st] + json.dumps(q)).encode()).hexdigest()[:24]}.json"


class Sim:
    def __init__(self, st):
        self.st = st
        self.p = None
        self.busy = False
        if st in _ck:
            self._open()  # 检查点的文件会被下一个盖掉，马上读；起点文件不会变，用到再读

    def _open(self):
        self.p = _idle.pop() if _idle else _spawn()
        self.busy = False
        try:
            ok = self._ask({'state': self.st}).get('ok')
        except Exception:
            ok = False
        if not ok:
            _end(self.p)
            self.p = _spawn()
            self.busy = False
            self._ask({'state': self.st})  # 留着的坏了，或者起点读不进去：换个新的再读，免得拿上一个起点去回答

    def _ask(self, q):
        self.busy = True
        self.p.stdin.write(json.dumps(q).encode() + b'\n')
        self.p.stdin.flush()
        l = self.p.stdout.readline()
        if not l:
            raise RuntimeError('模拟器退出')
        self.busy = False
        return json.loads(l)

    def ask(self, q):
        w = _whole(self.st, q)
        if w:
            try:
                return json.load(open(w))
            except Exception:
                pass
        if self.p is None:
            self._open()
        r = self._ask(q)
        if w and r.get('ok'):
            try:
                os.makedirs(WHOLE, exist_ok=True)
                t = f'{w}.{os.getpid()}'
                with open(t, 'w') as f:
                    json.dump(r, f)
                os.replace(t, w)
            except OSError:
                pass
        return r

    def close(self):
        p, self.p = self.p, None
        if p is None:
            return
        if not self.busy and p.poll() is None and len(_idle) < KEEP:
            _idle.append(p)
        else:
            _end(p)

    def __enter__(self):
        return self

    def __exit__(self, *a):
        self.close()


def lost(x):
    """模拟器被系统杀掉、管道断了、内存或硬盘不够：不是搜不到，是没搜成"""
    return isinstance(x, (OSError, EOFError, MemoryError, json.JSONDecodeError)) or '模拟器退出' in repr(x)


def gone(o):
    """这个任务里有没有没搜成的：有就别记成做完，主程序用 7 退出，下次重做"""
    return '"没搜成"' in json.dumps(o, ensure_ascii=False, default=str)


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
    _ck.add(path)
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
