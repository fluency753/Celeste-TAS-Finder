"""底层：模拟器进程、按键展开、读人类路线、存检查点、换字段。路径都在 paths.py。"""

import weakref, shutil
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
_opn = weakref.WeakSet()  # 开着的模拟器，要省内存时关得掉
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
    _opn.clear()


os.register_at_fork(after_in_child=_forget)
atexit.register(lambda: [_end(_idle.pop()) for _ in range(len(_idle))])


def rest():
    """关掉手里不忙的模拟器，下次 ask 自己重开。起点文件不会变；检查点的文件会被下一个盖掉：没变过的先另存一份，已经被盖掉的就不关"""
    for s in list(_opn):
        if s.p is None or s.busy:
            continue
        if s.st in _ck and not s.own:
            try:
                if s.sig != _sig(s.st):
                    continue
                t = f'{s.st}.{os.getpid()}.{id(s)}'
                shutil.copyfile(s.st, t)
                _ck.add(t)
                s.st = s.own = t
            except OSError:
                continue
        p, s.p = s.p, None
        _end(p)
    while _idle:
        _end(_idle.pop())


def _sig(p):
    z = os.stat(p)
    return z.st_size, z.st_mtime_ns


def _whole(st, q):
    """每个任务开头都要从起点把整份稿子放一遍，结果又都一样：同一个起点、同一份稿子、同一个模拟器只放一次，记在 WHOLE 里。
    返回记在哪个文件；不是这种问法就返回 None"""
    if (
        st in _ck
        or 'inputs' not in q
        or set(q) - {'inputs', 'stop_on_death', 'stop_on_room', 'stop_on_cutscene', 'time', '_end'}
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
        self.own = None
        self.sig = None
        _opn.add(self)
        if st in _ck:
            self._open()  # 检查点的文件会被下一个盖掉，马上读；起点文件不会变，用到再读

    def _open(self):
        if self.st in _ck and not self.own:
            self.sig = _sig(self.st)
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
            r = self._ask({'state': self.st})
            ok = r.get('ok')  # 留着的坏了，或者起点读不进去：换个新的再读，免得拿上一个起点去回答
        if not ok:
            _end(self.p)
            self.p = None
            raise RuntimeError(
                f"起点读不进去 {self.st}：{str(r.get('error'))[:200]}"
            )  # 新开的也读不进去：以前照样往下走，算出来的全是错的

    def _ask(self, q):
        B = q.get('batch')
        L = B if B is not None else [q]
        cl = lambda x: (
            {k: v for k, v in x.items() if k != '_end' and not (k == 'rows' and '_end' in x)} if '_end' in x else x
        )
        q9 = dict(q, batch=[cl(x) for x in B]) if B is not None else cl(q)
        self.busy = True
        self.p.stdin.write(json.dumps(q9).encode() + b'\n')
        self.p.stdin.flush()
        l = self.p.stdout.readline()
        if not l:
            raise RuntimeError('模拟器退出')
        self.busy = False
        r = json.loads(l)
        if any('_end' in x for x in L):
            R = r.get('results') if B is not None else [r]
            [_cut(x, y) for x, y in zip(L, R or [])]
        return r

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
        if self.own:
            try:
                os.remove(self.own)  # 自己另存的那份检查点
            except OSError:
                pass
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


# 新版模拟器会把剧情、暂停菜单接着演下去。这四段稿子后面还带着下一段的按键，照旧在进那段剧情的那一帧算完：(剧情名, 官方稿到那儿多少帧, 再往后算几帧)。多放 600 帧，慢一些的稿子也到得了。进镜子那两段旧版是按下跳过的那一帧停的，多算 1 帧才和旧版的计时一样
ENDC = {
    '5Aa': ('CS04_MirrorPortal', 3766, 1),
    '5Ab': ('CS05_Reflection1', 2156, 0),
    '5Ac': ('CS05_SaveTheo', 1863, 0),
    '5Ba': ('CS04_MirrorPortal', 2983, 1),
}


def req(fr, ch, **k):
    q = dict(inputs=pack(fr), stop_on_death=ch not in TOL, stop_on_room=False, stop_on_cutscene=False, time=True)
    q.update(k)
    if ch in ENDC and not q['stop_on_room']:
        q['inputs'] = pack(fr[: ENDC[ch][1] + 600])
        q['_end'] = [ENDC[ch][0], ENDC[ch][2]]
    return q


def _cut(q, r):
    """到指定的剧情为止：后面的帧、计时、事件都不要"""
    nm, ex = q.get('_end') or (None, 0)
    v = (
        next((e for e in r.get('events') or [] if e[1] == 'cutscene' and str(e[2]).split(':')[-1] == nm), None)
        if nm and r.get('frames')
        else None
    )
    if v:
        i = min(v[0] - r['frames'][0][0] + ex, len(r['frames']) - 1)
        if 0 <= i < len(r['frames']):
            r['frames'] = r['frames'][: i + 1]
            r['times'] = (r.get('times') or [])[: i + 1]
            r['events'] = [e for e in r['events'] if e[0] <= v[0] + ex]
            r['stop'], r['detail'] = 'cutscene', nm
            r['time'] = r['times'][-1] if r['times'] else r.get('time')
    if q.get('rows') == 'last' and nm and r.get('frames'):
        r['count'] = len(r['frames'])
        r['frames'] = r['frames'][-1:]
        r['times'] = (r.get('times') or [])[-1:]
    return r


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


def first_room(st):
    """起点快照在哪间房"""
    return (json.load(open(st)).get('level') or {}).get('room') or '起点'


_bs = {}


def _base(st):
    """起点本身是检查点的：模拟器不认套两层的，拆成里面那份快照、它的按键、暂停菜单有没有 Mod 选项"""
    k = (st, _sig(st))
    if k not in _bs:
        raw = open(st).read()
        _bs.clear() if len(_bs) > 3 else None
        if '"celeste-sim-checkpoint/1"' in raw[:200]:
            d = json.loads(raw)
            _bs[k] = (
                json.dumps(d['base']),
                expand(d['inputs']),
                ',"mod_options":' + json.dumps(d['mod_options']) if d.get('mod_options') is not None else '',
            )
        else:
            _bs[k] = (raw, [], '')
    return _bs[k]


def d0st(st):  # 起点是检查点的：那一刻有几个冲刺。第一帧就冲的，从后面几帧里数不出来
    d = json.load(open(st))
    return ((d.get('player') or {}).get('dashes') or 0) if 'checkpoint' in str(d.get('format')) else 0


def ckpt(st, fr, path):
    _ck.add(path)
    raw, pre, mo = _base(st)
    with open(path, 'w') as f:
        f.write(
            '{"format":"celeste-sim-checkpoint/1","inputs":'
            + json.dumps(pack(pre + list(fr)))
            + mo
            + ',"base":'
            + raw
            + '}'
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
