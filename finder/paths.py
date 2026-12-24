"""路径都在这里。平时只要设一个环境变量 CELESTE_SIM：放模拟器的目录，里面要有

    dist/celeste-sim      模拟器程序
    maps/*.bin            从自己的游戏 Content/Maps 拷来的地图
    starts/*.json         各章的起点快照

别的都有默认值，要改就设对应的环境变量。"""

import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
_S = os.path.abspath(os.environ.get('CELESTE_SIM', os.path.join(ROOT, 'sim')))
SIM = os.environ.get('CELESTE_SIM_EXE', os.path.join(_S, 'dist', 'celeste-sim'))  # 模拟器程序
MAPS = os.environ.get('CELESTE_SIM_MAPS', os.path.join(_S, 'maps'))  # 地图
STARTS = os.environ.get('CELESTE_SIM_STARTS', os.path.join(_S, 'starts'))  # 起点快照
DATA = os.environ.get(
    'FINDER_DATA', os.path.join(ROOT, 'data')
)  # prepare.py 生成的：章.json（按键）、章.map（地图）、tas/（展开的稿子）
WORK = os.environ.get('FINDER_WORK', os.path.join(ROOT, 'work'))  # 缓存，删了会重新算
FP = os.environ.get('FPBIN', os.path.join(ROOT, 'cpp', 'fp'))  # 轻量模型程序，编译方法见 README
CHAPTERS = os.path.join(ROOT, 'chapters.txt')
os.environ['SIMC_EXE'] = SIM
os.environ['CELESTE_SIM_MAPS'] = MAPS  # cpp/fp 自己也会开模拟器，从这两个变量找
for _d in (DATA, WORK, WORK + '/ext'):
    os.makedirs(_d, exist_ok=True)
