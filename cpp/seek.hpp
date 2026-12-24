// 神庙门、追踪怪：窗口里要读的都在这儿读（seek.py 写的 tg、sk9、dbt 三个键），fp.cpp 只在几处各调一行。规则在 seek.inc
#pragma once
#include "held.hpp"

// .NET 的 Random(种子).NextDouble()：每只怪各有一个，种子都是房间名各字符编码之和
inline std::vector<double> netRandom(int seed, int n) {
    const int MB = 2147483647;
    int a[56] = {0}, sub = seed == INT32_MIN ? MB : std::abs(seed), mj = 161803398 - sub, mk = 1;
    a[55] = mj;
    for (int i = 1, ii = 0; i < 55; i++) {
        if ((ii += 21) >= 55)
            ii -= 55;
        a[ii] = mk;
        mk = mj - mk;
        if (mk < 0)
            mk += MB;
        mj = a[ii];
    }
    for (int k = 1; k < 5; k++)
        for (int i = 1; i < 56; i++) {
            int m = i + 30;
            if (m >= 55)
                m -= 55;
            a[i] = (int)((unsigned)a[i] - (unsigned)a[1 + m]);
            if (a[i] < 0)
                a[i] += MB;
        }
    std::vector<double> o;
    int p = 0, q = 21;
    while (n-- > 0) {
        if (++p >= 56)
            p = 1;
        if (++q >= 56)
            q = 1;
        int r = a[p] - a[q];
        if (r == MB)
            r--;
        if (r < 0)
            r += MB;
        a[p] = r;
        o.push_back(r * (1.0 / MB));
    }
    return o;
}
// 门：每扇 [x, y, 高, 现在多高, 开着, 锁着, 画到多高, 画的速度, 拿西奥那种门的等待, 走到第几步, 还剩几秒]
template <class G>
inline void gateRows(S &s, const World &W, const G &get, int k) {
    auto q = get("tg");
    if (!q)
        return;
    for (size_t i = 0; i < W.gates.size(); i++)
        for (auto &z : q->a[k].a)
            if (std::fabs(W.gates[i].x - z.a[0].n) + std::fabs(W.gates[i].y - z.a[1].n) < .5) {
                auto &g = s.g[i];
                auto v = [&](int j) {
                    return (float)z.a[j].n;
                };
                if (W.gates[i].type == 1 && v(4) == 0) {
                    if (!g.ph && v(9) > 0) {
                        g.ph = (int8_t)v(9);
                        g.t = v(10);
                    }
                    continue;
                }
                g.h = v(3);
                g.open = v(4) != 0;
                g.lock = v(5) != 0;
                g.dh = v(6);
                g.dv = v(7);
                g.hw = v(8);
                g.ph = (int8_t)v(9);
                g.t = v(10);
                if (W.gates[i].type == 1 && g.open)
                    g.ph = 3;
            }
}
// 怪：每只 [x, y, 零头 x y, 速度 x y, 状态, 有碰撞, 见到人的地方 x y, 见过人, 找到路, 路走到第几个点, 自己的计时, 蓄力, 急停, 协程还等多久, 协程第几步, 挑过几次巡逻点, 两个正弦, 找路时它在哪 x y, 那时各扇门 [x, y, 高]…]
inline void skRow(SKB &B, const World &W, const JV &q, double ta) {
    B = SKB{};
    B.tr = 1.f;
    B.ta = (float)ta;
    int i = 0;
    for (auto &z : q.a) {
        if (i >= 8)
            break;
        auto &k = B.k[i];
        auto v = [&](int j) {
            return (float)z.a[j].num();
        };
        if (z.a.empty()) {
            k.fl = LSim::SKD;
            i++;
            continue;
        }
        k.x = (int16_t)v(0);
        k.y = (int16_t)v(1);
        k.rx = v(2);
        k.ry = v(3);
        k.vx = v(4);
        k.vy = v(5);
        k.st = (int8_t)v(6);
        k.lx = v(8);
        k.ly = v(9);
        k.pi = (int16_t)v(12);
        k.u = v(13);
        k.wt = v(16);
        k.ph = (int8_t)v(17);
        k.rn = (uint8_t)v(18);
        if (v(19) != 0 || v(20) != 0) {
            B.c1 = v(19);
            B.c2 = v(20);
        }
        k.fl = (v(7) != 0 ? LSim::SKC : 0) | (v(10) != 0 ? LSim::SKSP : 0) | (v(11) != 0 ? LSim::SKF : 0) |
               (v(14) != 0 ? LSim::SKW : 0) | (v(15) != 0 ? LSim::SKSG : 0);
        k.bc = v(19) == 0 && v(20) == 0 ? 0 : k.st == 3 && k.vx > 0 ? 1 : k.st == 3 && k.vy < 0 ? 2 : 3;
        if (k.fl & LSim::SKF) {
            S t;
            initWorld(t, W);
            for (size_t g = 0; g < W.gates.size(); g++)
                for (auto &u : z.a[23].a)
                    if (std::fabs(W.gates[g].x - u.a[0].n) + std::fabs(W.gates[g].y - u.a[1].n) < .5)
                        t.g[g].h = (float)u.a[2].n;
            for (size_t g = 0; g < W.dsw.size(); g++)
                for (auto &u : z.a[24].a)
                    if (std::fabs(W.dsw[g].r.x - u.a[0].n) + std::fabs(W.dsw[g].r.y - u.a[1].n) < .5)
                        t.dsp |= 1 << g;
            for (size_t g = 0; g < W.dbk.size(); g++)
                if (W.dbk[g].ck) {
                    bool in = false;
                    for (auto &u : z.a[25].a)
                        in |= std::fabs(u.a[0].n - W.dbk[g].r.x) + std::fabs(u.a[1].n - W.dbk[g].r.y) < 1;
                    if (!in)
                        t.dbx |= 1 << g;
                }
            LSim m(W);
            if (auto p = m.skFind(t, v(21), v(22), k.lx, k.ly - 2.f))
                k.pt = p;
            else {
                fprintf(stderr, "第 %d 只追踪怪：起点那条路没找回来\n", i);
                k.fl &= ~LSim::SKF;
            }
        }
        i++;
    }
}
// 世界那边：先于 heldWorld 调（setCP 要知道有几只）
template <class G>
inline void seekWorld(World &W, const G &get) {
    W.dbT.clear();
    if (auto q = get("dbt"))
        for (auto &z : q->a)
            for (size_t i = 0; i < W.dbk.size(); i++)
                if (std::fabs(W.dbk[i].r.x - z.a[0].n) + std::fabs(W.dbk[i].r.y - z.a[1].n) < 1)
                    W.dbT.push_back({(int)i, (int)z.a[2].n});
    W.skN = 0;
    W.skS = false;
    if (S::SK)
        lite::setCP(W);
    auto q = get("sk9");
    if (!q || getenv("SKOFF"))
        return;
    W.skP.clear();
    for (auto &z : q->get("p")->a) {
        std::vector<std::pair<float, float>> v;
        for (auto &u : z.a)
            v.push_back({(float)u.a[0].n, (float)u.a[1].n});
        W.skP.push_back(v);
    }
    W.skN = std::min<int>(8, (int)W.skP.size());
    W.skR = netRandom((int)q->get("seed")->n, 256);
    W.skPre = q->get("pre")->n != 0;
    W.skS = W.skN > 0;
    lite::setCP(W);
    skRow(W.skE, W, *q->get("e"), q->get("ta")->a[0].num());
    skRow(W.skA, W, *q->get("a"), q->get("ta")->a[1].num());
}
// 状态那边：k = 0 进房那一刻，1 窗口起点
template <class G>
inline void seekState(S &s, const World &W, const G &get, int k) {
    if (auto q = k ? get("swa") : nullptr)
        for (auto &z : q->a)
            for (size_t i = 0; i < W.sw.size(); i++)
                if (std::fabs(W.sw[i].first - z.a[0].n) + std::fabs(W.sw[i].second - z.a[1].n) < 1)
                    LSim(W).swOn(s, (int)i);
    gateRows(s, W, get, k);
    if (W.skN) {
        const float t = s.sk9.tr;
        s.sk9 = k ? W.skA : W.skE;
        s.sk9.tr = t;
    }
}
// 连间搜索的起点（上一间早 L 帧出房）自己的那两样，别的和窗口起点一样装（fp.cpp 的 rootN）：关卡时钟早 L 帧；西奥用起点自己带的（theo），没带就用人类那一遍的
template <class G>
inline void rootState(S &s, const World &W, const G &get, const JV &d, int L) {
    if (W.skN)
        s.sk9.ta = W.spx.nt > 0 && L <= W.spx.pad ? W.spx.tc[W.spx.pad - L] : s.sk9.ta - L * 0.0166667f;
    auto z = d.get("theo");
    if (!z)
        z = get("tha");
    if (z && z->a.size() > 14) {
        auto v = [&](int i) {
            return (float)z->a[i].num();
        };
        s.th = true;
        s.hold = v(0) != 0;
        s.tx = v(1);
        s.ty = v(2);
        s.tvx = v(3);
        s.tvy = v(4);
        s.tcT = v(5);
        s.tnog = v(6);
        s.trx = v(7);
        s.try_ = v(8);
        s.tplx = v(9);
        s.tply = v(10);
        s.tllx = v(11);
        s.tlly = v(12);
        s.tlT = v(13);
        s.tgT = v(14);
    }
}
// 对拍用：自己算的每只怪和人类那一遍录的比，第一处不一样打印出来
inline bool skCheck(const S &s, const World &W) {
    if (W.skT.empty())
        return true;
    const int r = s.igt - s.t0 + W.skOff;
    if (r < 0 || r >= (int)W.skT.size())
        return true;
    auto &Q = W.skT[r];
    bool ok = true;
    for (int i = 0; i < W.skN && i < (int)Q.size(); i++) {
        auto &k = s.sk9.k[i];
        auto &q = Q[i];
        if (k.fl & LSim::SKD)
            continue;
        if (std::fabs(k.x + k.rx - q.x - q.rx) + std::fabs(k.y + k.ry - q.y - q.ry) < 2e-2f && k.st == q.st)
            continue;
        ok = false;
        fprintf(stderr,
                "怪 %d 第 %d 帧：模型 %.4f %.4f st%d v%.3f,%.3f 协程%d %.4f 计时 %.4f 看见(%.1f,%.1f) 路%d｜真 %.4f "
                "%.4f st%d\n",
                i, s.igt, k.x + k.rx, k.y + k.ry, k.st, k.vx, k.vy, k.ph, k.wt, k.u, k.lx, k.ly, k.pi, q.x + q.rx,
                q.y + q.ry, q.st);
    }
    return ok;
}
// 合并时比：同一只怪状态不同、位置差多少，折成分
inline double seekDiff(const World &W, const S &s, const S &h) {
    if (!W.skS)
        return 0;
    double d = 0;
    for (int i = 0; i < W.skN; i++) {
        auto &a = s.sk9.k[i], &b = h.sk9.k[i];
        if ((a.fl | b.fl) & LSim::SKD)
            continue;
        const double p = std::fabs(a.x + a.rx - b.x - b.rx) + std::fabs(a.y + a.ry - b.y - b.ry);
        d += a.st != b.st ? .3 + std::min(.3, p * .01) : std::min(.5, p * .02);
    }
    return std::min(1.5, d);
}
