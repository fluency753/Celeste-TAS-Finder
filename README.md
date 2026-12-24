# Celeste-TAS-Finder

给一份能放完的《蔚蓝》官图 TAS，自动找更快的改法。

它沿着稿子的路线，在两边十几到四十来像素里大批试别的按法，看能不能早几帧、又回到和原来一样的状态。回到一样了，后面照抄就行。找到的每一处都放回完整模拟器，从头放到尾，不死、又更快才算数。

> **要配一个逐帧模拟器才能跑，这里不带。** 起点、机关怎么动、最后核对，都靠模拟器算。要接自己的模拟器，看 [docs/simulator.md](docs/simulator.md)。

## 能找到什么，找不到什么

| 找得到 | 说明 |
| --- | --- |
| 小改 | 换几个按键，早 1～3 帧回到原来的路线 |
| 跨房的小改 | 这间不早，但出房更快，下一间才早 |
| 凑帧 | 单独一处会撞上"每 3 帧查一次"的刺，几处加起来凑满 3 帧就过得去 |
| 旁边的走法 | 离原路线三四十像素以内，换个走法也能找到一部分，靠宽搜（`wide`） |

| 找不到 | 说明 |
| --- | --- |
| 换一条路 | 离原路线四五十像素以上的走法，超出它找的范围。先手搭一份能放完的粗稿，再交给它磨 |
| 先亏后赚 | 中途偏出去很远，前一百来帧看着更差 |
| 少停一次暂停 | 只会把整组暂停往前往后挪，不会重新设计停法 |
| 早一步触发某些机关 | 神庙门、追踪怪、节拍块、锁着的方块、水晶之心大门会跟着人早。杂物开关、大堂经理、雪球，还有钥匙就在同一间的锁，仍照原稿那一遍的时间来 |
| 晚一步碰到首领 | 首领照原稿的时间飞走，晚到就碰不上，这种走法会被丢掉 |

所以没找到，不等于没有。

## 准备

- Linux，Windows 上用 WSL2。Python 3.10 以上，装 `numpy`。`g++` 要支持 C++17。
- 内存：每个线程 0.3 GB 左右，细搜（`fine`）0.4 GB，宽搜（`wide`）0.5～1 GB。不够的话，搜索会被系统杀掉。
- 一个放模拟器的目录，里面三样：

  | 位置 | 内容 |
  | --- | --- |
  | `dist/celeste-sim` | 模拟器程序 |
  | `maps/*.bin` | 从自己的游戏 `Content/Maps` 拷来的地图 |
  | `starts/*.json` | 各章的起点快照，名字见 `chapters.txt` 第三列 |

  模拟器更新到 6755476 以后更快，旧的也能用。

- 人类 TAS 仓库，自己克隆。

```bash
export CELESTE_SIM=/放模拟器的目录

git clone https://github.com/VampireFlower/CelesteTAS ../CelesteTAS
g++ -O3 -march=native -std=c++17 -pthread -o cpp/fp cpp/fp.cpp     # 二十秒左右
python3 prepare.py ../CelesteTAS                                   # 换算稿子、导出地图，再各放一遍核对
```

最后一条会列出 30 段，每段都写"好了"就行。官方稿子更新以后重新跑一遍。

## 用

```bash
python3 finder/find.py 8B --out out/8B --min 60 --threads 8                  # 整章，从官方稿子出发，60 分钟
python3 finder/find.py 7A --out out/7A --rooms a-01,b-02 --min 60            # 只许改这两间，也可以写第几间：3-7,9
python3 finder/find.py 8B --out out/mine --tas 我的稿子.tas --min 60          # 从自己的稿子出发
python3 finder/find.py 8B --out out/8B --min 60 --数                         # 只数还有多少个窗口没搜，不搜
```

| 参数 | 意思 |
| --- | --- |
| 章 | `1A`、`8B`、`6C` 这样。5A 分四段：`5Aa`～`5Ad`；5B、7B 各分两段：`5Ba` `5Bb`、`7Ba` `7Bb`；第 9 章是 `9`。全部名字在 `chapters.txt` |
| `--tas`、`--plan` | 从哪份稿子出发。`--tas` 是 `.tas`，起始行会自己找，找不到就用 `--line` 指定；`--plan` 是按键 JSON，例如上一次的 `改稿.json` |
| `--rooms`、`--frames` | 只许改哪几间，或展开以后的第几帧到第几帧 |
| `--min`、`--threads` | 最多几分钟、几个线程。都搜完了会提前停 |
| `--stages` | 搜哪几步，用逗号隔开，默认全部：`win` 窗口、`reset` 从起跳点重来、`chain` 连着搜两间、`cross` 跨房窗口、`fine` 细搜、`wide` 宽搜、`seed` 换随机种子 |

结果都在 `--out` 的目录里：

| 文件 | 内容 |
| --- | --- |
| `结果.json` | 原来多快、改完多快、改在哪、核对结果 |
| `改稿.json` | 改完的整份按键，能直接再当 `--plan` 喂回来 |
| `改动.txt` | 逐处的新旧按键 |
| `过程.txt` | 过程记录，没搜到底的窗口、中途出的错都写在这里 |
| `原稿.json`、`做完.jsonl`、`work/` | 出发的那份稿子、搜过哪些窗口、中间结果 |

中断了不要紧，同一条命令再跑一遍，搜过的窗口会跳过，被系统杀掉的会重做。

**要多少算力**（估的）：全部 30 段搜完前四步，大约 30 个 CPU 小时，其中 8B 一两个，7A 四五个。细搜另要差不多一样多，宽搜再要 50 个左右。

### 先试一次

拿官方 8B 的上一版（2026-09-14，7159 帧），只搜 c-04 这一间。官方当天在这间又快了 1 帧，它也能找到：

```bash
git -C ../CelesteTAS show 8781800:8B.tas > /tmp/8B_old.tas
python3 finder/find.py 8B --tas /tmp/8B_old.tas --rooms c-04 --stages win,chain --no-gate --min 30 --threads 7 --out out/test
```

## 要留意的

- 模拟器里成立的，最后都要拿游戏放一遍。
- 计时从起点那一帧算起，和 `.tas` 末行写的数差一个固定值。
- 找到的改法不一定最简，里面可能带着没用的改动。
- 程序是 AI 写的。拿它找到的改动，交给人类 TAS 仓库之前，先问那边的维护者收不收，并且说明是程序找的。

## 怎么找的

见 [docs/how-it-works.md](docs/how-it-works.md)。

## 题库

[bench](bench/README.md) 里有 20 道题，给 LLM 和别的优化程序比赛用：给一份旧稿，圈出几间房，换一种更快的走法。这些改法找帧程序自己几乎找不到。

## 来历和许可

- 代码按 [MIT](LICENSE) 许可。
- `cpp/lite2.hpp` 是轻量物理模型：规则对照反编译的游戏代码读出来，用 C++ 重写，这里没有游戏原代码。玛德琳那部分，开发者自己公开过：[NoelFB/Celeste](https://github.com/NoelFB/Celeste)。
- `finder/tas.py` 的摇杆换算照 [CelesteTAS](https://github.com/EverestAPI/CelesteTAS-EverestInterop)（MIT）写。
- 这里不带游戏文件、地图、快照和模拟器。《蔚蓝》的版权归 Maddy Makes Games。
- `.tas` 只有 `bench` 里那些题。它们是人类 TASer 的作品，原样取自 [VampireFlower/CelesteTAS](https://github.com/VampireFlower/CelesteTAS)，不在上面的 MIT 许可里。
