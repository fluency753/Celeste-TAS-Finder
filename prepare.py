"""准备数据：把官方稿子换算成模拟器的按键，把地图导成 JSON，再从头放一遍看对不对。

用法：python3 prepare.py 官方仓库目录 [--only 8B,7A]

官方仓库是人类 TAS 仓库，自己克隆：git clone https://github.com/VampireFlower/CelesteTAS
结果放在 data/：章.json 是按键，章.map 是地图，tas/ 是摊开以后的稿子。官方稿子更新以后重新跑一遍就行。
"""

import argparse
import json
import os
import subprocess
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'finder'))
import decals
import tasfile
from core import CH, TOL, Sim, req, expand
from paths import CHAPTERS, DATA, MAPS, SIM


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('repo', help='官方仓库的目录')
    p.add_argument('--only', help='只准备这几段，例如 8B,7A')
    z = p.parse_args()
    if not os.path.exists(SIM):
        sys.exit(f'找不到模拟器 {SIM}。先设好环境变量 CELESTE_SIM，见 README')
    names = z.only.split(',') if z.only else list(CH)
    os.makedirs(f'{DATA}/tas', exist_ok=True)
    bad = 0
    for ch in names:
        c = CH[ch]
        name = os.path.basename(c['tas'])
        try:
            flat = tasfile.flatten(os.path.join(z.repo, name))
            with open(c['tas'], 'w', encoding='utf-8') as f:
                f.write('\n'.join(flat) + '\n')
            keys = tasfile.convert(c['tas'], int(c['line']), 'Precise' if ch == '6A' else 'Ignore')
        except (OSError, ValueError) as e:
            print(f'{ch:4} 换算不了：{e}')
            bad += 1
            continue
        with open(f'{DATA}/{ch}.json', 'w') as f:
            json.dump(dict(input_format='celeste_ai', inputs=keys), f)
        env = dict(os.environ, CELESTE_SIM_MAPS=MAPS, DOTNET_EnableDiagnostics='0')
        r = subprocess.run([SIM, 'map', c['sid'], '--side', c['side']], capture_output=True, text=True, env=env)
        if r.returncode:
            print(f'{ch:4} 导不出地图：{(r.stderr or r.stdout)[-200:]}')
            bad += 1
            continue
        with open(f'{DATA}/{ch}.map', 'w') as f:
            json.dump(
                decals.add(json.loads(r.stdout), decals.bin_path(MAPS, c['sid'], c['side'])), f, ensure_ascii=False
            )
        with Sim(c['start']) as s:
            y = s.ask(dict(req(expand(keys), ch), stop_on_death=ch not in TOL, rows='last'))
        dead = sum(e[1] == 'death' for e in y.get('events') or [])
        ok = not dead and y.get('stop') in ('cutscene', 'unsupported', 'save_quit', 'return_to_map', 'complete')
        bad += not ok
        print(
            f"{ch:4} {'好了' if ok else '不对'}：{round((y.get('time') or 0) / 170000)} 帧，停在 {y.get('room')} 的 {y.get('detail')}，死 {dead} 次",
            flush=True,
        )
    sys.exit(bool(bad))


if __name__ == '__main__':
    main()
