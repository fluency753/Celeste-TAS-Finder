"""接口：新走法接回底稿的那一格，按键怎么接。直接照抄后文有两种接错：底稿在接口处还按着跳或冲，新走法上一格没按，游戏当成重新按下，多跳、多冲一次；反过来，底稿是新按下，新走法已经按着同一个键，这一下就没了。
照直接回去不行的，再试这几种：把后文开头还按着的键松掉、换成新走法正按着的那个同功能的键、提前几格就按住；新按下的换成同功能的另一个键，或者先松一两格"""

GP = [('J', 'K'), ('X', 'Y'), ('Z', 'V')]


def ks(l):
    return [k for k in l.split(',')[1:] if k]


def mk(s):
    return ','.join(['1'] + s)


def has(l, g):
    return [k for k in ks(l) if k in g]


def rep(l, a, b):
    return mk([b if k == a else k for k in ks(l) if k != a or b])  # 把键 a 换成 b，b 是空的就松开


def clash(p, H, i):
    """新走法最后一格是 p，接到底稿第 i 格后面：有没有键会多按一次、少按一次"""
    if i + 1 >= len(H):
        return False
    for g in GP:
        b0, t0, p0 = has(H[i], g), has(H[i + 1], g), has(p, g)
        if any(k in b0 and k not in p0 or k not in b0 and k in p0 for k in t0):
            return True
    return False


def joins(w, H, i):
    """w 接到底稿第 i 格后面的另几种接法：[(名字, 新的 w, 新的 i)]，后文照旧从新的 i 后面抄起。不含照直接"""
    if not w or not clash(w[-1], H, i):
        return []
    p = w[-1]
    R = [('', [], [])]  # 名字、后文开头改过的几格、w 末尾先按住（先松开）哪些键
    for g in GP:
        N = []
        b0, p0 = has(H[i], g), has(p, g)
        for nm, hd, pre in R:
            at = lambda q: hd[q] if q < len(hd) else H[i + 1 + q]
            m = len(H) - i - 1
            t0 = has(at(0), g)
            held = [k for k in t0 if k in b0]
            fresh = [k for k in t0 if k not in b0]

            def run(ok, ch):
                n = 0
                while n < m and ok(at(n)):
                    n += 1
                return [ch(at(q)) for q in range(n)] + hd[n:]

            if held and held[0] not in p0:
                L = held[0]
                if p0:
                    N.append((f'{nm}跟{p0[0]}', run(lambda l: L in ks(l), lambda l: rep(l, L, p0[0])), pre))
                N.append((f'{nm}松{L}', run(lambda l: L in ks(l), lambda l: rep(l, L, '')), pre))
                if L in 'JK' and not p0:
                    N.append((f'{nm}先按{L}', hd, pre + [L]))
            elif fresh and fresh[0] in p0:
                a, b = g
                N.append(
                    (
                        f'{nm}换{a}{b}',
                        run(lambda l: has(l, g), lambda l: mk([b if k == a else a if k == b else k for k in ks(l)])),
                        pre,
                    )
                )
                N.append((f'{nm}先松{fresh[0]}', hd, pre + ['-' + fresh[0]]))
            else:
                N.append((nm, hd, pre))
        R = N
    O = []
    for nm, hd, pre in R:
        for n in ((1, 2) if all(q[0] == '-' for q in pre) else (1, 3, 6)) if pre else (0,):
            v = w[:]
            if n >= len(v):
                break
            for L in pre:
                for q in range(len(v) - n, len(v)):
                    v[q] = rep(v[q], L[1:], '') if L[0] == '-' else v[q] if L in ks(v[q]) else mk(ks(v[q]) + [L])
            O.append((nm + (str(n) if n else ''), v + hd, i + len(hd)))
    return O
