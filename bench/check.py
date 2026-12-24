"""自查一份稿子：能不能从章首放到章末，比旧稿快几帧，圈外动没动。

python3 bench/check.py                          每道题都放一遍，看环境对不对
python3 bench/check.py G09 我的稿子.tas           查一份稿子，按键 JSON 也行
python3 bench/check.py G09 我的稿子.tas --rooms   另外把两份每间进房的计时并排列出来

按键 JSON 是 {"inputs": ["12,R", "1,R,J,C", …]}，从起点那一帧开始，find.py 出的 改稿.json 就能直接用。
只要模拟器，不用编译 cpp/fp，也不用跑 prepare.py。环境变量 CELESTE_SIM 指到放模拟器的目录，见仓库首页的"准备"。
"""

import json
import os
import re
import subprocess
import sys
from pathlib import Path

BENCH = Path(__file__).resolve().parent
sys.path.insert(0, str(BENCH.parent / 'finder'))
import paths
import rules
import tasfile

TICKS = 170000  # 模拟器的计时单位，一帧这么多


class Sim:
    """开一个模拟器，读好起点。接口见 docs/simulator.md。"""

    def __init__(self, start):
        start = os.path.join(paths.STARTS, os.path.basename(start))
        exe = paths.SIM + '.exe' if os.name == 'nt' and not paths.SIM.endswith('.exe') else paths.SIM
        env = dict(os.environ, DOTNET_EnableDiagnostics='0', DOTNET_gcServer='0')
        pipe = subprocess.PIPE
        self.p = subprocess.Popen([exe, 'serve'], stdin=pipe, stdout=pipe, stderr=subprocess.DEVNULL, env=env)
        self.ask({'state': start})
        self.room = read(start)['level']['room']

    def ask(self, request):
        self.p.stdin.write(json.dumps(request).encode() + b'\n')
        self.p.stdin.flush()
        line = self.p.stdout.readline()
        reply = json.loads(line) if line else {'error': '模拟器退出了'}
        if not reply.get('ok'):
            sys.exit(f"模拟器不收：{str(reply.get('error'))[:300]}")
        return reply

    def play(self, inputs):
        """从起点放到底。房间一栏每项是 [开始换房是第几帧, 房间名, 进房是第几帧]，起点那间排第 0。"""
        r = self.ask({'inputs': inputs, 'stop_on_room': False, 'stop_on_cutscene': False, 'time': True, 'death_cause': True})
        first, rooms, dead = r['frames'][0][0], [[0, self.room, 0]], None
        for at, kind, name in r['events']:
            if kind == 'room':
                rooms.append([at - first, name, None])
            elif kind == 'entered' and len(rooms) > 1 and rooms[-1][2] is None:
                rooms[-1][2] = at - first
            elif kind == 'death' and dead is None:
                dead = at - first
        times = [round(t / TICKS) for t in r['times']]
        why = (r.get('deathCauses') or [None])[0]
        stop = [r['stop'], r['detail']]
        return {'按键': inputs, '房间': rooms, '计时': times[-1], '拍': times, '停在': stop, '死': dead, '死因': why}

    def close(self):
        self.p.stdin.close()
        self.p.wait()


def read(path):
    return json.loads(Path(path).read_text(encoding='utf-8'))


def problems():
    found = [p for kind in ('practice', 'exam') if (BENCH / kind).is_dir() for p in (BENCH / kind).iterdir()]
    return {p.name.split('_')[0]: p for p in sorted(found, key=lambda p: (p.parent.name != 'practice', p.name))}


def load(path, line):
    """读一份稿子，返回从起点那一帧开始的按键表，相邻的同一种按键并成一行。"""
    if str(path).lower().endswith('.json'):
        o = read(path)
        inputs = o['inputs'] if isinstance(o, dict) else o
    else:
        inputs = tasfile.convert(str(path), line)
    out = []
    for s in inputs:
        n, _, k = str(s).partition(',')
        if out and out[-1][1] == k:
            out[-1][0] += int(n)
        else:
            out.append([int(n), k])
    return [f'{n},{k}' if k else str(n) for n, k in out if n]


def last_line(path):
    """稿子末行写的计时。"""
    return int(re.findall(r'Time: .*\((\d+)\)', path.read_text(encoding='utf-8-sig'))[-1])


def everything():
    good = True
    for name, d in problems().items():
        q = read(d / 'problem.json')
        sim = Sim(q['start'])
        line = f"{name} {q['chapter']} {'、'.join(q['rooms'])}：旧稿 {q['clock']}"
        for which in ('旧稿', '新稿'):
            if not (d / f'{which}.tas').exists():
                continue
            want = q['clock'] + last_line(d / f'{which}.tas') - last_line(d / '旧稿.tas')
            for kind in ('tas', 'json'):
                z = sim.play(load(d / f'{which}.{kind}', q['start_line']))
                good &= z['计时'] == want and z['停在'] == q['end'] and z['死'] is None
            if which == '新稿':
                line += f"，新稿 {z['计时']}，快 {q['clock'] - z['计时']} 帧"
        sim.close()
        print(line)
    print('全部放到了章末，计时都对' if good else '有对不上的，看看模拟器、地图和起点快照是不是配套的')
    return 0 if good else 1


def side_by_side(old, new):
    def enter(z, i):
        return z['拍'][min(z['房间'][i][0], len(z['拍']) - 1)]

    print('房间\t旧稿\t这份\t快几帧')
    for i, r in enumerate(new['房间']):
        if i < len(old['房间']) and old['房间'][i][1] == r[1]:
            print(f'{r[1]}\t{enter(old, i)}\t{enter(new, i)}\t{enter(old, i) - enter(new, i)}')
        else:
            print(f'{r[1]}\t-\t{enter(new, i)}\t-')


def one(name, path):
    d = problems()[name]
    q = read(d / 'problem.json')
    sim = Sim(q['start'])
    old = sim.play(load(d / q['old_inputs'], q['start_line']))
    new = sim.play(load(path, q['start_line']))
    sim.close()
    if '--rooms' in sys.argv:
        side_by_side(old, new)
    if new['停在'] != old['停在'] or new['死'] is not None:
        at = len(new['拍']) if new['死'] is None else new['死']
        begin, room, entered = new['房间'][-1]
        since = at - (begin if entered is None else entered)
        why = '、'.join(str(x) for x in (new['死因'][1:] if new['死因'] else new['停在']) if x is not None)
        print(f"不行：没放到章末，{'停' if new['死'] is None else '死'}在 {room}，进房后第 {since} 帧（{why}）")
        return 1
    result = rules.outside(old, new, q['rooms'])
    bad = rules.broken(result)
    gap = old['计时'] - new['计时']
    print(f"{'不行' if bad else '行'}：放到了章末，计时 {new['计时']}，比旧稿{'快' if gap >= 0 else '慢'} {abs(gap)} 帧")
    if result.get('后面多了几帧'):
        print(f"圈外后面补等了 {result['后面多了几帧']} 帧，这是允许的")
    if bad:
        what = '，'.join(f'{k} {result[k]}' for k in bad)
        print(f"圈外动了：{what}。只许动 {'、'.join(q['rooms'])}，后面只许补等")
    return 1 if bad else 0


if __name__ == '__main__':
    given = [a for a in sys.argv[1:] if not a.startswith('--')]
    if given and (len(given) != 2 or given[0] not in problems()):
        sys.exit(__doc__)
    sys.exit(one(*given) if given else everything())
