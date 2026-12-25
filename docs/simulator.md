# 要一个什么样的模拟器

程序和模拟器打交道只有两种方式：一条导出地图的命令，一个常驻进程。接口照下面来，就能换成自己的模拟器。程序的位置在 `finder/paths.py` 里设。

## 导出地图

```bash
celeste-sim map Celeste/9-Core --side B      # 标准输出一份 JSON
```

| 键 | 内容 |
| --- | --- |
| `rooms[].name`、`x`、`y`、`width`、`height` | 房间名、左上角、大小，单位是像素 |
| `rooms[].solids` | 一行一个字符串，每个字符是 8×8 像素的一格，`#` 是实心 |
| `rooms[].entities`、`triggers` | 机关和触发器：`type`、`id`、`x`、`y`、`width`、`height`，加上地图里写的别的属性 |
| `filler` | 房间外面的实心块：`[x, y, 宽, 高]` |

坐标都是整章的坐标，和玛德琳的位置同一套。

## 常驻进程

`celeste-sim serve`：标准输入一行一个 JSON 请求，标准输出一行一个 JSON 回复。

先读起点，再一次次放按键。每次都从起点重新开始，不累积。进程用完不关，会接着读下一个起点，后读的顶掉先读的；读不进去就回 `"ok": false`：

```json
{"state": "starts/8B.json"}
{"inputs": ["12,R", "1,R,J", "15,R,J"], "stop_on_room": false, "time": true}
{"batch": [{"inputs": ["3,R"]}, {"inputs": ["4,R"]}]}
```

`batch` 的回复是 `{"ok": true, "results": [每组一份回复]}`。

**按键**：`"帧数,键,键…"`，只写帧数表示什么都不按。

| 键 | 意思 |
| --- | --- |
| `L` `R` `U` `D` | 方向 |
| `J` `K` | 跳 |
| `X` `Y` | 冲刺 |
| `Z` `V` | 蹲着冲 |
| `G` | 抓 |
| `T`、`C`、`B`、`P`、`N` | 交互、确认、返回、暂停、日志 |
| `O`、`Q` | 第二个确认键、快速重开。只有稿子里用到才要认 |
| `A:x:y` | 左摇杆，右和上为正，-1～1 |

**请求里可以带的**

| 键 | 意思 |
| --- | --- |
| `stop_on_death`、`stop_on_room`、`stop_on_cutscene` | 遇到死亡、换房、剧情停不停，不写就停 |
| `rows` | `"last"` 只回最后一帧；整数 N 只回第 N 帧起 |
| `time` | 另回计时 |
| `digest` | 另回末状态的摘要 |
| `player` | 另回玛德琳的全部内部字段，名字和游戏里的字段相同 |
| `set` | 开放之前先改她的这些字段，写法和 `player` 回来的一样 |
| `clock`、`set_clock` | 读、改关卡时钟：`{"TimeActive": 秒, "RawTimeActive": 秒}` |
| `track_fields` | `{"类型名": ["字段", …]}`，另回这类机关每帧的位置和这些字段。字段名可以带点往里取，例如 `Hold.Holder`。看不见的也要能给，例如管节拍块的 `CassetteBlockManager` |
| `death_cause` | 另回每次死亡是被什么弄死的 |

**回复**

| 键 | 内容 |
| --- | --- |
| `ok`、`error` | 成没成，没成的原因 |
| `stop`、`detail` | 为什么停：`done` 按键放完、`death`、`room`、`cutscene`（`detail` 是剧情名，吃心是 `Celeste.HeartGem`）、`save_quit`、`return_to_map` 返回地图、`complete` 过关、`unsupported` |
| `room` | 停下时在哪间 |
| `count` | 请求里写了 `rows` 才有：一共放了几帧 |
| `frames` | 每帧一行：`[帧号, x, y, 横速, 竖速, 状态, 冲刺数, 着没着地]` |
| `events` | `[帧号, 类型, 说明]`：`room` 开始换房、`entered` 进了新房间、`death`、`heart` 吃心、`reenter` 保存退出以后重新进来 |
| `time`、`times` | 最后的计时、每帧的计时，170000 是一帧。冻结帧不走 |
| `digest`、`digestPlayer`、`digestWorld` | 摘要。两种走法的摘要相同，后面照抄同样的按键，结果就相同（时钟另算） |
| `player`、`clock` | 见上 |
| `tracked` | `{"类型@房间#编号": [[帧号, x, y, 字段…], …]}` |
| `deathCauses` | `[帧号, 方式, 类型, 哪一个]` |

## 起点快照

程序把快照的路径原样交给模拟器，内容由模拟器自己定。只有两处会直接打开它，换格式的话要跟着改：

- `scan.py`、`fast.py`、`relay.py` 读 `level.room`，就是起点在哪间。
- `ext.py` 读章首那一刻的镜头：`level` 下的 `camera`、`cameraOffset`、`cameraLockMode`、`cameraUpwardMaxY`。读不到就跳过。

另外，`core.py` 会写一种"检查点"当起点用：`{"format": "celeste-sim-checkpoint/1", "inputs": 按键, "base": 快照}`。读入时先从快照把这串按键放完，再从那里接着。

## 要多快

一个窗口要问模拟器几百到几千次，每次几十到几百帧。短按键每秒能放一千组以上，搜起来才不卡。
