"""只算真正在跑的时间。runsec() 和 time.time() 一样只拿来算差，但任务被暂停（收到 SIGSTOP，给别的程序让路）的那一段不算进去。
做法：一个小线程每 0.2 秒记一次，两次之间最多算 1 秒；整个任务被停住时它也停住，醒来那一大段只算 1 秒。"""

import os, threading, time

_a = [0.0]


def _beat():
    t = time.monotonic()
    while True:
        time.sleep(0.2)
        n = time.monotonic()
        _a[0] += min(n - t, 1.0)
        t = n


def _go():
    threading.Thread(target=_beat, daemon=True).start()


_go()
os.register_at_fork(after_in_child=_go)  # 分出去的子进程里线程不会跟过去，要重新起一个


def runsec():
    return _a[0]
