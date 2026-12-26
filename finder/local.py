"""局部省帧：一段走法早 L 帧回到和人类一样的状态，但后面被“每 3 帧查一次”的圆刺、闪电吃掉。把关卡时钟拨回人类那一刻再照抄后文，走得到章末就记下来，
留给 find.py 去凑（早 3 帧、6 帧时相位和人类一样，几乎都留得住）。"""

import json, os, hashlib
from core import *

LD = os.environ.get('HT_OUT', WORK) + '/local'
_hc = {}


def phase_dead(cause):
    return bool(cause) and any(k in str(cause) for k in ('CrystalStaticSpinner', 'Lightning', 'DustStaticSpinner'))


def local_gain(st, ch, S0, H, fr, i, end, tol, tmp):
    """fr：从章首起走到合并点的整串按键；i：对上的人类下标"""
    k = (ch, i)
    if k not in _hc:
        _hc[k] = {a: b for a, b in state_at(S0, H, i)['clock'].items() if a in ('TimeActive', 'RawTimeActive')}
    try:
        with Sim(ckpt(st, fr, f'{tmp}/lg.json')) as s:
            y = s.ask(dict(req(H[i + 1 :], ch, rows='last', death_cause=True), set_clock=_hc[k], stop_on_death=not tol))
    except RuntimeError as x:
        if '起点读不进去' in str(x):
            return False
        raise
    q = judge(y, end)
    return q['ok'] or (tol and [y.get('stop'), y.get('detail')] == end)


def keep(ch, tag, j, room, L, a, i, w, src):
    os.makedirs(LD, exist_ok=True)
    h = hashlib.sha1('\n'.join(w).encode()).hexdigest()[:8]
    p = f'{LD}/{ch}_{j}_{room}_{L}_{h}.json'
    json.dump(
        dict(ch=ch, j=j, room=room, lead=L, a=a, tail=i, window=pack(w), src=src, tag=tag),
        open(p, 'w'),
        ensure_ascii=False,
    )
    return p
