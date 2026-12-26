#include <queue>
#include <random>
// fp：从人类路线某一帧起，在轻量模型上做大束宽搜索，把“早 lead 帧出房”能到的进房状态尽量列全。
// 模型在 lite2.hpp，束搜索在 beam2.hpp。
// 用法：fp 任务.json 输出.jsonl。先让人类按键在模型里走一遍，和真模拟器的出房状态对不上就退出（码 3），不搜。
#include "beam2.hpp"
#include "held.hpp"
#include "snow.hpp"
#include "seek.hpp"
#include <cstdio>
#include <map>
#include <algorithm>
#include <unordered_set>
#include <array>
using namespace lite;
using namespace beam2;
// 从泡泡里开始：字段里读不到是哪一颗，按最近的算
inline void fixBoost(S &s, const World &W) {
    {
        int h = s.duck ? 6 : 11;
        for (size_t i = 0; i < W.exb.size(); i++)
            if (lite::hit(s.x - 4, s.y - h, 8, h, W.exb[i].x, W.exb[i].y, W.exb[i].w, W.exb[i].h))
                s.exb &= ~(1 << i);
    }
    if (s.st != BOOST || W.boost.empty())
        return;
    float bd = 1e9;
    for (size_t i = 0; i < W.boost.size(); i++) {
        float dx = W.boost[i].x - s.x, dy = W.boost[i].y + 2 - (s.y - 5.5f), d = dx * dx + dy * dy;
        if (d < bd) {
            bd = d;
            s.bi = i;
        }
    }
    s.bcu[s.bi] = 0.43f;
}
struct Hum {
    std::vector<Node> n;
    bool ok = false;
    int bad = -1;
    Node raw;
    int fz = 0;
};  // raw：起点原样；fz：起点还剩几帧冻结（n[0] 是冻结走完以后）
// 圆刺的真时刻表：把 ext.py 挑出来的几颗、镜头和触发器读进 W.spx，每颗每帧轮不轮到查按 Scene.OnInterval 先算好
static void spLoad(
    World &W, const JV &q, int sh,
    int bs0) {  // sh：时钟比人类早几帧（前面已经省下几帧时，后面圆刺的节拍跟着提前）；bs0：慢动作表里窗口起点是第几行
    auto &X = W.spx;
    X = World::SPX();
    auto f = [](const JV &v) {
        return (float)v.num();
    };
    auto &S9 = q["s"].a;
    int n = std::min<int>((int)S9.size(), SPW * 64);
    X.on = q.get("cam9") != nullptr;
    if (!n && !X.on)
        return;
    X.ix.assign(W.spin.size(), -1);
    for (int i = 0; i < SPW * 64; i++)
        X.x[i] = X.y[i] = 1e9f;
    X.pad = (int)q["pad"].n;
    auto &ta = q["ta"].a;
    int nt = (int)ta.size(), m = 0;
    X.nt = nt;
    for (auto &z : ta)
        X.tc.push_back(f(z));
    X.nk = W.dts.empty() ? 1 : 16;
    X.al.assign(nt, {});
    X.rel = X.fut = X.al;
    X.m5.assign(nt * X.nk, {});
    X.m25 = X.m5;
    X.K.assign(nt, 0);
    auto dt = [&](int t) {
        int i = t - X.pad - 1 + bs0;
        return i >= 0 && i < (int)W.dts.size() ? W.dts[i] : 0.0166667f;
    };
    for (int t = 0; t < nt; t++)
        X.K[t] = 1.f - (float)std::pow((double)0.01f, (double)dt(t));
    for (int i = 0; i < n; i++) {
        auto &z = S9[i].a;
        float x = f(z[0]), y = f(z[1]), o = f(z[2]);
        int b = -1;
        for (size_t j = 0; j < W.spin.size(); j++)
            if (X.ix[j] < 0 && std::fabs(W.spin[j].first - x) + std::fabs(W.spin[j].second - y) < .01f) {
                b = (int)j;
                break;
            }
        if (b < 0)
            continue;
        int w = m >> 6;
        uint64_t u = 1ull << (m & 63);
        X.ix[b] = m;
        X.id.push_back(i);
        X.of.push_back(o);
        X.x[m] = x;
        X.y[m] = y;
        if (z[3].num() != 0)
            X.v0[w] |= u;
        if (z[4].num() != 0)
            X.c0[w] |= u;
        int r0 = (int)z[5].n + X.pad, r1 = (int)z[6].n + X.pad, f0 = (int)z[7].n + X.pad, g = (int)z[8].n;
        for (int k9 = 0; k9 < X.nk; k9++)
            for (int t = 0; t < nt; t++) {
                int k = X.nk > 1 ? k9 - 4 : 0, i9 = std::max(0, std::min(nt - 1, X.nk > 1 ? t + k : t - sh));
                float v = f(ta[i9]);
                if (X.nk > 1 && k + sh)
                    v -= (k + sh) * 0.0166667f;
                double a = (double)v - (double)o, c = a - (double)dt(t + k);
                if (std::floor(c / (double)0.05f) < std::floor(a / (double)0.05f))
                    X.m5[k9 * nt + t][w] |= u;
                if (std::floor(c / (double)0.25f) < std::floor(a / (double)0.25f))
                    X.m25[k9 * nt + t][w] |= u;
            }
        for (int t = 0; t < nt; t++) {
            if (g < 0 || t - X.pad < g)
                X.al[t][w] |= u;
            if (t >= r0 && t <= r1)
                X.rel[t][w] |= u;
            if (t >= f0 && t <= r1)
                X.fut[t][w] |= u;
        }
        m++;
    }
    X.n = m;
    auto v2 = [&](const char *k, float *p) {
        p[0] = f(q[k].a[0]);
        p[1] = f(q[k].a[1]);
    };
    v2("cam", X.cam);
    v2("cof", X.cof);
    v2("anc", X.anc);
    v2("lrp", X.lrp);
    X.cuy = f(q["cuy"]);
    X.ig = (uint8_t)q["ig"].n;
    X.lk = (int)q["lk"].n;
    if (auto p = q.get("lkp")) {
        X.lke = true;
        for (auto &z : p->a)
            X.lkp.push_back({f(z.a[0]), f(z.a[1])});
        X.mxo = f(q["mxo"]);
        X.myo = f(q["myo"]);
    }
    for (auto &z : q["tr"].a) {
        auto &a = z.a;
        if (X.tr.size() >= 32)
            break;
        if (a[13].num() != 0)
            X.tr0 |= 1u << X.tr.size();
        X.tr.push_back({(int)a[0].n, f(a[1]), f(a[2]), f(a[3]), f(a[4]), f(a[5]), f(a[6]), f(a[7]), f(a[8]),
                        (int)a[9].n, (int)a[10].n, a[11].num() != 0, a[12].num() != 0});
    }
    for (auto &z : q["kb"].a)
        if (X.kb.size() < 8) {
            if (z.a[3].num() != 0)
                X.kb0 |= 1 << X.kb.size();
            X.kb.push_back({f(z.a[0]), f(z.a[1]), f(z.a[2]), 32});
        }
}
// 一个窗口。Jw：窗口自己的字段；没有的去公共字段里找
static int window(const JV &J, const JV &Jw, World W, const Keys &k, FILE *f, int wi) {
    auto get = [&](const char *q) -> const JV * {
        auto p = Jw.get(q);
        return p ? p : J.get(q);
    };
    auto F = [&](const char *q, double d) {
        auto p = get(q);
        return p ? (p->t == JV::BOOL ? (double)p->b : p->n) : d;
    };
    auto SS = [&](const char *q) {
        return get(q)->s;
    };
    DT = 0.0166667f;
    bool core = W.core;
    if (auto q = get("boss")) {
        W.bossT.clear();
        for (auto &z : q->a)
            W.bossT.push_back({(float)z.a[0].n, (float)z.a[1].n, z.a[2].n != 0});
    }
    if (auto q = get("trk")) {
        W.loadTrk(q->s);
    }
    if (auto q = get("bb")) {
        W.bbT.clear();
        for (auto &z : q->a)
            W.bbT.push_back({(float)z.a[0].n, (float)z.a[1].n, z.a[2].n != 0});
    }
    if (auto q = get("bpos")) {
        W.bT.clear();
        W.loadB(q->s);
        if (W.bT.size())
            W.bump = W.bT[0];
    }
    if (auto q = get("dts")) {
        W.dts.clear();
        for (auto &z : q->a)
            W.dts.push_back((float)z.n);
    }
    W.spx = World::SPX();
    if (F("spx", 1) != 0)
        if (auto q = get("sp"))
            spLoad(W, *q, 0, (int)F("bs0", 0));
    if (F("nw", 0))
        W.wtx = W.w0 = W.wind = W.wy0 = 0;  // 地图上写着有风，真的没刮（从存档点起步的那几段）
    const int bso = (int)F("bs0", 0), tro = (int)F("trk0", bso);
    W.bsOff = bso;
    W.trkOff = tro;
    W.bhit.clear();
    if (auto q = get("bh"))
        for (auto &z : q->a)
            W.bhit.push_back({(int)z.a[0].n, (int)z.a[1].n, (float)z.a[2].n});
    W.snT.clear();
    if (auto q = get("snow"))
        for (auto &z : q->a)
            W.snT.push_back({(float)z.a[0].n, (float)z.a[1].n, (int)z.a[2].n});
    W.cam.clear();
    if (auto q = get("cam"))
        for (auto &z : q->a)
            W.cam.push_back({(int)z.a[0].n, (int)z.a[1].n, (int)z.a[2].n});
    W.bmT.clear();
    W.shT.clear();
    W.bmOn = false;
    if (auto q = get("bf")) {
        W.bmOn = F("nobf", 0) == 0;
        for (auto &z : q->get("r")->a) {
            auto &u = z.a[4].a;
            int n = (int)W.shT.size();
            for (size_t i = 0; i + 4 < u.size(); i += 5)
                W.shT.push_back(
                    {(int8_t)u[i].n, (int8_t)u[i + 1].n, u[i + 4].n != 0, (float)u[i + 2].n, (float)u[i + 3].n});
            W.bmT.push_back({(int8_t)z.a[0].n, z.a[1].n != 0, (float)z.a[2].n, (float)z.a[3].n, n, (int)W.shT.size()});
        }
    }  // 首领、慢动作、灰尘球各表：从进房那一刻起，窗口起点在第 bs0 行
    if (get("fba") && !W.fb.empty()) {
        W.fbSet = true;
        for (int z = 0; z < 2; z++) {
            auto q = get(z ? "fba" : "fbe");
            if (!q)
                q = get("fba");
            auto &o = z ? W.fbA : W.fbE;
            o = lite::World::FBS();
            float bd[10];
            for (auto &v : bd)
                v = 1e9f;
            for (auto &b : q->a) {
                float x = (float)b.a[0].n, y = (float)b.a[1].n, pc = (float)b.a[2].n;
                int ix = (int)b.a[3].n, am = (int)b.a[4].n;
                o.M = (float)b.a[6].n;
                int g = -1;
                float best = 1.f;
                for (size_t i = 0; i < W.fb.size() && i < 10; i++)
                    if (W.fb[i].amt == am) {
                        auto w = W.fbPos(W.fb[i], pc);
                        float d = std::fabs(w.first - x) + std::fabs(w.second - y);
                        if (d < best) {
                            best = d;
                            g = (int)i;
                        }
                    }
                if (g < 0)
                    continue;
                if (z)
                    W.fbC[g][ix & 15] = (uint8_t)(&b - &q->a[0]);
                if (b.a[5].n != 0)
                    o.B[g] |= 1 << ix;
                if ((float)ix < bd[g]) {
                    bd[g] = (float)ix;
                    float P = pc - (float)ix / am;
                    while (P < 0)
                        P += 1;
                    o.P[g] = P;
                }
            }
        }
    }
    if (auto q = get("fbt")) {
        std::ifstream f(q->s);
        float v;
        while (f >> v)
            W.fbT.push_back(v);
        W.fbN = (int)get("fba")->a.size();
    }
    int sko = 0;
    if (auto q = get("sk")) {
        W.skT.clear();
        std::ifstream in(q->get("f")->s);
        std::string l;
        while (std::getline(in, l)) {
            std::stringstream g(l);
            std::vector<lite::World::SK> v;
            float x, y, bx, bw, rx, ry;
            int st, on;
            while (g >> x >> y >> st >> on >> bx >> bw >> rx >> ry)
                v.push_back({x, y, st, on != 0, bx, bw, rx, ry});
            W.skT.push_back(v);
        }
        sko = (int)q->get("off")->n;
        W.skOff = sko;
    }
    if (auto q = get("pf")) {
        W.pfN = 0;
        auto one = [&](const JV &z) {
            lite::World::PR r;
            float *p = &r.x;
            for (int k = 0; k < 15; k++)
                p[k] = (float)z.a[k].n;
            r.ph = (int8_t)z.a[15].n;
            return r;
        };
        auto &A = q->get("a")->a, &E = q->get("e")->a;
        for (size_t i = 0; i < A.size() && W.pfN < 8; i++) {
            W.pfA[W.pfN] = one(A[i]);
            W.pfE[W.pfN++] = one(E[i]);
        }
    }
    int tso = 0;
    if (auto q = get("ts")) {
        std::vector<int> ix;
        auto &L = q->get("s")->a;
        for (auto &r : W.tsb) {
            int b = -1;
            for (size_t i = 0; i < L.size(); i++)
                if (std::fabs(L[i].a[0].n - r.x) + std::fabs(L[i].a[1].n - r.y) < 1.1)
                    b = (int)i;
            ix.push_back(b);
        }
        W.tsT.clear();
        std::ifstream in(q->get("f")->s);
        std::string l;
        while (std::getline(in, l)) {
            std::stringstream g(l);
            std::vector<lite::World::TP> v, o;
            float u, w;
            int on, X, Y;
            while (g >> X >> Y >> u >> w >> on)
                v.push_back({X, Y, u, w, on != 0});
            for (size_t i = 0; i < ix.size(); i++)
                o.push_back(ix[i] >= 0 && ix[i] < (int)v.size()
                                ? v[ix[i]]
                                : lite::World::TP{(int)W.tsb[i].x, (int)W.tsb[i].y, 0, 0, true});
            W.tsT.push_back(o);
        }
        tso = (int)q->get("off")->n;
        W.tsOff = tso;
        W.skOff = sko;
    }
    if (auto q = get("swx"))
        for (auto &z : q->a)
            for (size_t i = 0; i < W.sw.size(); i++)
                if (std::fabs(W.sw[i].first - z.a[0].n) + std::fabs(W.sw[i].second - z.a[1].n) < 1)
                    W.swX.push_back({(int)i, (int)z.a[2].n});
    if (get("nodd"))
        W.noDD = true;
    W.cas.clear();
    W.casN = 0;
    W.casB = 16;
    const size_t casW = get("cas") ? std::min<size_t>(12, get("cas")->get("b")->a.size()) : 0;
    if (auto q = get("xs")) {  // 别的实心块：不变的当墙，会变的按帧走
        if (auto o = q->get("of"))
            for (auto &z : o->a)
                for (int d = 0; d < 3; d++)
                    W.att({(float)z.a[0].n, (float)z.a[1].n - d, (float)z.a[2].n, (float)z.a[3].n}, 99);
        for (auto &z : q->get("st")->a)
            W.solids.push_back({(float)z.a[0].n, (float)z.a[1].n, (float)z.a[2].n, (float)z.a[3].n});
        auto &D = q->get("dy")->a;
        if (auto o = q->get("dm"))
            for (auto &z : o->a)
                W.dreams.erase(std::remove_if(W.dreams.begin(), W.dreams.end(),
                                              [&](const auto &r) {
                                                  return r.w == (float)z.a[2].n && r.h == (float)z.a[3].n &&
                                                         std::fabs(r.x - z.a[0].n) + std::fabs(r.y - z.a[1].n) < 2.5;
                                              }),
                               W.dreams.end());
        if (auto o = q->get("ds"))
            for (auto &z : o->a)
                W.dreams.push_back({(float)z.a[0].n, (float)z.a[1].n, (float)z.a[2].n, (float)z.a[3].n});
        if (!D.empty()) {
            size_t b0 = W.tsb.size(), nd = std::min<size_t>(D.size(), 16 - std::min<size_t>(16, b0 + casW));
            std::vector<std::vector<lite::World::TP>> T;
            std::ifstream in(q->get("f")->s);
            std::string l;
            while (std::getline(in, l)) {
                std::stringstream g(l);
                std::vector<lite::World::TP> v;
                float x, y;
                int h, on, X, Y, pr;
                while (g >> X >> Y >> x >> y >> h >> on >> pr) {
                    v.push_back({X, Y, x, y, on != 0, h, pr != 0});
                    W.tsPre |= pr != 0;
                }
                T.push_back(v);
            }
            if (W.tsT.empty()) {
                std::vector<lite::World::TP> z;
                for (auto &r : W.tsb)
                    z.push_back({(int)r.x, (int)r.y, 0, 0, true, (int)r.h});
                W.tsT.assign(T.size(), z);
            }
            for (size_t t = 0; t < W.tsT.size(); t++)
                for (size_t i = 0; i < nd; i++)
                    W.tsT[t].push_back(t < T.size() && i < T[t].size() ? T[t][i]
                                                                       : lite::World::TP{0, 0, 0, 0, false, 8});
            for (size_t i = 0; i < nd; i++) {
                lite::R r{0, 0, (float)D[i].n, 8};
                for (auto &v : T)
                    if (i < v.size() && v[i].on) {
                        r = {(float)v[i].x, (float)v[i].y, r.w, (float)v[i].h};
                        break;
                    }
                W.tsb.push_back(r);
                W.att(r, 80 + (int)(b0 + i));
                if (auto o = q->get("dr")) {
                    int f = (int)o->a[i].n;
                    if (f == 1)
                        W.tsDr |= 1u << (b0 + i);
                    if (f == 2)
                        W.tsYf |= 1u << (b0 + i);
                }
            }
            tso = (int)q->get("off")->n;
            W.tsOff = tso;
        }
    }
    if (casW && W.tsb.size() < 16) {  // 节拍块：排在最后，状态里自己走
        auto q = get("cas");
        W.casB = W.tsb.size();
        W.casM = (int)q->get("m")->n;
        W.casT = (float)q->get("t")->n;
        auto &L = q->get("b")->a;
        for (size_t i = 0; i < casW && W.tsb.size() < 16; i++) {
            auto &z = L[i].a;
            const lite::R r{(float)z[0].n, (float)z[1].n, (float)z[2].n, (float)z[3].n};
            W.att(r, 80 + (int)W.tsb.size());
            W.tsb.push_back(r);
            W.cas.push_back({(int8_t)z[4].n, (int8_t)z[5].n, z[6].n != 0});
        }
        W.casN = (int)W.cas.size();
        for (int e9 = 0; e9 < 2; e9++) {
            auto &z = q->get(e9 ? "e" : "a")->a;
            lite::CasS c;
            c.bt = z[0].num();
            c.bi = (uint8_t)z[1].n;
            c.ci = (uint8_t)z[2].n;
            c.fl = (uint8_t)z[3].n;
            for (int i = 0; i < W.casN; i++) {
                const int v = (int)z[4].a[i].n, b = 1 << i;
                if (v & 1)
                    c.on |= b;
                if (v & 2)
                    c.o1 |= b;
                if (v & 4)
                    c.o2 |= b;
                if (v & 8)
                    c.low |= b;
                if (v & 16)
                    c.lf |= b;
            }
            (e9 ? W.casE : W.casA) = c;
        }
    }
    lite::setCP(W);
    W.evK = 0;
    if (auto q = get("evt")) {
        auto v = [&](size_t i) {
            return i < q->a.size() ? (float)q->a[i].n : 0.f;
        };
        W.evK = (int)v(0);
        W.evA = v(1);
        W.evB = v(2);
        W.evC = v(3);
        W.evD = v(4);
    }  // 碰到这里就算出房：后面是剧情
    int kyR = 1 << 30;
    W.trK = 0;
    if (auto q = get("trg")) {
        W.trK = (int)q->a[0].n;
        W.trX = (float)q->a[1].n;
        W.trY = (float)q->a[2].n;
        W.trR = (int)q->a[3].n;
        W.trS.clear();
        if (q->a.size() > 4)
            for (auto &z : q->a[4].a)
                W.trS.push_back((int)z.n);
        W.bhit.push_back({W.trR, W.trR, 0.f});
        W.trKey = false;
        W.trB = -1;
        if (W.trK == 1 && q->a.size() > 5) {
            auto &z = q->a[5].a;
            W.trKey = true;
            W.trQx = (float)z[0].n;
            W.trQy = (float)z[1].n;
            kyR = (int)z[2].n;
        }  // 钥匙就在这一间：在哪、底稿第几行碰到
        if (W.trK == 3) {
            W.trD = (int)q->a[5].a[0].n;
            const int r = W.trR - 1;
            if (r >= 0 && W.trR < (int)W.tsT.size())
                for (size_t i = 0; i < W.tsK(); i++)
                    if (W.tsT[r][i].on && W.tsT[r][i].x == (int)W.trX && W.tsT[r][i].y == (int)W.trY &&
                        W.tsb[i].w == 32)
                        W.trB = (int)i;
            if (W.trB >= 0 && W.dsw.empty())
                for (auto &v : W.tsT)
                    v[W.trB].on = false;
            else {
                W.trK = 0;
                W.bhit.pop_back();
                fprintf(stderr, "杂物开关没对上是哪一块，照底稿的时间走\n");
            }
        }
    }
    if (auto q = get("smoff"))
        for (auto &z : q->a) {
            float x = (float)z.a[1].n, y = (float)z.a[2].n;
            if (z.a[0].n == 0)
                W.springs.erase(
                    std::remove_if(W.springs.begin(), W.springs.end(),
                                   [&](const auto &k) { return std::fabs(k.x - x) + std::fabs(k.y - y) < 1; }),
                    W.springs.end());
            else
                W.spikes.erase(std::remove_if(W.spikes.begin(), W.spikes.end(),
                                              [&](const auto &k) {
                                                  return std::fabs(k.r.x + (k.dir == 2 ? 3 : 0) - x) +
                                                             std::fabs(k.r.y + (k.dir == 0 ? 3 : 0) - y) <
                                                         1;
                                              }),
                               W.spikes.end());
        }
    if (auto q = get("os")) {
        W.osT.clear();
        std::ifstream in(q->get("f")->s);
        float x, y, cx, cy;
        int st, on, id;
        while (in >> x >> y >> cx >> cy >> st >> on >> id)
            W.osT.push_back({x, y, cx, cy, st, on != 0, id});
        sko = (int)q->get("off")->n;
        W.skOff = sko;
    }
    int wto_ = 0;
    if (auto q = get("wtt")) {
        W.wtT.clear();
        for (auto &z : q->a)
            W.wtT.push_back({(float)z.a[0].n, (float)z.a[1].n});
        wto_ = (int)F("wt0", 0);
        W.wtOff = wto_;
        W.dynW = true;
    }
    int mpo = 0;
    if (auto q = get("mp")) {
        std::vector<int> ix;
        auto &L = q->get("s")->a;
        for (auto &r : W.mps) {
            int b = -1;
            for (size_t i = 0; i < L.size(); i++)
                if (std::fabs(L[i].a[0].n - r.x) + std::fabs(L[i].a[1].n - r.y) < .6)
                    b = (int)i;
            ix.push_back(b);
        }
        auto one = [&](const JV &z) {
            lite::World::MPS m;
            m.x = (int)z.a[0].n;
            m.y = (int)z.a[1].n;
            m.rx = (float)z.a[2].n;
            m.ry = (float)z.a[3].n;
            m.ay = (float)z.a[4].n;
            m.st = (float)z.a[5].n;
            return m;
        };
        for (size_t i = 0; i < ix.size(); i++)
            if (ix[i] >= 0) {
                W.mpE[i] = one(q->get("e")->a[ix[i]]);
                W.mpA[i] = one(q->get("a")->a[ix[i]]);
            }
        W.mpT.clear();
        std::ifstream in(q->get("f")->s);
        std::string l;
        while (std::getline(in, l)) {
            std::stringstream g(l);
            std::vector<std::pair<float, float>> v, o;
            float u, w;
            while (g >> u >> w)
                v.push_back({u, w});
            for (size_t i = 0; i < ix.size(); i++)
                o.push_back(ix[i] >= 0 ? v[ix[i]] : std::make_pair(W.mps[i].x, W.mps[i].y));
            W.mpT.push_back(o);
        }
        mpo = (int)q->get("off")->n;
        W.mpOff = mpo;
    }
    int e = (int)F("e", 0), a = (int)F("a", 0), N = (int)F("n", 0), lead = (int)F("lead", 1);
    bool vert = SS("ax") == "y";
    float sg = F("sg", 1);
    bool exitwin = F("exitwin", 1) != 0;  // 窗口末尾是不是出房
    const JV &hr = *get("rows");          // 人类真实逐计时帧 [x,y,vx,vy]，第 0 个是窗口起点那一刻
    auto dist = [&](S s, int i) {
        auto &r = hr.a[i].a;
        if (s.exit)
            fixExit(s);
        return std::fabs(s.x + s.rx - r[0].n) + std::fabs(s.y + s.ry - r[1].n) +
               0.05 * (std::fabs(s.vx - r[2].n) + std::fabs(s.vy - r[3].n));
    };
    // 人类按键照放，逐计时帧和真的比
    std::vector<int> kc;
    if (auto q = get("kc"))
        for (auto &z : q->a)
            kc.push_back((int)z.n);
    if (auto q = get("pz")) {
        W.pz.assign(N + 3, 0);
        W.pzk.assign(N + 3, "");
        for (auto &z : q->a) {
            int t = (int)z.a[0].n;
            if (t > 0 && t < (int)W.pz.size()) {
                W.pz[t] = z.a.size() > 2 && z.a[2].n != 0 ? 2 : 1;
                size_t c9 = z.a[1].s.find(',');
                W.pzk[t] = c9 == std::string::npos ? "" : z.a[1].s.substr(c9 + 1);
            }
        }
    }
    std::vector<uint8_t> bestX;
    // 检查用（CASCMP=1）：节拍块的钟、每块的样子和真模拟器录下来的逐帧对
    std::vector<std::vector<double>> casT9;
    if (W.casN && getenv("CASCMP")) {
        std::ifstream in(get("cas")->get("f")->s);
        std::string l;
        while (std::getline(in, l)) {
            std::stringstream g(l);
            std::vector<double> v;
            double x;
            while (g >> x)
                v.push_back(x);
            casT9.push_back(v);
        }
    }
    int casE9 = 0;
    auto casC9 = [&](const S &s, int t) {
        const size_t i = (size_t)(t + (int)get("cas")->get("off")->n);
        if (i >= casT9.size() || s.exit)
            return;
        auto &v = casT9[i];
        if (v.size() < 4)
            return;
        const auto &c = s.cs;
        bool bad = std::fabs(c.bt - v[0]) > 1e-6 || c.bi % 8 != (int)v[1] % 8 || c.ci != (int)v[2] ||
                   (c.fl & 3) != ((int)v[3] & 3);
        std::string w;
        for (int q = 0; q < W.casN && 4 + q < (int)v.size(); q++) {
            const int z = (int)v[4 + q],
                      m = (c.on >> q & 1) | (c.o1 >> q & 1) << 1 | (c.o2 >> q & 1) << 2 | (c.low >> q & 1) << 3;
            if (((m ^ z) & (z & 32 ? 7 : 15))) {
                bad = true;
                w += " 块" + std::to_string(q) + " 模型" + std::to_string(m) + " 真" + std::to_string(z & 15);
            }
        }
        if (bad && ++casE9 <= 12)
            fprintf(stderr, "节拍块对不上：第 %d 帧 模型 %.6f %d %d %d 真 %.6f %d %d %d%s\n", t, c.bt, c.bi, c.ci, c.fl,
                    v[0], (int)v[1], (int)v[2], (int)v[3], w.c_str());
        if (t == 0 || s.dead)
            return;
    };
    bool sc9 = getenv("SKCMP") != nullptr;
    int sn9 = 0;
    auto replay = [&](Node q) {
        W.xfz.assign(N + 2, 0);
        Hum h;
        LSim m(W);
        unsigned pm = a ? kmask(k[a - 1]) : 0;
        q.pj = pm & (3 << 4);
        q.s.igt = q.s.t0 = 0;
        m.spInit(q.s);
        if (W.casN) {
            if (casT9.size())
                casC9(q.s, 0);
            q.s.cs = W.casA;
        }
        h.raw = q;
        h.n.push_back(q);
        if (dist(q.s, 0) > .02) {
            h.bad = 0;
            return h;
        }
        for (int i = a; i < (int)k.size() && (int)h.n.size() <= N; i++) {
            In in = toInK(k[i], pm);
            int g0 = q.s.igt;
            m.step(q.s, in);
            if (sc9 && W.skS && q.s.igt != g0 && !skCheck(q.s, W) && ++sn9 > 6)
                sc9 = false;
            if (sc9 && W.osS && q.s.igt != g0 && q.s.freeze == 0 && !osCheck(q.s, W) && ++sn9 > 6)
                sc9 = false;
            q.pj = in.jc;
            pm = kmask(k[i]);
            if (q.s.igt == g0) {
                h.n.back() = q;
                if (h.n.size() == 1)
                    h.fz++;
                continue;
            }
            if (int t9 = q.s.igt; t9 < (int)kc.size() && t9 < N && kc[t9] - 1 > q.s.freeze && kc[t9] <= 20) {
                W.xfz[t9] = kc[t9] - 1;
                if (W.casN)
                    m.casAdv(q.s, (kc[t9] - 1 - q.s.freeze) * DT);
                q.s.freeze = kc[t9] - 1;
            }
            h.n.push_back(q);
            int t = q.s.igt;
            if (casT9.size())
                casC9(q.s, t);
            if (q.s.dead || t < (int)hr.a.size() && dist(q.s, t) > .02) {
                h.bad = t;
                return h;
            }
            if (q.s.exit)
                break;
        }
        h.ok = h.n.back().s.igt == N && (exitwin ? h.n.back().s.exit != 0 : !h.n.back().s.exit);
        if (!h.ok)
            h.bad = h.n.back().s.igt;
        return h;
    };
    Hum H;
    Node n0;
    std::string how;
    std::vector<int> hots = W.core ? std::vector<int>{1, 0} : std::vector<int>{1};
    // 起点状态有三样要靠人类路线对出来：从进房推还是直接装；冷热；横风在窗口起点时涨到多少、比人物先动还是后动
    seekWorld(W, get);
    oshWorld(W, get);
    snowWorld(W, get);
    auto bcMk = [&]() {
        W.bcS = false;
        W.bcC.clear();
        if (!W.bT.empty() && !W.dts.empty() && !W.skS && !W.osS && !W.snS && !W.pfN) {
            std::vector<char> pz((size_t)W.dts.size() + 2, 0);
            if (auto z = get("pzp"))
                for (auto &u : z->a)
                    if (u.a[0].n > 0 && u.a[0].n < pz.size())
                        pz[(size_t)u.a[0].n] = 1;
            if (auto z = get("pz"))
                for (auto &u : z->a)
                    if (u.a[0].n > 0 && u.a[0].n + bso < pz.size())
                        pz[(size_t)u.a[0].n + bso] = 1;
            W.bcC.push_back(0);
            for (size_t q = 0; q < W.dts.size(); q++)
                W.bcC.push_back(pz[q + 1] ? W.bcC.back() : W.bcC.back() + W.dts[q]);
            W.bcS = true;
        }
        lite::setCP(W);
    };  // 底稿每一行末的钟：照模型自己走的办法加，没错开时一位都不差；暂停的那几行不走
    auto bcAt = [&](S &s, int r) {
        if (W.bcS) {
            const int n = (int)W.bcC.size() - 1;
            s.bc9.t = W.bcC[std::max(0, std::min(n, r))];
            s.bc9.p = W.bcC[std::max(0, std::min(n, r - 1))];
        }
    };
    bcMk();
    const int ho = heldWorld(W, get);
    auto bs9 = [&](S &q, int lt, bool w9, const JV &pl) {
        q.rfk = F(w9 ? "rfa" : "rfe", 0) != 0;
        q.bhk = 0;
        for (auto &h : W.bhit)
            if (h.t <= lt)
                q.bhk++;
        if (W.trK == 1 && W.trKey)
            q.kyg = lt >= kyR;
        if (W.trK == 3 && q.st == DUM && lt >= W.trR && lt < W.trR + W.trD) {
            q.lk = 9;
            q.atN = (uint8_t)(lt - W.trR);
        }
        if (W.trK == 3 && !W.tsT.empty()) {
            q.dsm = (uint16_t)std::max(0, W.tsT[std::min<size_t>(lt, W.tsT.size() - 1)][W.trB].y - (int)W.trY);
            q.dso = (float)q.dsm;
            q.dsv = 0;
            q.dsi = q.dsm == 0 || q.dsm == 10 ? -1 : 0;
        }
        if (q.st == ATTRACT) {
            q.atP = 3;
            if (q.bhk)
                q.atN = std::min(200, lt - W.bhit[q.bhk - 1].t);
            if (auto z = pl.get("attractTo"))
                if (z->a.size() == 2) {
                    q.atx = (int16_t)z->a[0].num();
                    q.aty = (int16_t)z->a[1].num();
                }
        }
        if (W.bmOn) {
            auto &z = get("bf")->get(w9 ? "a" : "e")->a;
            q.bax = (float)z[0].n;
            q.bay = (float)z[1].n;
            q.bux = (float)z[2].n;
            q.buy = (float)z[3].n;
            q.bfc = (int8_t)z[8].n;
            q.bfw = (uint8_t)z[9].n;
            for (auto &u : z[10].a) {
                auto &h = q.sh[(int)u.a[0].n & 3];
                h.x = (int16_t)std::lround(u.a[1].n * 512);
                h.y = (int16_t)std::lround(u.a[2].n * 512);
                h.dx = (int16_t)std::lround(u.a[3].n * 32767);
                h.dy = (int16_t)std::lround(u.a[4].n * 32767);
            }
            int p = lt < (int)W.bmT.size() ? W.bmT[lt].ph : 0;
            q.bmL = p > 0 && W.bmT[lt].nr;
            for (int k = p == 1 ? 0 : 1; k < 2; k++) {
                q.bqx = (int16_t)std::lround(z[k ? 4 : 6].n * 512);
                q.bqy = (int16_t)std::lround(z[k ? 5 : 7].n * 512);
                if (!k)
                    LSim(W).bmAim(q, W.bossT[lt]);
            }
        }
        if (auto z = get(w9 ? "dba" : "dbe"))
            for (size_t i = 0; i < W.dbk.size(); i++) {
                bool in = false;
                for (auto &u : z->a)
                    in |= std::fabs(u.a[0].n - W.dbk[i].r.x) + std::fabs(u.a[1].n - W.dbk[i].r.y) < 1;
                if (!in)
                    q.dbx |= 1 << i;
            }
        if (auto z = get(w9 ? "coa" : "coe"))
            for (auto &u : z->a) {
                auto same = [&](const std::pair<float, float> &p) {
                    return std::fabs(p.first - u.a[1].n) + std::fabs(p.second - u.a[2].n) < 1;
                };
                LSim m(W);
                float t = (float)u.a[3].n;
                if (u.a[0].n == 0) {
                    for (size_t i = 0; i < W.refills.size() && i < 16; i++)
                        if (same(W.refills[i]))
                            q.rfT[i] = t;
                } else
                    for (size_t i = 0; i < W.feath.size() && i < 16; i++)
                        if (same(W.feath[i])) {
                            q.fth |= 1 << i;
                            if (int k9 = m.feS(i); k9 >= 0)
                                q.rfT[k9] = t < 1e5f ? t : 0;
                        }
            }
    };
    Node s0[2];
    bool has[2] = {false, false};
    for (int w = 0; w < 2; w++) {
        if (auto q = get(w ? "pa" : "pe")) {
            initWorld(s0[w].s, W);
            if (!w) {
                for (size_t i = 0; i < W.mps.size(); i++)
                    s0[w].s.mp[i] = W.mpE[i];
                s0[w].s.tsi = 0;
                if (W.casN)
                    s0[w].s.cs = W.casE;
                for (int i = 0; i < W.pfN; i++)
                    s0[w].s.pf[i] = W.pfE[i];
                if (W.fbSet) {
                    s0[w].s.fbM = W.fbE.M;
                    for (int i = 0; i < 10; i++) {
                        s0[w].s.fbP[i] = W.fbE.P[i];
                        s0[w].s.fbB[i] = W.fbE.B[i];
                    }
                }
            }
            loadPlayer(s0[w].s, *q);
            fixBoost(s0[w].s, W);
            bs9(s0[w].s, w ? bso : 0, w, *q);
            if (auto z = get(w || a == e ? "tha" : "the")) {
                auto v = [&](int i) {
                    return (float)z->a[i].n;
                };
                S &q9 = s0[w].s;
                q9.th = true;
                q9.hold = v(0) != 0;
                q9.tx = v(1);
                q9.ty = v(2);
                q9.tvx = v(3);
                q9.tvy = v(4);
                q9.tcT = v(5);
                q9.tnog = v(6);
                q9.trx = v(7);
                q9.try_ = v(8);
                q9.tplx = v(9);
                q9.tply = v(10);
                q9.tllx = v(11);
                q9.tlly = v(12);
                q9.tlT = v(13);
                q9.tgT = v(14);
            }  // 西奥水晶
            if (auto z = get(w || a == e ? "wnd" : "wne")) {
                S &q9 = s0[w].s;
                q9.wx = (float)z->a[0].n;
                q9.wy = (float)z->a[1].n;
                q9.wto = (float)z->a[2].n;
                q9.wyt = (float)z->a[3].n;
                W.dynW = true;
            }
            heldState(s0[w].s, W, get, w || a == e);
            seekState(s0[w].s, W, get, w || a == e);
            oshState(s0[w].s, W, w || a == e);
            snowState(s0[w].s, W, w || a == e);
            bcAt(s0[w].s, w ? bso : 0);
            if (w)
                if (auto z = get("lax")) {
                    s0[w].s.laOn = true;
                    s0[w].s.lax = (float)z->n;
                }
            unsigned pm = (w ? a : e) ? kmask(k[(w ? a : e) - 1]) : 0;
            s0[w].pj = pm & (3 << 4);
            has[w] = true;
            continue;
        }
        if (get("pa"))
            continue;
        try {
            s0[w] = seed(W, SS("state"), k, w ? a : e, w ? a : e, false);
            has[w] = true;
        } catch (std::exception &x) {
        }
    }
    int bestB = 0;
    bool bestF = W.fbPre;
    float bestW = W.wtx;
    bool bestL = false;
    int bestHot = (int)F("hot", 1);
    std::vector<std::pair<float, bool>> wd{{W.wtx, false}, {W.wtx, true}};
    if (W.wtx != 0 && !W.dynW)
        for (int q = 1; q <= 90; q++)
            for (int l = 0; l < 2; l++)
                wd.push_back({W.wtx - sgn(W.wtx) * 16.6667f * q, (bool)l});
    int od[3] = {-1, -1, -1};
    if (auto z = get("ord"))
        for (int i = 0; i < 3; i++)
            od[i] = (int)z->a[i].n;
    if (od[0] >= 0)
        std::stable_partition(wd.begin(), wd.end(),
                              [&](const auto &w) { return w.second == !od[0]; });  // 谁先更新已经知道的，先试真的那种
    auto calib = [&]() {
        for (auto &v : W.spOff)
            if (v < 1 << 29)
                v = -1;
        for (int cal = 0; cal < 40; cal++) {
            for (auto &wv0 : wd) {
                if (H.ok)
                    break;
                W.windLate = wv0.second;
                for (int u1 = 0; u1 < (W.fb.empty() ? 1 : 2) && !H.ok; u1++)
                    for (int u2 = 0; u2 < (W.bT.empty() ? 1 : 2) && !H.ok; u2++)
                        for (int fbp = W.fb.empty() ? 0
                                       : od[2] >= 0 ? od[2] ^ u1
                                                    : 1 - u1,
                                 bo = W.bT.empty() ? 0
                                      : od[1] >= 0 ? !od[1] ^ u2
                                                   : 1 - u2,
                                 way = 0;
                             way < 2 && !H.ok; way++) {
                            W.bOff = bo;
                            if (!W.fb.empty())
                                W.fbPre = fbp;
                            if (!has[way])
                                continue;
                            if (W.wtx != 0 && way == 0 && !W.dynW)
                                continue;
                            auto hz = get(way ? "hota" : "hote");
                            for (int hot : W.core &&hz ? std::vector<int>{(int)hz->n} : hots) {
                                W.w0 = wv0.first;
                                Node q = s0[way];
                                q.s.hot = hot;
                                if (!W.dynW && !W.wts.empty() && W.wtx != 0) {
                                    q.s.wx = W.w0;
                                    q.s.wto = W.wtx;
                                }
                                if (way == 0) {
                                    W.mpOff = 0;
                                    W.wtOff = 0;
                                    W.tsOff = 0;
                                    W.skOff = 0;
                                    W.hOff = 0;
                                    W.bsOff = 0;
                                    W.trkOff = 0;
                                    std::vector<uint8_t> pz9;
                                    pz9.swap(W.pz);
                                    if (auto z = get("pzp"))
                                        if (!z->a.empty()) {
                                            W.pz.assign(bso + 3, 0);
                                            for (auto &u : z->a)
                                                if (u.a[0].n > 0 && u.a[0].n < (double)W.pz.size())
                                                    W.pz[(int)u.a[0].n] = u.a[1].n != 0 ? 2 : 1;
                                        }
                                    auto kp = get("kcp"), prx = get("prx");
                                    std::vector<int> preO;
                                    W.xfz.clear();
                                    int n9 = W.spx.n;
                                    W.spx.n = 0;
                                    W.spx.mute = n9 > 0;
                                    const bool os8 = W.osS, sn8 = W.snS;
                                    W.osS = W.snS = false;
                                    {
                                        LSim m(W);
                                        unsigned pm = e ? kmask(k[e - 1]) : 0;
                                        q.pj = pm & (3 << 4);
                                        for (int i = e; i < a; i++) {
                                            int g0 = q.s.igt;
                                            const S b4 = q.s;
                                            m.step(q.s, toInK(k[i], pm));
                                            for (int u = 0;
                                                 u < 4 && q.s.dead && prx && q.s.igt - q.s.t0 < (int)prx->a.size();
                                                 u++) {
                                                auto &r = prx->a[q.s.igt - q.s.t0].a;
                                                S &z = q.s;
                                                if (std::fabs(z.x + z.rx - r[0].n) + std::fabs(z.y + z.ry - r[1].n) > 8)
                                                    break;
                                                bool st9 = z.st == STAR;
                                                float hw = st9 ? 6 : 8,
                                                      hh = st9      ? 6
                                                           : z.duck ? 4
                                                                    : 9,
                                                      ht = st9      ? z.y - 9
                                                           : z.duck ? z.y - 6
                                                                    : z.y - 11,
                                                      hx = st9 ? z.x - 3 : z.x - 4;
                                                int w = W.spinWho(hx, ht, hw, hh, z.igt);
                                                if (w < 0)
                                                    break;
                                                if (W.spOff.empty())
                                                    W.spOff.assign(W.spin.size(), -1);
                                                W.spOff[w] = 1 << 28;
                                                preO.push_back(w);
                                                q.s = b4;
                                                m.step(q.s, toInK(k[i], pm));
                                            }
                                            pm = kmask(k[i]);
                                            if (int t = q.s.igt - q.s.t0;
                                                kp && q.s.igt != g0 && t > 0 && t < (int)kp->a.size() && kp->a[t].n > 0)
                                                q.s.freeze = (int8_t)std::min(120., kp->a[t].n - 1);
                                        }
                                        q.pj = pm & (3 << 4);
                                    }
                                    for (int w : preO)
                                        W.spOff[w] = -1;
                                    W.spx.n = n9;
                                    W.spx.mute = false;
                                    W.pz.swap(pz9);
                                    W.osS = os8;
                                    W.snS = sn8;
                                    if (sn8)
                                        q.s.sn9 = W.snA;
                                    bcAt(q.s, bso);
                                    if (os8) {
                                        const float t9 = s0[1].s.os9.tr;
                                        q.s.os9 = W.osA;
                                        q.s.os9.tr = t9;
                                    }
                                    if (W.gtOn && W.skS) {
                                        gateRows(q.s, W, get, 1);
                                        q.s.sk9 = s0[1].s.sk9;
                                    }
                                    W.mpOff = mpo;
                                    W.wtOff = wto_;
                                    W.tsOff = tso;
                                    W.skOff = sko;
                                    W.hOff = ho;
                                    W.bsOff = bso;
                                    W.trkOff = tro;
                                }
                                Hum h = replay(q);
                                if (h.ok || h.bad > H.bad) {
                                    H = h;
                                    bestX = W.xfz;
                                    n0 = h.n[0];
                                    bestW = W.w0;
                                    bestL = W.windLate;
                                    bestHot = hot;
                                    bestB = W.bOff;
                                    bestF = W.fbPre;
                                    how = std::string(way ? "真状态直接装入" : "从进房处推到窗口") +
                                          (hot ? "" : " 冰") + (W.wtx != 0 ? " 风" + std::to_string((int)W.w0) : "");
                                }
                                if (H.ok)
                                    break;
                            }
                        }
            }
            if (H.ok || H.bad < 1 || H.bad >= (int)hr.a.size())
                break;
            S z = H.n.back().s;
            if (!z.dead || z.igt != H.bad ||
                std::fabs(z.x + z.rx - hr.a[H.bad].a[0].n) + std::fabs(z.y + z.ry - hr.a[H.bad].a[1].n) > 8)
                break;  // 位置对得上、模型却说死了：是哪颗圆刺就在这之前不算它
            bool st9 = z.st == STAR;
            float hw = st9 ? 6 : 8,
                  hh = st9      ? 6
                       : z.duck ? 4
                                : 9,
                  ht = st9      ? z.y - 9
                       : z.duck ? z.y - 6
                                : z.y - 11,
                  hx = st9 ? z.x - 3 : z.x - 4;
            int q = LSim(W).spWho(z, hx, ht, hw, hh, z.igt);
            if (q < 0)
                break;
            if (W.spOff.empty())
                W.spOff.assign(W.spin.size(), -1);
            W.spOff[q] = z.igt + 3;
            if (W.spx.n && W.spx.ix[q] >= 0) {
                W.spx.ix[q] = -1;
                fprintf(stderr, "圆刺时刻表不合：第 %d 帧 (%.0f,%.0f)，这颗退回旧做法\n", z.igt, W.spin[q].first,
                        W.spin[q].second);
            }
            H = Hum();
        }
    };
    calib();
    if (H.ok && W.trK && W.trK != 2 && H.n.back().s.bsT != 0) {
        H.ok = false;
        for (H.bad = 0; H.bad < (int)H.n.size() - 1 && !H.n[H.bad].s.bhk; H.bad++) {
        }
    }  // 位置都对，触发却早了或晚了：也算对不上
    if (!H.ok && W.trK) {
        fprintf(stderr, "走近才开的门：触发对不上（第 %d 帧），照人类的时间开\n", H.bad);
        Hum h1 = H;
        Node n1 = n0;
        auto x1 = bestX;
        const int k1 = W.trK;
        auto sw9 = [&](bool on) {
            if (k1 == 3)
                for (auto &v : W.tsT)
                    v[W.trB].on = on;
        };
        W.trK = 0;
        sw9(true);
        for (auto &q : s0)
            if (k1 == 3) {
                q.s.lk = 0;
                q.s.atN = 0;
                q.s.dsm = 0;
                q.s.dso = q.s.dsv = 0;
                q.s.dsi = -1;
            }
        H = Hum();
        calib();
        if (!H.ok && H.bad <= h1.bad) {
            W.trK = k1;
            sw9(false);
            H = h1;
            n0 = n1;
            bestX = x1;
        }
    }
    if (!H.ok && W.skS) {
        Hum h1 = H;
        Node n1 = n0;
        auto x1 = bestX;
        std::string w1 = how;
        W.skS = false;
        H = Hum();
        calib();
        if (!H.ok && H.bad <= h1.bad) {
            W.skS = true;
            H = h1;
            n0 = n1;
            bestX = x1;
            how = w1;
        } else
            how += " 追踪怪照人类";
        fprintf(stderr, "追踪怪自己算对不上：第 %d 帧（照人类那一遍：%d）\n", h1.bad, H.ok ? N : H.bad);
    }
    if (W.snS) {
        int b9 = -1;
        for (size_t t = 0; t < H.n.size() && b9 < 0; t++)
            if (!snCheck(H.n[t].s, W))
                b9 = (int)t;
        if (!H.ok || b9 >= 0) {
            Hum h1 = H;
            Node n1 = n0;
            auto x1 = bestX;
            std::string w1 = how;
            W.snS = S::SN9 = false;
            lite::setCP(W);
            H = Hum();
            calib();
            if (!H.ok && !h1.ok && H.bad <= h1.bad && b9 < 0) {
                W.snS = S::SN9 = true;
                lite::setCP(W);
                H = h1;
                n0 = n1;
                bestX = x1;
                how = w1;
            } else
                how += " 雪球照人类";
            fprintf(stderr, "雪球自己算对不上：第 %d 帧，雪球第 %d 帧（照人类那一遍：%d）\n", h1.ok ? N : h1.bad, b9,
                    H.ok ? N : H.bad);
        }
    }
    if (!H.ok && W.osS) {
        Hum h1 = H;
        Node n1 = n0;
        auto x1 = bestX;
        std::string w1 = how;
        W.osS = S::OS = false;
        H = Hum();
        calib();
        if (!H.ok && H.bad <= h1.bad) {
            W.osS = S::OS = true;
            H = h1;
            n0 = n1;
            bestX = x1;
            how = w1;
        } else
            how += " 大堂经理照人类";
        fprintf(stderr, "大堂经理自己算对不上：第 %d 帧（照人类那一遍：%d）\n", h1.bad, H.ok ? N : H.bad);
    }
    if (!H.ok && W.pfN && H.n.size())
        for (int it = 0; it < 24 && !H.ok; it++) {
            bool up = false;
            for (int i = 0; i < W.pfN && !up; i++) {
                W.pfOrd ^= 1 << i;
                W.windLate = bestL;
                W.bOff = bestB;
                Hum h = replay(n0);
                if (h.ok || h.bad > H.bad) {
                    H = h;
                    bestX = W.xfz;
                    up = true;
                } else
                    W.pfOrd ^= 1 << i;
            }
            if (!up)
                break;
        }  // 每条河豚在人物之前还是之后更新，靠人类路线对出来
    W.w0 = bestW;
    W.windLate = bestL;
    W.bOff = bestB;
    W.fbPre = bestF;
    W.xfz = bestX;
    if (F("path", 0) == 5) {  // 底稿自己的每一步，动作表里有没有：没有的地方，搜索连底稿都走不出来
        LSim m3(W);
        Opt op3;
        op3.duck = F("duck", 1) != 0;
        op3.nd = F("nodash", 0) != 0;
        std::vector<Act> as;
        int miss = 0, tot = 0;
        auto same = [](const S &a, const S &b) {
            return std::fabs(a.x + a.rx - b.x - b.rx) < 2e-3 && std::fabs(a.y + a.ry - b.y - b.ry) < 2e-3 &&
                   std::fabs(a.vx - b.vx) < .02 && std::fabs(a.vy - b.vy) < .02 && a.st == b.st &&
                   a.dashes == b.dashes && a.exit == b.exit;
        };
        for (size_t t = 0; t + 1 < H.n.size(); t++) {
            const Node &n = H.n[t];
            if (n.s.st == STAR || paused(W, n.s) || n.s.freeze)
                continue;
            tot++;
            Node g9 = n;
            if (windy(W) || n.s.chs)
                preMove(m3, g9.s);
            gen(m3, g9, as, op3);
            if (F("more", 1))
                genMore(m3, g9, as, op3);
            bool ok9 = false;
            for (Act a9 : as) {
                Node q = n;
                apply(m3, q, a9);
                if (q.s.dead && !H.n[t + 1].s.dead)
                    continue;
                if (same(q.s, H.n[t + 1].s)) {
                    ok9 = true;
                    break;
                }
            }
            if (!ok9) {
                miss++;
                if (F("dbg", 0)) {
                    printf("  能走出来的动作：");
                    int c9 = 0;
                    for (int mx = -1; mx <= 1; mx++)
                        for (int my = -1; my <= 1; my++)
                            for (int j9 = 0; j9 < 3; j9++)
                                for (int g9 = 0; g9 < 2; g9++)
                                    for (int x9 = 0; x9 < 3; x9++) {
                                        Node q = n;
                                        apply(m3, q, mk(mx, my, j9, g9, x9 == 1, x9 == 2));
                                        if (same(q.s, H.n[t + 1].s) && c9++ < 8)
                                            printf("(%d,%d,跳%d,抓%d,冲%d) ", mx, my, j9, g9, x9);
                                    }
                    printf("共 %d\n", c9);
                    S z9 = n.s;
                    for (int d9 = -7; d9 <= 7; d9++)
                        printf(" %d:%d", d9, (int)m3.sol(z9, z9.x + d9, z9.y));
                    printf(" 高11 ");
                    for (int d9 = -7; d9 <= 7; d9++)
                        printf(" %d:%d", d9, (int)m3.sol(z9, z9.x + d9, z9.y, 11));
                    printf(" bnd %d %d swAng %d t0 %d igt %d 冻结 %d\n", m3.bnd(z9, -1), m3.bnd(z9, 1), m3.swAng(z9),
                           z9.t0, z9.igt, z9.freeze);
                    Node q = n;
                    m3.step(q.s, dec(mk(0, 0, 2, 0), q.pj));
                    {
                        S u9 = n.s;
                        preMove(m3, u9);
                        printf("  风 dynW%d wind%.1f wtx%.1f sink%d late%d pre后 y%d ry%.3f sb%zu\n", W.dynW, W.wind,
                               W.wtx, W.hasSink, W.windLate, u9.y, u9.ry, W.snk.size());
                    }
                    printf("  走一步后 x%d y%d st%d v%.1f %.1f dd %.2f,%.2f 冻结%d\n", q.s.x, q.s.y, q.s.st, q.s.vx,
                           q.s.vy, q.s.ddx, q.s.ddy, q.s.freeze);
                }
                const S &a9 = n.s, &b9 = H.n[t + 1].s;
                if (F("dbg", 0))
                    printf("  wjc %d %d datk %.3f coph %d dd %.2f,%.2f rx %.3f ry %.3f x %d y %d jb %.3f 前一刻 t%zu\n",
                           m3.wjc(n.s, -1), m3.wjc(n.s, 1), a9.datk, a9.coph, a9.ddx, a9.ddy, a9.rx, a9.ry, a9.x, a9.y,
                           a9.jb, t);
                printf("缺 %zu st%d→%d x%.2f y%.2f v%.1f,%.1f → %.1f,%.1f d%d→%d duck%d→%d og%d gr%.3f varT%.3f hold%d "
                       "dcd%.3f 动作%zu\n",
                       t + 1, a9.st, b9.st, a9.x + a9.rx, a9.y + a9.ry, a9.vx, a9.vy, b9.vx, b9.vy, a9.dashes,
                       b9.dashes, a9.duck, b9.duck, a9.og, a9.grace, a9.varT, a9.hold, a9.dcd, as.size());
            }
        }
        printf("合计 %d 步 缺 %d\n", tot, miss);
        return 0;
    }
    if (F("path", 0) >= 2 && getenv("DBGX"))
        for (size_t t = 0; t < W.xfz.size(); t++)
            if (W.xfz[t])
                printf("@X %zu %d\n", t, W.xfz[t]);  // 模型没算出来、照人类补上的冻结
    if (F("path", 0) >= 2) {
        Node n = F("path", 0) == 3 && H.n.size() ? H.raw : s0[1];
        unsigned pm = a ? kmask(k[a - 1]) : 0;
        n.s.hot = bestHot;
        if (!W.dynW && !W.wts.empty() && W.wtx != 0) {
            n.s.wx = W.w0;
            n.s.wto = W.wtx;
        }
        LSim m2(W);
        m2.spInit(n.s);
        std::vector<std::string> in;
        for (auto &z : get("trace")->a)
            in.push_back(z.s);
        printf("%d %.4f %.4f %.3f %.3f st%d d%d duck%d og%d 出%d死%d coph%d cow%.3f dcd%.3f datk%.3f jb%.3f fmT%.3f,%d "
               "w%.1f,%.1f mv%d wr%.3f,%.1f gr%.3f vT%.3f hd%d wt%d\n",
               0, n.s.x + n.s.rx, n.s.y + n.s.ry, n.s.vx, n.s.vy, n.s.st, n.s.dashes, n.s.duck, n.s.og, n.s.exit,
               n.s.dead, n.s.coph, n.s.cow, n.s.dcd, n.s.datk, n.s.jb, n.s.fmT, n.s.fmx, n.s.wx, n.s.wy, n.s.moveX,
               n.s.wrT, n.s.wr, n.s.grace, n.s.varT, n.s.hold, 0);
        const bool dbg = getenv("DBG") != nullptr;
        auto ex9 = [&](const S &s) {
            if (!dbg)
                return;
            printf("# %d", s.igt);
            for (size_t i = 0; i < W.kev.size(); i++)
                printf(" K%zu(%d,%d %.4f,%.4f ph%d sp%.2f t%.4f q%d,%d d%d,%d can%d)", i, s.k[i].x, s.k[i].y, s.k[i].rx,
                       s.k[i].ry, s.k[i].ph, s.k[i].sp, s.k[i].t, s.k[i].qx, s.k[i].qy, s.k[i].dx, s.k[i].dy,
                       s.k[i].can);
            for (size_t i = 0; i < W.zips.size(); i++)
                printf(" Z%zu(%d,%d %.4f,%.4f ph%d at%.4f t%.4f)", i, s.z[i].x, s.z[i].y, s.z[i].rx, s.z[i].ry,
                       s.z[i].ph, s.z[i].at, s.z[i].t);
            for (size_t i = 0; i < W.sbs.size(); i++)
                printf(" S%zu(%.0f,%.0f lerp%.4f v%.3f t%d ret%.3f)", i, s.sb[i].x, s.sb[i].y, s.sb[i].lerp, s.sb[i].v,
                       s.sb[i].t, s.sb[i].ret);
            for (size_t i = 0; i < W.flb.size(); i++)
                printf(" F%zu(%d,%d %.3f ph%d sp%.1f t%.3f)", i, s.F(i).x, s.F(i).y, s.F(i).ry, s.F(i).ph, s.F(i).sp,
                       s.F(i).t);
            for (size_t i = 0; i < W.clouds.size(); i++)
                printf(" C%zu(dy%d %.3f ph%d sp%.1f off%d)", i, s.cl[i].dy, s.cl[i].rem, s.cl[i].ph, s.cl[i].sp,
                       s.cl[i].off);
            for (size_t i = 0; i < W.mbs.size(); i++)
                printf(" M%zu(%d,%d %.3f,%.3f ph%d sp%.1f t%.3f an%.3f ta%.3f)", i, s.mb[i].x, s.mb[i].y, s.mb[i].rx,
                       s.mb[i].ry, s.mb[i].ph, s.mb[i].sp, s.mb[i].t, s.mb[i].an, s.mb[i].ta);
            for (size_t i = 0; i < W.bbs.size(); i++)
                printf(" B%zu(%d,%d %.3f,%.3f st%d ms%.1f)", i, s.bb[i].x, s.bb[i].y, s.bb[i].rx, s.bb[i].ry,
                       s.bb[i].st, s.bb[i].ms);
            for (size_t i = 0; i < W.crb.size(); i++)
                printf(" c%zu(ph%d n%d t%.3f)", i, s.cb[i].ph, s.cb[i].n, s.cb[i].t);
            for (int i = 0; i < W.pfN; i++)
                printf(" P%d(%.4f,%.4f %.3f,%.3f ph%d h%.2f,%.2f c%.3f ly%.3f)", i, s.pf[i].x, s.pf[i].y, s.pf[i].mx,
                       s.pf[i].my, s.pf[i].ph, s.pf[i].hx, s.pf[i].hy, s.pf[i].cT, s.pf[i].ly);
            for (size_t i = 0; i < W.tsb.size(); i++) {
                World::TP q = W.tsT.empty() ? World::TP{0, 0, 0, 0, false}
                                            : W.tsT[std::min<size_t>(std::max<int>(s.tsi, 0), W.tsT.size() - 1)][i];
                if (q.on && std::abs(q.x - s.x) < 160 && std::abs(q.y - s.y) < 160)
                    printf(" T%zu(%d,%d %.0fx%.0f)", i, q.x, q.y, W.tsb[i].w, q.h >= 0 ? (float)q.h : W.tsb[i].h);
            }
            for (size_t i = 0; i < W.refills.size() && i < 16; i++)
                if (s.rfT[i] > 0)
                    printf(" r%zu(%.0f,%.0f %.3f)", i, W.refills[i].first, W.refills[i].second, s.rfT[i]);
            if (W.bmOn) {
                int r = s.igt - s.t0 + W.bsOff + s.bsP;
                bool in = r >= 0 && r < (int)W.bmT.size();
                printf(" 激光%d,%d %.7f 躲%.5f,%.5f 朝%d,%d", in && s.st != ATTRACT ? W.bmT[r].ph : 0, s.bmL,
                       std::atan2(s.buy, s.bux), s.bax, s.bay, s.bfc, s.bfw);
                if (in)
                    for (int i = W.bmT[r].a; i < W.bmT[r].b; i++) {
                        auto &q = W.shT[i];
                        auto &h = s.sh[q.k];
                        float u = h.dx / 32767.f, v = h.dy / 32767.f;
                        printf(" 弹%d,%d,%.4f,%.4f,%d", q.k, q.st, W.bossT[r].x + h.x / 512.f + u * q.d - v * q.w,
                               W.bossT[r].y + h.y / 512.f + v * q.d + u * q.w, (s.shD >> q.k & 1) + 2 * q.nr);
                    }
            }
            printf(" dd%.3f,%.3f bd%.1f aim%.2f,%.2f lift%.1f,%.1f/%.1f,%.1f/%.3f stam%.1f swOn%d fin%d sg%d,%.1f "
                   "auto%d,%.3f mf%.1f ws%.3f,%d cl%.3f wb%.3f,%d hop%d,%.1f face%d bi%d bop%d dbx%d fth%d rf%.2f,%.2f "
                   "sf%d,%.3f,%.3f\n",
                   s.ddx, s.ddy, s.bdx, s.aimx, s.aimy, s.clx, s.cly, s.llx, s.lly, s.lT, s.stam, s.swOn, s.fin, s.sgP,
                   s.sgx, s.autoJ, s.autoT, s.maxFall, s.wsT, s.wsDir, s.cnm, s.wbT, s.wbDir, s.hopW, s.hopS, s.face,
                   s.bi, s.bop, s.dbx, s.fth, s.rfT[0], s.rfT[1], s.sfN, s.sfT, s.sfL);
        };
        ex9(n.s);
        for (auto &z : expandK(in)) {
            In i = toInK(z, pm);
            m2.step(n.s, i);
            pm = kmask(z);
            auto &s = n.s;
            struct Ex {
                decltype(ex9) &f;
                const S &s;
                ~Ex() { f(s); }
            } ex8{ex9, s};
            printf("%d %.4f %.4f %.3f %.3f st%d d%d duck%d og%d 出%d死%d coph%d cow%.3f dcd%.3f datk%.3f jb%.3f "
                   "fmT%.3f,%d w%.1f,%.1f mv%d wr%.3f,%.1f gr%.3f vT%.3f hd%d wt%d\n",
                   s.igt, s.x + s.rx, s.y + s.ry, s.vx, s.vy, s.st, s.dashes, s.duck, s.og, s.exit, s.dead, s.coph,
                   s.cow, s.dcd, s.datk, s.jb, s.fmT, s.fmx, s.wx, s.wy, s.moveX, s.wrT, s.wr, s.grace, s.varT, s.hold,
                   0);
            if (s.dead || s.exit)
                break;
        }
        return 0;
    }
    // 连间搜索的起点（roots 里一行一个）：和窗口起点装得一样（撞碎的块、出口块、冷却中的水晶、风、手里的东西、门、怪），只是人换成它自己的，早 L 帧进房
    auto rootN = [&](const std::string &l) {
        JV d = jparse(l);
        const JV &p9 = *d.get("player");
        Node q;
        if (F("rootn", 0) != 0)
            q = n0;
        else
            initWorld(q.s, W);
        loadPlayer(q.s, p9);
        if (auto z = get("lax")) {
            q.s.laOn = true;
            q.s.lax = (float)z->n;
        }
        fixBoost(q.s, W);
        bs9(q.s, bso, true, p9);
        if (auto z = get("wnd")) {
            q.s.wx = (float)z->a[0].n;
            q.s.wy = (float)z->a[1].n;
            q.s.wto = (float)z->a[2].n;
            q.s.wyt = (float)z->a[3].n;
        }
        heldState(q.s, W, get, 1);
        seekState(q.s, W, get, 1);
        const int L = (int)d["lead"].n;
        q.s.hot = n0.s.hot;
        q.s.igt = q.s.t0 = -L;
        q.pj = n0.pj;
        rootState(q.s, W, get, d, L);
        oshRoot(q.s, W, L, LSim::pcY(n0.s));
        snowState(q.s, W, 1);
        bcAt(q.s, bso);
        LSim(W).spRoot(q.s);
        return q;
    };
    if (get("traces")) {
        Node n8 = n0;
        if (auto rf = get("roots")) {
            std::ifstream in(rf->s);
            std::string l;
            std::getline(in, l);
            n8 = rootN(l);
        }
        if (heldTraces(W, get, n8, a ? kmask(k[a - 1]) : 0))
            return 0;
    }
    if (int sh = (int)F("spsh", 0); sh && W.spx.n) {
        spLoad(W, *get("sp"), sh, (int)F("bs0", 0));
        LSim(W).spInit(n0.s);
        if (H.n.size())
            H.n[0].s = n0.s;
    }  // 修补用：前面早了 sh 帧，圆刺的节拍按早 sh 帧的时钟算
    if (F("spdump", 0)) {  // 对拍用：每帧的镜头和每颗圆刺的两位，人类那一遍（H）或 trace 给的按键
        auto pr = [&](const S &s) {
            printf("%d %.4f %.4f %.9g %.9g %d ", s.igt, s.x + s.rx, s.y + s.ry, s.cmx, s.cmy,
                   s.dead   ? 1
                   : s.exit ? 2
                            : 0);
            for (int i = 0; i < W.spx.n; i++)
                putchar('0' + (int)(s.sqv[i >> 6] >> (i & 63) & 1) + 2 * (int)(s.sqc[i >> 6] >> (i & 63) & 1));
            printf(" %d %d %d\n", s.x, s.y, s.st);
        };
        printf("n %d bad %d ok %d", W.spx.n, H.bad, (int)H.ok);
        for (int i = 0; i < W.spx.n; i++)
            printf(" %d", W.spx.id[i]);
        printf("\n");
        if (auto q = get("trace")) {
            std::vector<std::string> in;
            for (auto &z : q->a)
                in.push_back(z.s);
            Node n = n0;
            if (H.n.empty())
                return 3;
            LSim m(W);
            unsigned pm = a ? kmask(k[a - 1]) : 0;
            S last = n.s;
            for (auto &z : expandK(in)) {
                m.step(n.s, toInK(z, pm));
                pm = kmask(z);
                if (n.s.igt != last.igt)
                    pr(last);
                last = n.s;
                if (n.s.dead || n.s.exit)
                    break;
            }
            pr(last);
        } else
            for (auto &z : H.n)
                pr(z.s);
        return 0;
    }
    if (casT9.size())
        fprintf(stderr, "节拍块逐帧对：%d 帧，对不上 %d，表 %zu 行\n", (int)H.n.size(), casE9, casT9.size());
    int minp = (int)F("minp", 1 << 30), good = 0;
    std::string part;
    if (!H.ok && H.bad - 1 >= minp) {
        good = H.bad - 1;
        H.n.resize(good + 1);
        part = "只前 " + std::to_string(good) + " 帧对得上";
        n0 = H.n[0];
    }
    if (!H.ok && !good) {
        auto &s = H.n.back().s;
        int b = std::min<int>(H.bad, (int)hr.a.size() - 1);
        auto r9 = [&](int i) {
            return b >= 0 && i < (int)hr.a[b].a.size() ? hr.a[b].a[i].n : 0.;
        }; /* 剧情里的帧只有短短一行，直接取会越界、整个进程崩掉，后面的窗口全丢 */
        fprintf(stderr, "模型不合：第 %d/%d 帧 模型 %.3f %.3f %.2f %.2f st%d 出%d死%d 真 %.3f %.3f %.2f %.2f\n", H.bad,
                N, s.x + s.rx, s.y + s.ry, s.vx, s.vy, s.st, s.exit, s.dead, r9(0), r9(1), r9(2), r9(3));
        return 3;
    }
    {
        float f9 = 0;
        for (const Node &n : H.n)
            f9 = std::max({f9, std::fabs(n.s.vx), n.s.wrT > 0 ? std::fabs(n.s.wr) : 0.f});
        if (f9 > F("fastx", 5000)) {
            fprintf(stderr, "底稿横速太快：%.0f，跳过\n", f9);
            return 9;
        }
    }  // 撞墙存下的横速也算。模型一像素一像素挪，横速上万的窗口要上千秒
    if (int q9 = H.n.back().s.exit; q9 && q9 < 5 && exitwin && H.ok) {
        vert = q9 >= 3;
        sg = q9 == 1 || q9 == 4 ? 1.f : -1.f;
    }  // 往哪边出房以底稿在模型里真正出去的方向为准：ax、sg 是按换房前后坐标差猜的，飞快冲出去的房间会猜反，早出房的就一条都收不到
    if (auto q = get("kill")) {
        int k9 = 0;
        if (W.spx.n)
            for (auto &z : q->a)
                for (int t = std::max(1, (int)z.n - 2); t <= (int)z.n + 2 && t < (int)H.n.size(); t++) {
                    const S &s = H.n[t].s;
                    const S &o = H.n[t - 1].s;
                    bool st9 = s.st == STAR;
                    float hw = st9 ? 6 : 8,
                          hh = st9      ? 6
                               : s.duck ? 4
                                        : 9,
                          ht = st9      ? s.y - 9
                               : s.duck ? s.y - 6
                                        : s.y - 11,
                          hx = st9 ? s.x - 3 : s.x - 4;
                    for (size_t i = 0; i < W.spin.size(); i++)
                        if (W.spx.ix[i] >= 0 && !LSim(W).spOn(o, (int)i, 0) &&
                            World::spinHit(W.spin[i].first, W.spin[i].second, hx, ht, hw, hh)) {
                            W.spx.ix[i] = -1;
                            k9++;
                            fprintf(stderr, "圆刺 %zu (%.0f,%.0f) 搜索时算它有效\n", i, W.spin[i].first,
                                    W.spin[i].second);
                        }
                }
        for (auto &z : q->a)
            for (size_t i = 0; i < W.spOff.size(); i++)
                if (W.spOff[i] > 0 && std::abs(W.spOff[i] - 3 - (int)z.n) <= 3) {
                    W.spOff[i] = -1;
                    k9++;
                    fprintf(stderr, "圆刺 %zu (%.0f,%.0f) 搜索时算它有效\n", i, W.spin[i].first, W.spin[i].second);
                }
        if (!k9)
            fprintf(stderr, "没有找到要避开的圆刺\n");
    }  // 修补用：人类路线穿过去的那颗圆刺，换了相位以后是有效的
    // 管道：每个计时帧以人类“再过 lead 帧”的状态为中心，离得越近越靠前；格子留多样性
    auto VX = [](const S &s) {
        return s.st == DASH && s.coph < 3                       ? s.bdx
               : s.st == PICKUP                                 ? s.osx
               : s.wrT > 0 && std::fabs(s.wr) > std::fabs(s.vx) ? s.wr
                                                                : s.vx;
    };
    auto VY = [](const S &s) {
        return s.st == DASH && s.coph < 3 ? 0.f : s.st == PICKUP ? std::min(s.osy, 0.f) : s.vy;
    }; /* 抓东西那几帧速度是 0，真正的速度存着、抓完才还回来：按存着的算 */
    auto Lt = [&](const S &s) {
        return vert ? s.x + s.rx : s.y + s.ry;
    };
    float B0 = F("B", 14), Bk = F("Bk", 2.5), wv = F("wv", .3), cx = F("cx", .5), cy = F("cy", .5), cvy = F("cvy", 7.5),
          cvx = F("cvx", 5);
    struct HP {
        float x, y, vx, vy, sx, sy, bx, by;
        int d, st;
    };
    std::vector<HP> hp;
    for (auto &q : H.n) {
        HP h;
        h.x = q.s.x + q.s.rx;
        h.y = q.s.y + q.s.ry;
        h.vx = VX(q.s);
        h.vy = VY(q.s);
        h.sx = std::max(1.5f, std::fabs(h.vx) / 60);
        h.sy = std::max(1.5f, std::fabs(h.vy) / 60);
        h.d = q.s.dashes;
        h.st = q.s.st;
        hp.push_back(h);
    }
    for (int i = 0; i < (int)hp.size(); i++) {
        float mx = 0, my = 0;
        for (int q = std::max(0, i - 2); q <= std::min<int>(hp.size() - 1, i + 1); q++)
            mx = std::max(mx, hp[q].sx), my = std::max(my, hp[q].sy);
        hp[i].bx = B0 + Bk * mx;
        hp[i].by = B0 + Bk * my;
    }
    auto at = [=](const S &s) {
        return (size_t)std::min<int>(std::max(0, s.igt + lead + s.hl), (int)hp.size() - 1);
    };
    const bool trk = F("trk", 0) != 0;
    const int TL = std::min(100, (int)F("trkl", 60)), TB = std::min(100, (int)F("trkb", 20));
    const float TK = F("trkk", 4), TQ = F("trkq", .25), TC = F("trkc", 80);
    // 节拍块的钟和人类那一刻差几帧（多冲一次就多走 3 帧）：分格子用；合并时差得多的往后排，lc9 之后人不再走近节拍块，就不管了
    const int cy9 = W.casN ? 80 * W.casM : 0;
    auto ck9 = [](const S &s) {
        return s.cs.ci * 80 + s.cs.bi % 8 * 10 + (int)std::lround(s.cs.bt * 60.f);
    };
    std::vector<int> hc9;
    int lc9 = -1;
    if (cy9)
        for (size_t t = 0; t < H.n.size(); t++) {
            const S &s = H.n[t].s;
            hc9.push_back(ck9(s));
            for (int i = 0; i < W.casN; i++) {
                const lite::R &r = W.tsb[W.casB + i];
                if (lite::hit(s.x - 16, s.y - 23, 32, 35, r.x, r.y, r.w, r.h + 2))
                    lc9 = (int)t;
            }
        }
    auto cd9 = [=](const S &s, int j) {
        int d = (ck9(s) - hc9[std::min<size_t>(std::max(0, j), hc9.size() - 1)]) % cy9;
        if (d < 0)
            d += cy9;
        return d > cy9 / 2 ? d - cy9 : d;
    };
    // 房间里的东西和人类那一刻比：该碰的开关、该撞碎的块、该换的冷热还没做的有几样（没做就不算合并）；其余差别折成分
    auto wmiss = [&](const S &s, const S &h) {
        return (W.core && s.hot != h.hot ? 1 : 0) + __builtin_popcount((unsigned)(h.swOn & ~s.swOn)) +
               __builtin_popcount((unsigned)(h.dbx & ~s.dbx)) + __builtin_popcount((unsigned)(h.dsp & ~s.dsp)) +
               heldMiss(s, h);
    };
    LSim m0(W);
    const float wk9 = F("wkm", F("wks", 0)) * (F("wk", F("strat", 0) > 0 && F("trk", 0) == 0 ? 1 : 0) > 0 ? 1 : 0);
    std::function<float(const S &, const S &)> wt9;
    // 机关的倒计时：位置、走到哪一步都一样，还差几帧才动（才好）也要比，不然人类晚几帧的那一刻看着一模一样，照抄后文却踩空。只比人类后面还会靠近的（ln：最后一次离它 12 像素以内是第几行）
    auto ln = [&](size_t n, auto box) {
        std::vector<int> o(n, -1);
        for (int t = 0; t < (int)H.n.size(); t++)
            for (size_t i = 0; i < n; i++) {
                const S &q = H.n[t].s;
                const R r = box(q, i);
                if (hit(q.x - 16, q.y - 23, 32, 35, r.x, r.y, r.w, r.h))
                    o[i] = t;
            }
        return o;
    };
    auto sz = [](size_t a, size_t b) {
        return std::min(a, b);
    };
    auto at9 = [](auto &b, const R &r) {
        return R{(float)b.x, (float)b.y, r.w, r.h};
    };
    const auto lK = ln(sz(W.kev.size(), 4), [&](const S &q, size_t i) { return at9(q.k[i], W.kev[i].r); }),
               lF = ln(sz(W.flb.size(), 20), [&](const S &q, size_t i) { return at9(q.F(i), W.flb[i].r); }),
               lM = ln(sz(W.mbs.size(), 5), [&](const S &q, size_t i) { return at9(q.mb[i], W.mbs[i].r); }),
               lZ = ln(sz(W.zips.size(), 7), [&](const S &q, size_t i) { return at9(q.z[i], W.zips[i].r); }),
               lC = ln(sz(W.crb.size(), 8), [&](const S &, size_t i) { return W.crb[i].r; }),
               lB = ln(sz(W.bbs.size(), 6), [&](const S &, size_t i) { return W.bbs[i].r; }),
               lL = ln(sz(W.clouds.size(), 10),
                       [&](const S &q, size_t i) {
                           return R{W.clouds[i].x, W.clouds[i].y + q.cl[i].dy, W.clouds[i].w, 5};
                       }),
               lS = ln(sz(W.sbs.size(), 9), [&](const S &q, size_t i) { return at9(q.sb[i], W.sbs[i].r); }),
               lO = ln(sz(W.boost.size(), 10),
                       [&](const S &, size_t i) { return R{W.boost[i].x - 10, W.boost[i].y - 10, 20, 20}; }),
               lR = ln(sz(W.refills.size(), 16),
                       [&](const S &, size_t i) { return R{W.refills[i].first - 8, W.refills[i].second - 8, 16, 16}; });
    static const bool CK9 = !getenv("CK0");
    auto clk = [&](const S &s, const S &h) {
        double d = 0;
        if (!CK9)
            return d;
        const int t = h.igt;
        auto fz = [](float v) {
            return v > 0 ? (int)(v * 60 + .5) : 0;
        };
        auto f = [&](float a, float b) {
            return std::min(4, std::abs(fz(a) - fz(b))) * .3;
        };
        auto g = [](float a, float b, float per, double w) {
            return std::min(4.f, std::fabs(a - b) / per) * w;
        };  // f：差几帧，每帧 0.3，最多算 4 帧；g：速度、进度折成帧
        for (size_t i = 0; i < lK.size(); i++)
            if (auto &a = s.k[i], &b = h.k[i]; lK[i] > t && a.ph && a.ph == b.ph)
                d += (a.dx != b.dx || a.dy != b.dy ? 1.5 : 0) +
                     (a.ph == 2 || a.ph == 4 ? g(a.sp, b.sp, 8.3f, .15) : f(a.t, b.t));  // Kevin 块
        for (size_t i = 0; i < lF.size(); i++)
            if (auto &a = s.F(i), &b = h.F(i); lF[i] > t && a.ph && a.ph == b.ph)
                d += a.ph == 2   ? f(a.sp, b.sp)
                     : a.ph == 3 ? g(a.sp, b.sp, 8.3f, .15)
                                 : f(a.t, b.t);  // 会掉的块：晃的时候 t，晃完等人走开 sp
        for (size_t i = 0; i < lM.size(); i++)
            if (auto &a = s.mb[i], &b = h.mb[i]; lM[i] > t && a.ph && a.ph == b.ph)
                d += a.ph == 2 ? g(a.sp, b.sp, 5.f, .15) : f(a.t, b.t);  // 箭头块
        for (size_t i = 0; i < lZ.size(); i++)
            if (auto &a = s.z[i], &b = h.z[i]; lZ[i] > t && a.ph && a.ph == b.ph)
                d += a.ph == 2   ? g(a.at, b.at, 2 * DT, .3)
                     : a.ph == 4 ? g(a.at, b.at, .5f * DT, .3)
                                 : f(a.t, b.t);  // 拉链块
        for (size_t i = 0; i < lC.size(); i++)
            if (auto &a = s.cb[i], &b = h.cb[i]; lC[i] > t && (a.ph || b.ph))
                d += a.ph != b.ph ? .7
                                  : f(a.t + .2f * std::max(0, a.n % 10 - 1) * (a.ph == 1),
                                      b.t + .2f * std::max(0, b.n % 10 - 1) * (b.ph == 1));  // 碎块
        for (size_t i = 0; i < lB.size(); i++)
            if (auto &a = s.bb[i], &b = h.bb[i]; lB[i] > t && a.st && a.st == b.st)
                d += a.st == 4 ? f(a.rt, b.rt) : a.st == 3 ? f(a.be, b.be) : g(a.ms, b.ms, 10.f, .15);  // 弹跳块
        for (size_t i = 0; i < lL.size(); i++)
            if (auto &a = s.cl[i], &b = h.cl[i]; lL[i] > t && a.ph && a.ph == b.ph)
                d += a.resp > 0 || b.resp > 0
                         ? f(a.resp, b.resp)
                         : std::min(1.2, std::abs(a.dy - b.dy) * .2 + g(a.sp, b.sp, 20.f, .15));  // 云
        for (size_t i = 0; i < lS.size(); i++)
            if (auto &a = s.sb[i], &b = h.sb[i]; lS[i] > t && a.t == 1 && b.t == 1)
                d += f(a.ret, b.ret);  // 换位块
        for (size_t i = 0; i < lO.size(); i++)
            if (lO[i] > t)
                d += std::min(1.2, f(s.brs[i], h.brs[i]) + f(s.bcu[i], h.bcu[i]));  // 泡泡
        for (size_t i = 0; i < lR.size(); i++)
            if (lR[i] > t && s.rfT[i] > 0 && h.rfT[i] > 0)
                d += f(s.rfT[i], h.rfT[i]);  // 水晶
        if (W.hasSG && s.sgP && s.sgP == h.sgP)
            d += f(s.sgT, h.sgT);
        return d;
    };  // 触碰开关的门
    auto wdiff = [&](const S &s, const S &h) -> double {
        if (wmiss(s, h) || s.bhk != h.bhk)
            return 99.;
        double d = heldDiff(W, s, h) + seekDiff(W, s, h) + oshDiff(W, s, h) + snowDiff(W, s, h) + clk(s, h) +
                   (wk9 > 0 ? wk9 * wt9(s, h) : 0.);
        if (W.trK && s.bhk && s.tsi < h.tsi)
            d += std::min(3., .5 * (h.tsi - s.tsi));
        for (size_t i = 0; i < W.kev.size() && i < 4; i++)
            d += s.k[i].ph != h.k[i].ph
                     ? 1.5
                     : std::min(3., (std::abs(s.k[i].x - h.k[i].x) + std::abs(s.k[i].y - h.k[i].y)) * .25);
        for (size_t i = 0; i < W.zips.size() && i < 7; i++)
            d += (s.z[i].ph != h.z[i].ph) * .5;
        for (size_t i = 0; i < W.sbs.size(); i++)
            d +=
                std::min(2., std::fabs(s.sb[i].lerp - h.sb[i].lerp) * 20 + (s.sb[i].t != h.sb[i].t) * .5) / (i ? 2 : 1);
        for (int i = 0; i < 16; i++)
            d += s.rfT[i] > 0 && h.rfT[i] <= 0 ? .7 : 0;
        d += .7 * __builtin_popcount((unsigned)(s.fth & ~h.fth));
        for (size_t i = 0; i < W.snk.size(); i++)
            d += std::min(2., std::abs(s.spy[i] - h.spy[i]) * .3);
        for (size_t i = 0; i < W.mps.size(); i++)
            d += std::min(1., std::fabs(s.mp[i].ay - h.mp[i].ay) * .3 +
                                  std::fabs(std::max(0.f, s.mp[i].st) - std::max(0.f, h.mp[i].st)) * 2);
        for (size_t i = 0; i < W.flb.size(); i++)
            d += s.F(i).ph != h.F(i).ph
                     ? .7
                     : std::min(1.5, std::abs(s.F(i).y - h.F(i).y) * .2 +
                                         std::fabs(std::max(0.f, s.F(i).t) - std::max(0.f, h.F(i).t)) * 3);
        if (s.exb != h.exb)
            d += .3;
        if (s.skb != h.skb)
            d += .5;
        if (s.snb != h.snb)
            d += .5;
        for (int i = 0; i < W.pfN; i++) {
            auto &a = s.pf[i], &b = h.pf[i];
            d += a.ph != b.ph ? .7 : std::min(1., (std::fabs(a.y - b.y) + std::fabs(a.x - b.x)) * .15);
        }
        for (size_t i = 0; i < W.mbs.size(); i++)
            d += s.mb[i].ph != h.mb[i].ph
                     ? .7
                     : std::min(1.5, (std::abs(s.mb[i].x - h.mb[i].x) + std::abs(s.mb[i].y - h.mb[i].y)) * .2);
        for (size_t i = 0; i < W.bbs.size(); i++)
            d += s.bb[i].st != h.bb[i].st
                     ? .5
                     : std::min(1., (std::abs(s.bb[i].x - h.bb[i].x) + std::abs(s.bb[i].y - h.bb[i].y)) * .15);
        for (size_t i = 0; i < W.clouds.size() && i < 4; i++)
            d += (s.cl[i].ph != h.cl[i].ph) * .5;
        d += (s.sgP != h.sgP) * .5;
        if (cy9 && h.igt < lc9)
            d += std::min(1., .1 * std::abs(cd9(s, h.igt)));
        return d;
    };
    // 人类手里没东西、过一会儿要去抓（扔出去再接住，或者去抓水母）：那段时间东西在哪要紧。nd9：等着抓的是谁（-1 西奥，0、1 第几只水母，-2 没有）；od9：自己这边离人类那边差几像素
    std::vector<int8_t> nd9(H.n.size(), -2);
    bool any9 = false;
    for (size_t t = 1; t < H.n.size(); t++) {
        const S &q = H.n[t].s;
        if (q.st != PICKUP || H.n[t - 1].s.st == PICKUP)
            continue;
        int w9 = q.th ? -1 : q.gh;
        if (w9 < -1 || w9 > 1)
            continue;
        for (int u = (int)t - 1; u >= 0 && u >= (int)t - 90 && !H.n[u].s.hold; u--)
            nd9[u] = w9, any9 = true;
    }
    if (F("nd", 1) == 0)
        any9 = false;
    auto od9 = [&, any9](const S &s, size_t j, float &dx, float &dy) {
        dx = dy = 0;
        if (!any9 || j >= nd9.size() || nd9[j] == -2 || s.hold)
            return false;
        const S &h = H.n[j].s;
        if (nd9[j] == -1) {
            dx = s.tx + s.trx - h.tx - h.trx;
            dy = s.ty + s.try_ - h.ty - h.try_;
        } else {
            auto &a = s.gl[nd9[j]], &b = h.gl[nd9[j]];
            if (a.ph != b.ph) {
                dx = 99;
                return true;
            }
            dx = a.x + a.rx - b.x - b.rx;
            dy = a.y + a.ry - b.y - b.ry;
        }
        return true;
    };
    auto pen9 = [&](const S &s, size_t j) {
        float a, b;
        return od9(s, j, a, b) ? std::min(4.f, std::max(0.f, std::fabs(a) + std::fabs(b) - 2) / 6) : 0.f;
    };
    auto buk9 = [&](const S &s, size_t j) -> uint64_t {
        float a, b;
        if (!od9(s, j, a, b))
            return 0;
        auto q = [](float v) {
            return (uint64_t)(std::min(2, std::max(-2, (int)std::floor((v + 4) / 8))) + 3);
        };
        return q(a) | q(b) << 3;
    };
    auto UX = [](const S &s) {
        return s.st == PICKUP ? s.osx : s.vx;
    };
    auto UY = [](const S &s) {
        return s.st == PICKUP ? std::min(s.osy, 0.f) : s.vy;
    };
    // 会动的机关比人类那一刻晚了几帧（wk>0 才用）：人到了、机关还没到，照抄后文是过不去的。算进分数、格子和合并的差别
    bool wkR = W.hasSG || !W.kev.empty() || !W.mbs.empty() || !W.zips.empty() || !W.flb.empty() || !W.sbs.empty() ||
               !W.bbs.empty() || !W.gates.empty();
    const float wk = wkR ? F("wk", F("strat", 0) > 0 && F("trk", 0) == 0 ? 1 : 0) : 0, wka = F("wka", 4),
                wks = F("wks", 0);
    auto wt1 = [&](const S &s, const S &h) -> float {
        float d = 0;
        auto T6 = [](float a, float b) {
            return std::fabs(std::max(0.f, a) - std::max(0.f, b)) * 60;
        };
        auto add = [&](float v) {
            d += std::min(4.f, v);
        };
        for (size_t i = 0; i < W.kev.size() && i < 4; i++) {
            auto &a = s.k[i], &b = h.k[i];
            if (a.ph != b.ph)
                add(2 + .2f * (std::abs(a.x - b.x) + std::abs(a.y - b.y)));
            else if (a.ph)
                add(T6(a.t, b.t) + std::fabs(a.sp - b.sp) * .12f + (std::abs(a.x - b.x) + std::abs(a.y - b.y)) * .4f);
            else
                add((std::abs(a.x - b.x) + std::abs(a.y - b.y)) * .4f);
        }
        for (size_t i = 0; i < W.mbs.size() && i < 5; i++) {
            auto &a = s.mb[i], &b = h.mb[i];
            if (a.ph != b.ph)
                add(2);
            else if (a.ph)
                add(T6(a.t, b.t) + (std::abs(a.x - b.x) + std::abs(a.y - b.y)) * .9f);
        }
        for (size_t i = 0; i < W.zips.size() && i < 7; i++) {
            auto &a = s.z[i], &b = h.z[i];
            if (a.ph != b.ph)
                add(2);
            else if (a.ph)
                add(T6(a.t, b.t) + (std::abs(a.x - b.x) + std::abs(a.y - b.y)) * .25f);
        }
        for (size_t i = 0; i < W.flb.size() && i < 20; i++) {
            auto &a = s.F(i), &b = h.F(i);
            if (a.ph != b.ph)
                add(1.5f);
            else if (a.ph)
                add(T6(a.t, b.t) + std::abs(a.y - b.y) * .4f);
        }
        for (size_t i = 0; i < W.sbs.size() && i < 9; i++) {
            auto &a = s.sb[i], &b = h.sb[i];
            add(std::fabs(a.lerp - b.lerp) * 12 + (a.t != b.t) * 1.f);
        }
        for (size_t i = 0; i < W.bbs.size() && i < 6; i++) {
            auto &a = s.bb[i], &b = h.bb[i];
            if (a.st != b.st)
                add(1);
            else
                add((std::abs(a.x - b.x) + std::abs(a.y - b.y)) * .3f);
        }
        if (W.skS)
            for (int i = 0; i < W.skN; i++) {
                auto &a = s.sk9.k[i], &b = h.sk9.k[i];
                if ((a.fl | b.fl) & LSim::SKD)
                    continue;
                const float q = std::fabs(a.x + a.rx - b.x - b.rx) + std::fabs(a.y + a.ry - b.y - b.ry);
                add(a.st != b.st ? 1.5f + q * .05f : q * .15f);
            }
        for (size_t i = 0; i < W.gates.size() && i < 10; i++) {
            if (W.gates[i].type == 1)
                continue;
            auto &a = s.g[i], &b = h.g[i];
            if (a.open != b.open || a.ph != b.ph)
                add(2);
            else
                add(T6(a.t, b.t) + std::fabs(a.h - b.h) * .25f);
        }
        return d;
    };
    // 碰齐开关以后门走了几帧（切换门；神庙里等开关的门）：比底稿晚几帧，早的不算
    auto gck = [](const S &s) -> float {
        const float T = std::max(0.f, s.sgT) * 60;
        return s.sgP == 0   ? 0.f
               : s.sgP == 1 ? 7 - T
               : s.sgP == 2 ? 7 + s.sgR * 30
               : s.sgP == 3 ? 44 - T
               : s.sgP == 4 ? 165 - T
                            : 166.f;
    };
    auto tck = [&](const S &s) -> float {
        float m = 0;
        for (size_t i = 0; i < W.gates.size() && i < 10; i++)
            if (W.gates[i].type == 1) {
                auto &g = s.g[i];
                const float T = std::max(0.f, g.t) * 60;
                m += g.open ? 43 : g.ph == 2 ? 43 - T : g.ph == 1 ? 31 - T : 0;
            }
        return m;
    };
    bool tg9 = false;
    for (size_t i = 0; i < W.gates.size() && i < 10; i++)
        tg9 |= W.gates[i].type == 1;
    std::vector<float> gcH;
    if (wk > 0 && (W.hasSG || tg9))
        for (auto &z : H.n)
            gcH.push_back((W.hasSG ? gck(z.s) : 0.f) + (tg9 ? tck(z.s) : 0.f));
    auto glate = [&](const S &s) -> float {
        return gcH[std::min<size_t>(std::max(0, s.igt + lead), gcH.size() - 1)] - (W.hasSG ? gck(s) : 0.f) -
               (tg9 ? tck(s) : 0.f);
    };
    wt9 = [&, gck, tck](const S &s, const S &h) -> float {
        return wt1(s, h) + (W.hasSG ? std::min(4.f, std::fabs(gck(s) - gck(h))) : 0.f) +
               (tg9 ? std::min(4.f, std::fabs(tck(s) - tck(h))) : 0.f);
    };
    auto wtim = [&](const S &s) -> float {
        float m = 9;
        for (int L = 0; L < 3; L++)
            m = std::min(m,
                         wt1(s, H.n[std::min<int>(std::max(0, s.igt + lead + L), (int)H.n.size() - 1)].s) + L * .01f);
        if (!gcH.empty()) {
            const float g = glate(s);
            if (g > .5f)
                m += std::min(4.f, g);
        }
        return m;
    };
    auto wqv = [&](const S &s, float w) -> uint64_t {
        uint64_t q = 1 + std::min(4, (int)(w + .5f));
        if (!gcH.empty()) {
            const float g = glate(s);
            if (g < -.5f)
                q += 8 * std::min(3, (int)(.5f - g));
        }
        return q;
    };
    auto wq = [&](const S &s) -> uint64_t {
        return wqv(s, wtim(s));
    };
    auto off = [&, hp](const S &s) {
        const HP &h = hp[at(s)];
        const float o9 = std::fabs(s.x + s.rx - h.x) / h.sx + std::fabs(s.y + s.ry - h.y) / h.sy +
                         wv * (std::fabs(VX(s) - h.vx) / 10.83f + std::fabs(VY(s) - h.vy) / 15.f) +
                         (s.dashes != h.d ? 2.f : 0.f) + (s.st != h.st ? 1.f : 0.f) + 3.f * wmiss(s, H.n[at(s)].s) +
                         pen9(s, at(s));
        return wk > 0 ? o9 + wks * wk * wtim(s) : trk ? o9 + TQ * std::max(0, -(int)s.hl) : o9;
    };
    std::vector<int> ok[4];
    double sc[4];
    const char *nm[4] = {"x", "y", "vx", "vy"};
    bool spec[4];
    for (int i = 0; i < 4; i++) {
        for (auto &z : (*get("ok"))[nm[i]].a)
            ok[i].push_back((int)z.n);
        sc[i] = (*get("scale"))[nm[i]].n;
        spec[i] = (*get("spec"))[nm[i]].b;
    }
    auto gap = [&](const S &s) {
        double v[4] = {s.x + s.rx, s.y + s.ry, s.vx, s.vy}, t = 0;
        for (int i = 0; i < 4; i++) {
            if (spec[i])
                continue;
            double d = 1e9;
            for (int z : ok[i])
                d = std::min(d, std::max(0., std::fabs(z - v[i]) - .5));
            t += d / sc[i];
        }
        return t;
    };
    auto fr = [](float t) {
        return t > 0 ? (int)(t * 60 + .5) : 0;
    };
    const S hz = H.n.back().s;
    auto oth = [&](const S &s) {
        double t = 0;
        bool a = s.wrT > 0, b = hz.wrT > 0;
        if (a || b)
            t += (a && b ? std::min(6., std::fabs(s.wr - hz.wr) / 10.83) +
                               std::min(3, std::abs(fr(s.wrT) - fr(hz.wrT))) * .5
                  : b    ? 4
                         : .5);
        t += std::min(4, std::abs(fr(s.dcd) - fr(hz.dcd))) * .5 + std::min(4, std::abs(fr(s.varT) - fr(hz.varT))) * .5 +
             (std::fabs(s.ddx - hz.ddx) + std::fabs(s.ddy - hz.ddy) > .01 ? 1.5 : 0) + (s.dashes != hz.dashes ? 3 : 0) +
             (s.duck != hz.duck) + (s.st != hz.st ? 3 : 0) + std::min(8, std::abs(fr(s.datk) - fr(hz.datk))) * .1 +
             (W.core && s.hot != hz.hot ? 3 : 0);
        return t;
    };
    int gl = (int)F("gl", lead), tgt = good ? good - 1 : N - gl, tgx = tgt + (W.evK == 11 && H.ok ? 2 : 0),
        want = H.ok && H.n.back().s.exit == 5 ? 5
               : vert                         ? (sg < 0 ? 3 : 4)
                                              : (sg > 0 ? 1 : 2);
    Cfg c;
    c.nodash = F("nodash", 0) != 0;
    c.op.nd = c.nodash;
    c.width = F("W", 250000);
    c.w2 = F("W2", c.width);
    c.tw = F("tw", 0);
    c.per = F("per", 2);
    c.T = tgt;
    c.lanes = F("lanes", 1);
    c.op.duck = F("duck", 1) != 0;
    c.op.climb = F("climb", 1) != 0;
    c.maxGoals = 1 << 30;
    // 走法 0：沿人类路线的切线方向比谁走得更前，横着的偏差分细格子留多样性；走法 1：离人类“再过 lead 帧”的状态最近的优先
    struct TG {
        float ux, uy;
    };
    std::vector<TG> tg;
    for (int i = 0; i < (int)hp.size(); i++) {
        int p = std::max(0, i - 3), q = std::min<int>(hp.size() - 1, i + 5);
        float dx = hp[q].x - hp[p].x, dy = hp[q].y - hp[p].y, l = std::sqrt(dx * dx + dy * dy);
        if (l < 1) {
            dx = vert ? 0 : sg;
            dy = vert ? sg : 0;
            l = 1;
        }
        tg.push_back({dx / l, dy / l});
    }
    // 对着底稿第几帧由每个状态自己定（trk=1）。一步能跨多远按路程算，不按帧数：底稿站着不动、抓东西的那些帧路程是 0，可以一步跨过去
    std::vector<float> ar9(hp.size(), 0.f), cu9(hp.size(), 0.f);
    if (trk) {
        for (size_t i = 1; i < hp.size(); i++) {
            const float dx = hp[i].x - hp[i - 1].x, dy = hp[i].y - hp[i - 1].y, d = std::sqrt(dx * dx + dy * dy);
            ar9[i] = ar9[i - 1] + d;
            cu9[i] = cu9[i - 1] + std::max(TK, d);
        }  // ar9 走过的路程；cu9 打分用：站着不动的帧也算 TK 像素，跨过去就占便宜
        c.adv = [&, hp, TL, TB](Node &n) {
            S &s = n.s;
            if (s.dead || s.exit)
                return;
            const int hi = (int)hp.size() - 1, b = s.igt + lead, jp = std::min(hi, std::max(0, b - 1 + (int)s.hl)),
                      h0 = std::min(hi, std::max(0, b - TB)), h1 = std::max(h0, std::min(hi, b + TL));
            const float X = s.x + s.rx, Y = s.y + s.ry, vx = VX(s), vy = VY(s),
                        rc = 8 + (std::fabs(vx) + std::fabs(vy)) / 40;
            float bd = 1e9f;
            int bj = std::min(h1, std::max(h0, jp + 1));
            auto one = [&](int j) {
                const HP &h = hp[j];
                const S &hs = H.n[std::min<size_t>(j, H.n.size() - 1)].s;
                const float dx = X - h.x, dy = Y - h.y,
                            d = std::sqrt(dx * dx + dy * dy) +
                                .3f * (std::fabs(vx - h.vx) / 10.83f + std::fabs(vy - h.vy) / 15.f) +
                                (s.st != h.st) * 2.f + (s.dashes != h.d) * 1.f + (s.hold != hs.hold) * 2.f +
                                .01f * std::abs(j - jp - 1);
                if (d < bd)
                    bd = d, bj = j;
            };
            for (int j = std::max(h0, jp); j <= h1 && (j <= jp + 1 || ar9[j] - ar9[jp] <= rc); j++)
                one(j);
            for (int j = std::min(jp - 1, h1); j >= h0 && ar9[jp] - ar9[j] <= rc; j--)
                one(j);
            s.hl = (int8_t)std::min(120, std::max(-120, bj - b));
        };
    }
    // 路线每一刻一小张图（25×25 格，每格 8 像素）：绕开墙，到路线上再走 TC 像素的地方还有多远；往上走慢，1 像素算 UW 像素。被墙挡着、要往上爬的，看着近其实远
    constexpr int GN = 25, GH = 12;
    struct GEO {
        int gx, gy;
        float z0;
        float d[GN * GN];
    };
    std::vector<GEO> geo;
    auto gd9 = [](const GEO &q, float X, float Y) {
        const float fx = (X - q.gx) / 8 - .5f, fy = (Y - q.gy) / 8 - .5f;
        const int x = (int)std::floor(fx), y = (int)std::floor(fy);
        const float a9 = fx - x, b9 = fy - y;
        float v = 0, w = 0;
        for (int i = 0; i < 4; i++) {
            const int u = x + (i & 1), r = y + (i >> 1);
            if (u < 0 || r < 0 || u >= GN || r >= GN)
                continue;
            const float d = q.d[r * GN + u];
            if (d > 1e8f)
                continue;
            const float p = (i & 1 ? a9 : 1 - a9) * (i >> 1 ? b9 : 1 - b9) + 1e-4f;
            v += p * d;
            w += p;
        }
        return w > 0 ? v / w : 300.f;
    };
    const float UW = F("trku", 2);
    if (trk && TC > 0) {
        geo.resize(hp.size());
        for (size_t j = 0; j < hp.size(); j++) {
            GEO &q = geo[j];
            size_t k = j;
            while (k + 1 < hp.size() && ar9[k] - ar9[j] < TC)
                k++;
            q.gx = W.gx0 + 8 * ((int)std::floor((hp[j].x - W.gx0) / 8) - GH);
            q.gy = W.gy0 + 8 * ((int)std::floor((hp[j].y - 5 - W.gy0) / 8) - GH);
            uint8_t bl[GN * GN];
            for (int i = 0; i < GN * GN; i++) {
                const float cx = q.gx + 8 * (i % GN) + 4, cy = q.gy + 8 * (i / GN) + 4;
                const int gx = (int)std::floor((cx - W.gx0) / 8), gy = (int)std::floor((cy - W.gy0) / 8);
                bl[i] = gx >= 0 && gy >= 0 && gx < W.gw && gy < W.gh && W.g[gy * W.gw + gx];
                if (!bl[i])
                    for (auto &r : W.solids)
                        if (cx > r.x && cx < r.x + r.w && cy > r.y && cy < r.y + r.h) {
                            bl[i] = 1;
                            break;
                        }
                q.d[i] = 1e9f;
            }
            for (size_t i = j > 12 ? j - 12 : 0; i <= k; i++) {
                const int u = (int)std::floor((hp[i].x - q.gx) / 8), r = (int)std::floor((hp[i].y - 5 - q.gy) / 8);
                if (u >= 0 && r >= 0 && u < GN && r < GN)
                    bl[r * GN + u] = 0;
            }  // 底稿自己走过的一定走得通
            typedef std::pair<float, int> PI;
            std::priority_queue<PI, std::vector<PI>, std::greater<PI>> pq;
            for (int i = 0; i < GN * GN; i++)
                if (!bl[i]) {
                    const float dx = q.gx + 8 * (i % GN) + 4 - hp[k].x, dy = q.gy + 8 * (i / GN) + 4 - (hp[k].y - 5),
                                d = std::sqrt(dx * dx + dy * dy);
                    if (d < 9)
                        q.d[i] = d, pq.push({d, i});
                }
            while (!pq.empty()) {
                auto [d, i] = pq.top();
                pq.pop();
                if (d > q.d[i])
                    continue;
                for (int y = -1; y <= 1; y++)
                    for (int x = -1; x <= 1; x++) {
                        const int u = i % GN + x, r = i / GN + y;
                        if ((!x && !y) || u < 0 || r < 0 || u >= GN || r >= GN || bl[r * GN + u] ||
                            (x && y && (bl[i / GN * GN + u] || bl[r * GN + i % GN])))
                            continue;
                        const float n9 = d + (y > 0 ? std::max(8 * UW, x ? 11.314f : 8.f) : x && y ? 11.314f : 8.f);
                        if (n9 < q.d[r * GN + u])
                            q.d[r * GN + u] = n9, pq.push({n9, r * GN + u});
                    }
            }  // 倒着铺：从 (u, r) 走到 i，y > 0 就是往上
            q.z0 = gd9(q, hp[j].x, hp[j].y - 5);
        }
    }
    auto pk9 = [](const S &s) {
        return s.st == PICKUP ? std::max(0.f, s.pkT) * 60 : 0.f;
    };
    auto far9 = [](const S &s) {
        return std::fabs((float)(s.tx - s.x)) + .5f * std::fabs((float)(s.ty - s.y));
    };
    auto thp = [&](const S &s, size_t j) {
        if (!s.th || s.hold)
            return 0.f;
        const S &hs = H.n[std::min<size_t>(j, H.n.size() - 1)].s;
        return !hs.th ? 0.f : std::max(0.f, far9(s) - (hs.hold ? 0.f : far9(hs)) - 40);
    };  // 西奥扔下没带上的：人跑得再前也得回来拿
    auto ahd = [&](const S &s, size_t j, int wm) {
        const float z = cu9[j] - cu9[std::min<size_t>(std::max(0, s.igt + lead), hp.size() - 1)] -
                        TK * (pk9(s) - pk9(H.n[std::min<size_t>(j, H.n.size() - 1)].s));
        const HP &h = hp[j];
        const TG &g = tg[j];
        return (wm > 0 ? std::min(0.f, z) : z) - thp(s, j) +
               (geo.empty() ? 0.f
                            : geo[j].z0 - gd9(geo[j], s.x + s.rx, s.y + s.ry - 5) -
                                  ((s.x + s.rx - h.x) * g.ux + (s.y + s.ry - h.y) * g.uy));
    };  // 比固定的那一刻多走了多远（落后是负的）；正抓着东西的，还要站几帧先算进去；底稿到这儿该做的还没做，领先就不算数；位置比的是绕开墙到路线前面 TC 像素处还有多远，不是直线投影
    int mode = (int)F("mode", 0);
    float al = F("al", .15), dbon = F("dbon", 10), cr = F("cr", .125);
    float wpen = F("wpen", 12);
    auto along = [&, hp, tg, al, dbon, wpen](const S &s) {
        size_t j = at(s);
        const HP &h = hp[j];
        const TG &g = tg[j];
        const float a9 = (s.x + s.rx - h.x) * g.ux + (s.y + s.ry - h.y) * g.uy +
                         al * ((VX(s) - h.vx) * g.ux + (VY(s) - h.vy) * g.uy) + dbon * (s.dashes - h.d) -
                         wpen * wmiss(s, H.n[j].s) - 3 * pen9(s, j);
        return wk > 0 ? a9 - wks * wka * wtim(s) : trk ? a9 + ahd(s, j, wmiss(s, H.n[j].s)) : a9;
    };
    auto cross = [=](const S &s) {
        size_t j = at(s);
        const HP &h = hp[j];
        const TG &g = tg[j];
        return -(s.x + s.rx - h.x) * g.uy + (s.y + s.ry - h.y) * g.ux;
    };
    auto DW2 = [=](const Node &n) -> uint64_t {
        const S &s = n.s;
        return (uint64_t)(int64_t)((s.maxFall - 160) / 10) << 8 | (uint64_t)(s.ddy > 0.1f) |
               (uint64_t)(s.datk > 0) << 1 | (uint64_t)n.pj << 2 | (uint64_t)s.autoJ << 3 |
               (uint64_t)std::min(4, (int)((std::max(0.f, s.stam) + .01f) / 27.5f)) << 4 |
               (uint64_t)(s.wbT > 0 ? 1 + (s.moveX == s.wbDir) : 0) << 7 | (uint64_t)(s.fmT > 0 ? s.fmx + 2 : 0) << 28 |
               (uint64_t)(s.hopW ? 1 : 0) << 30 | (uint64_t)(s.lT > 0 && (s.llx != 0 || s.lly != 0)) << 31 |
               (uint64_t)(uint8_t)(s.bop + 1) << 40 | (uint64_t)s.dbx << 44 | (uint64_t)s.hot << 60 |
               (uint64_t)(s.swOn ^ s.dsp << 3) << 20 | (uint64_t)(s.st == CLIMB ? fr(s.cnm) : 0) << 52;
    };
    const int trc = (int)F("trc", 2);
    const bool tr9 = W.trK != 0 && trc > 0;
    auto tq9 = [trc](const S &s) -> uint64_t {
        return 0x5b0000 + (s.bhk ? 1 + (uint64_t)(trc == 1 ? (uint16_t)s.bsT : std::max<int>(0, s.bsT)) : 0) +
               ((uint64_t)s.kyg << 20);
    };  // trc：0 不分；1 早晚都分；2 只把早开的分出来，晚开的和照底稿开的一起算
    const float wrc = F("wrc", c.nodash ? 1 : 0);
    auto wr9 = [=](const S &s) -> uint64_t {
        return 0x770000 + (uint64_t)(int)(std::fabs(s.wr) / wrc) * 8 + fr(s.wrT);
    };
    const bool wbc = F("wbc", c.nodash ? 1 : 0) != 0;
    auto wb9 = [=](const S &s) -> uint64_t {
        return 0x880000 + (uint64_t)fr(s.wbT) * 2 + (s.wbDir > 0);
    };  // 不按左右的抓跳以后 12 帧内往外按能变 130：还剩几帧、往哪边
    const bool os9 = W.osS, sb9 = W.snS;
    auto disc = [=, &wq](uint64_t h, const Node &n) {
        const S &s = n.s;
        if (wk > 0)
            h = mix(h, 0x3a00 + wq(s));
        if (any9)
            if (uint64_t z9 = buk9(s, at(s)))
                h = mix(h, 1000 + z9);
        if (cy9)
            h = mix(h, 3000 + cd9(s, s.igt));
        if (trk && s.hl)
            h = mix(h, 7000 + (std::abs(s.hl) < 8 ? s.hl : s.hl / 2 * 2));
        if (s.sqf)
            h = mix(h, 177 + s.sqf);
        if (tr9)
            h = mix(h, tq9(s));
        if (os9)
            h = exactOs(s, h, true);
        if (sb9)
            h = exactSn(s, h, true);
        if (s.st == TFALL)
            h = mix(h, 0x7f0000 + s.atN);
        if (wrc > 0 && s.wrT > 0)
            h = mix(h, wr9(s));
        if (wbc && s.wbT > 0)
            h = mix(h, wb9(s));
        if (s.hold)
            h = mix(h, (uint64_t)(s.gh + 77));
        h = mix(h, (uint64_t)s.st | (uint64_t)s.dashes << 4 | (uint64_t)s.duck << 8 | (uint64_t)fr(s.dcd) << 12 |
                       (uint64_t)fr(s.varT) << 20 | (uint64_t)fr(s.grace) << 28 | (uint64_t)s.coph << 40 |
                       (uint64_t)fr(s.cow) << 44 | (uint64_t)(s.wrT > 0 ? 1 + (int)(std::fabs(s.wr) / 16) : 0) << 50);
        return mix(h, DW2(n));
    };  // 体力还够几次贴墙跳也分格
    float jt[7];
    for (int i = 0; i < 7; i++) {
        double q = F("seed", 0) * (0.6180339887 + .1371 * i);
        jt[i] = (float)(q - std::floor(q));
    }
    const float j0 = jt[0], j1 = jt[1], j2 = jt[2], j3 = jt[3], j4 = jt[4], j5 = jt[5],
                j6 = jt[6];  // 换一套格子的起点：同样的搜法换个种子，丢掉的状态不一样
    auto cA = [=](const Node &n) {
        const S &s = n.s;
        uint64_t h = 7;
        h = mix(h, (uint64_t)(int64_t)std::floor(cross(s) / cr + j0));
        h = mix(h, (uint64_t)(int64_t)std::floor(UX(s) / cvx + j1));
        h = mix(h, (uint64_t)(int64_t)std::floor(UY(s) / cvy + j2));
        return disc(h, n);
    };
    float fine = F("fine", 1);
    float strat = F("strat", 0);
    const int nb = (int)trk ? 0 : (int)F("nb", strat > 0 ? 1 : 0);
    auto offN = [&, hp, nb, wv](const S &s, float o) {
        const int j = (int)at(s);
        for (int d = -nb; d <= nb; d++) {
            const int i = j + d;
            if (!d || i < 0 || i >= (int)hp.size())
                continue;
            const HP &h = hp[i];
            o = std::min(o, std::fabs(s.x + s.rx - h.x) / h.sx + std::fabs(s.y + s.ry - h.y) / h.sy +
                                wv * (std::fabs(VX(s) - h.vx) / 10.83f + std::fabs(VY(s) - h.vy) / 15.f) +
                                (s.dashes != h.d ? 2.f : 0.f) + (s.st != h.st ? 1.f : 0.f));
        }
        return o;
    };
    auto cB = [&, cx, cy, cvx, cvy, fine, strat, nb](const Node &n) {
        const S &s = n.s;
        float o = fine > 0 ? off(s) : 9;
        if (nb > 0 && o >= 1)
            o = offN(s, o);
        float q = o < 1 ? .0625f : o < 2.5f ? .25f : o < 6 || strat <= 0 ? 1.f : o < 12 ? 3.f : 6.f;
        uint64_t h = 9 + (o < 1) + (o < 2.5f) + 4 * (o >= 6) + 8 * (o >= 12);
        h = mix(h, (uint64_t)(int64_t)std::floor((s.x + s.rx) / (cx * q) + j3));
        h = mix(h, (uint64_t)(int64_t)std::floor((s.y + s.ry) / (cy * q) + j4));
        h = mix(h, (uint64_t)(int64_t)std::floor(UX(s) / (cvx * std::max(q, .2f)) + j5));
        h = mix(h, (uint64_t)(int64_t)std::floor(UY(s) / (cvy * std::max(q, .2f)) + j6));
        return disc(h, n);
    };  // 离目标越近格子越细：差零点几像素的都留着，才凑得出完全一样
    auto sA = [=](const Node &n) {
        return along(n.s);
    };
    auto sB = [=](const Node &n) {
        return -off(n.s);
    };
    // 第三份：和底稿“此刻”（不提前）最近的。底稿在等机关的地方，一味抢先的会全死在机关上，这一份负责活着过去
    float s3 = F("share3", 0);
    auto off0 = [&, hp](const S &s) {
        int j = std::min<int>(std::max(0, s.igt), (int)hp.size() - 1);
        const HP &h = hp[j];
        return std::fabs(s.x + s.rx - h.x) / h.sx + std::fabs(s.y + s.ry - h.y) / h.sy +
               wv * (std::fabs(VX(s) - h.vx) / 10.83f + std::fabs(VY(s) - h.vy) / 15.f) +
               (s.dashes != h.d ? 2.f : 0.f) + (s.st != h.st ? 1.f : 0.f) +
               3.f * wmiss(s, H.n[std::min<size_t>(j, H.n.size() - 1)].s);
    };
    if (s3 > 0 && mode == 2) {
        c.share3 = s3;
        c.score3 = [=](const Node &n) {
            return -off0(n.s);
        };
        c.cell3 = [=](const Node &n) {
            const S &s = n.s;
            float o = off0(s), q = o < 1 ? .125f : o < 3 ? .5f : 1.5f;
            uint64_t h = 13 + (o < 1) + (o < 3) * 2;
            h = mix(h, (uint64_t)(int64_t)std::floor((s.x + s.rx) / q + j3));
            h = mix(h, (uint64_t)(int64_t)std::floor((s.y + s.ry) / q + j4));
            h = mix(h, (uint64_t)(int64_t)std::floor(s.vx / (cvx * std::max(q, .25f)) + j5));
            h = mix(h, (uint64_t)(int64_t)std::floor(s.vy / (cvy * std::max(q, .25f)) + j6));
            return disc(h, n);
        };
    }
    if (mode == 1) {
        c.cell = cB;
        c.score = sB;
    } else {
        c.cell = cA;
        c.score = sA;
        if (mode == 2) {
            c.cell2 = cB;
            c.score2 = sB;
            c.share2 = F("share", .5);
            if (strat > 0) {
                c.band = {1.f, 2.5f, 6.f, 12.f, 20.f};
                c.quota = {.2f, .2f, .15f, .15f, .15f, .15f};
            }
        }
    }
    // 两套格子和分数一次算完：对上人类哪一刻、差多少、还差几件事、格子的后半段，几处共用的只算一遍；算式和上面逐个的一样（编译加 -DCHKSC 会逐个对一遍）
    auto fm = [](float a, float b, float c9) {
        return __builtin_fmaf(a, b, c9);
    };  // 哪几处“乘完再加”合成一条，照着原来编译器的合法写死，免得换个写法最后一位就不一样
    if (mode == 2 && s3 <= 0)
        c.both = [&, hp, tg, al, dbon, wpen, cr, cx, cy, cvx, cvy, fine, strat, wv, j0, j1, j2, j3, j4, j5, j6, nb,
                  offN, wk, wka, wks](const Node &n, uint64_t *C, float *Z) {
            const S &s = n.s;
            const size_t j = at(s);
            const HP &h = hp[j];
            const TG &g = tg[j];
            const float X = s.x + s.rx, Y = s.y + s.ry, dx = X - h.x, dy = Y - h.y, vx = VX(s), vy = VY(s);
            const int wm = wmiss(s, H.n[j].s);
            const float p9 = any9 ? pen9(s, j) : 0;
            const uint64_t z9 = any9 ? buk9(s, j) : 0;
            Z[0] = fm(-wpen, (float)wm,
                      fm(dbon, (float)(s.dashes - h.d),
                         fm(al, fm(vy - h.vy, g.uy, (vx - h.vx) * g.ux), fm(dx, g.ux, dy * g.uy))));
            if (p9 > 0)
                Z[0] -= 3 * p9;
            const float w9 = wk > 0 ? wtim(s) : 0.f;
            if (wk > 0)
                Z[0] -= wks * wka * w9;
            if (trk)
                Z[0] += ahd(s, j, wm);
            const float o0 = fm(3.f, (float)wm,
                                fm(wv, std::fabs(vx - h.vx) / 10.83f + std::fabs(vy - h.vy) / 15.f,
                                   std::fabs(dx) / h.sx + std::fabs(dy) / h.sy) +
                                    (s.dashes != h.d ? 2.f : 0.f) + (s.st != h.st ? 1.f : 0.f)) +
                             p9,
                        o = trk ? o0 + TQ * std::max(0, -(int)s.hl) : o0;
            Z[1] = wk > 0 ? -(o + wks * wk * w9) : -o;
            const uint64_t w1 = (uint64_t)s.st | (uint64_t)s.dashes << 4 | (uint64_t)s.duck << 8 |
                                (uint64_t)fr(s.dcd) << 12 | (uint64_t)fr(s.varT) << 20 | (uint64_t)fr(s.grace) << 28 |
                                (uint64_t)s.coph << 40 | (uint64_t)fr(s.cow) << 44 |
                                (uint64_t)(s.wrT > 0 ? 1 + (int)(std::fabs(s.wr) / 16) : 0) << 50,
                           w2 = DW2(n);
            const uint64_t c9 = cy9 ? 3000 + cd9(s, s.igt) : 0;
            const uint64_t q9 = wk > 0 ? 0x3a00 + wqv(s, w9) : 0;
            auto dis = [&](uint64_t h9) {
                if (wk > 0)
                    h9 = mix(h9, q9);
                if (z9)
                    h9 = mix(h9, 1000 + z9);
                if (cy9)
                    h9 = mix(h9, c9);
                if (trk && s.hl)
                    h9 = mix(h9, 7000 + (std::abs(s.hl) < 8 ? s.hl : s.hl / 2 * 2));
                if (s.sqf)
                    h9 = mix(h9, 177 + s.sqf);
                if (tr9)
                    h9 = mix(h9, tq9(s));
                if (os9)
                    h9 = exactOs(s, h9, true);
                if (sb9)
                    h9 = exactSn(s, h9, true);
                if (s.st == TFALL)
                    h9 = mix(h9, 0x7f0000 + s.atN);
                if (wrc > 0 && s.wrT > 0)
                    h9 = mix(h9, wr9(s));
                if (wbc && s.wbT > 0)
                    h9 = mix(h9, wb9(s));
                if (s.hold)
                    h9 = mix(h9, (uint64_t)(s.gh + 77));
                h9 = mix(h9, w1);
                return mix(h9, w2);
            };
            uint64_t a = 7;
            a = mix(a, (uint64_t)(int64_t)std::floor(fm(-dx, g.uy, dy * g.ux) / cr + j0));
            a = mix(a, (uint64_t)(int64_t)std::floor(UX(s) / cvx + j1));
            a = mix(a, (uint64_t)(int64_t)std::floor(UY(s) / cvy + j2));
            C[0] = dis(a);
            float o1 = fine > 0 ? (wk > 0 ? o + wks * wk * w9 : o) : 9;
            if (nb > 0 && o1 >= 1)
                o1 = offN(s, o1);
            const float q = o1 < 1                 ? .0625f
                            : o1 < 2.5f            ? .25f
                            : o1 < 6 || strat <= 0 ? 1.f
                            : o1 < 12              ? 3.f
                                                   : 6.f,
                        q2 = std::max(q, .2f);
            uint64_t b = 9 + (o1 < 1) + (o1 < 2.5f) + 4 * (o1 >= 6) + 8 * (o1 >= 12);
            b = mix(b, (uint64_t)(int64_t)std::floor(X / (cx * q) + j3));
            b = mix(b, (uint64_t)(int64_t)std::floor(Y / (cy * q) + j4));
            b = mix(b, (uint64_t)(int64_t)std::floor(UX(s) / (cvx * q2) + j5));
            b = mix(b, (uint64_t)(int64_t)std::floor(UY(s) / (cvy * q2) + j6));
            C[1] = dis(b);
        };
    if (trk && F("trks", .4) > 0) {
        const int nob = std::max(1, (int)F("nob", 4));
        const float gp = F("trkp", 2), gv = F("trkv", 15);
        auto z4 = [=](const Node &n) {
            const S &s = n.s;
            uint64_t h = 23;
            h = mix(h, (uint64_t)(int64_t)std::floor((s.x + s.rx) / gp));
            h = mix(h, (uint64_t)(int64_t)std::floor((s.y + s.ry) / gp));
            h = mix(h, (uint64_t)(int64_t)std::floor(VX(s) / gv));
            h = mix(h, (uint64_t)(int64_t)std::floor((s.st == PICKUP ? s.osy : s.vy) / gv));
            if (s.th && !s.hold) {
                h = mix(h, (uint64_t)(int64_t)std::floor(s.tx / 4.f));
                h = mix(h, (uint64_t)(int64_t)std::floor(s.ty / 4.f));
            }
            return mix(h, (uint64_t)s.st | (uint64_t)s.duck << 5 | (uint64_t)(s.dcd > DT) << 6 |
                              (uint64_t)std::min(5, fr(s.varT) / 3) << 7 | (uint64_t)(s.grace > DT) << 10 |
                              (uint64_t)s.coph << 11 | (uint64_t)(s.wrT > 0) << 18 |
                              (uint64_t)(s.st == PICKUP ? fr(s.pkT) : 0) << 20 | (uint64_t)n.pj << 26 |
                              (uint64_t)s.hold << 27);
        };
        auto z3 = [&, hp, tg, nob](const Node &n, uint64_t c1, uint64_t &C, float &Z) {
            const S &s = n.s;
            const size_t j = at(s);
            const HP &h = hp[j];
            const TG &g = tg[j];
            const int ob = (int)(mix(c1, 91) % nob);
            const float cr9 = -(s.x + s.rx - h.x) * g.uy + (s.y + s.ry - h.y) * g.ux;
            uint64_t q = mix(17 + ob, (uint64_t)(int64_t)std::floor(cu9[j] / 16));
            q = mix(q, (uint64_t)(int64_t)std::floor((cr9 + 8) / 16));
            q = mix(q, (uint64_t)s.hold | (uint64_t)(s.st == PICKUP) << 1 | (uint64_t)(s.st == DASH) << 2 |
                           (uint64_t)s.dashes << 4 | (uint64_t)s.dsp << 8);
            if (!s.hold) {
                if (!s.th)
                    q = mix(q, 991);
                else
                    q = mix(mix(q, (uint64_t)(int64_t)std::min(3.f, std::max(-4.f, std::floor((s.tx - s.x) / 24)))),
                            (uint64_t)(int64_t)std::min(2.f, std::max(-3.f, std::floor((s.ty - s.y) / 24))));
            }
            if (os9)
                q = mix(q, exactOs(s, 5, true));
            C = q;
            Z = ob == 1
                    ? (float)(mix(c1, 77) & 0xffff) / 1024.f
                    : along(s) + (ob == 2                      ? .3f * (VX(s) * g.ux + VY(s) * g.uy)
                                  : ob == 3 && !s.hold && s.th ? -.5f * (std::fabs(s.tx - s.x) + std::fabs(s.ty - s.y))
                                                               : 0.f);
        };
        c.cell4 = [&, z3, z4](const Node &n) {
            uint64_t C;
            float Z;
            const uint64_t q = z4(n);
            z3(n, q, C, Z);
            return mix(C, q);
        };
        c.cell3 = [&, z3, z4](const Node &n) {
            uint64_t C;
            float Z;
            z3(n, z4(n), C, Z);
            return C;
        };
        c.score3 = [&, z3, z4](const Node &n) {
            uint64_t C;
            float Z;
            z3(n, z4(n), C, Z);
            return Z;
        };
        c.share3 = F("trks", .4);
        c.share2 = (1 - c.share3) * F("share", .5);
        c.eq3 = true;
        if (c.both) {
            auto b0 = c.both;
            c.both = [&, b0, z3, z4](const Node &n, uint64_t *C, float *Z) {
                b0(n, C, Z);
                const uint64_t q = z4(n);
                z3(n, q, C[2], Z[2]);
                C[3] = mix(C[2], q);
            };
        }
    }
    if (os9 && mode == 2 && !c.eq3 &&
        F("oss", .35) >
            0) {  // 大堂经理早来几帧、晚来几帧的走法平分第三套名额：眼下不占便宜，一百多帧以后才用得上，不单独留位就会被挤光
        auto k9 = [](const Node &n) {
            return mix(exactOs(n.s, 5, true), (uint64_t)n.s.dashes);
        };
        auto c2 = c.cell2;
        c.cell3 = k9;
        c.score3 = c.score2;
        c.cell4 = [k9, c2](const Node &n) {
            return mix(c2(n), k9(n));
        };
        c.share3 = F("oss", .35);
        c.share2 = (1 - c.share3) * F("share", .5);
        c.eq3 = true;
        if (c.both) {
            auto b0 = c.both;
            c.both = [b0, k9](const Node &n, uint64_t *C, float *Z) {
                b0(n, C, Z);
                C[2] = k9(n);
                C[3] = mix(C[1], C[2]);
                Z[2] = Z[1];
            };
        }
    }
    if (W.evK == 11 && H.ok)
        W.evE = LSim::evX;  // 底稿自己起飞以后还要飞几帧。晚碰到两帧以内的也接着看：起飞高一点还是划算
    c.prune = [=](const Node &n) {
        const S &s = n.s;
        if (s.exit)
            return s.exit != want;
        if (s.igt > tgx)
            return true;
        const HP &h = hp[at(s)];
        return std::fabs(s.x + s.rx - h.x) > h.bx || std::fabs(s.y + s.ry - h.y) > h.by;
    };
    // 走法 3：不跟人类路线，整间铺开。每个大格子记下第一次有人到的时刻，来得太晚的不要；离出口还有多远按绕开墙的最短路算
    std::unordered_map<uint64_t, std::array<int, 4>> T0;
    int slack = (int)F("slack", 12);
    std::vector<float> D;
    auto mkey = [](const S &s) {
        uint64_t h = 5;
        h = mix(h, (uint64_t)(int64_t)std::floor((s.x + s.rx) / 16));
        h = mix(h, (uint64_t)(int64_t)std::floor((s.y + s.ry - 5) / 16));
        return mix(h, (uint64_t)s.swOn | (uint64_t)s.dsp << 16 | (uint64_t)s.dbx << 24 | (uint64_t)s.hot << 56 |
                          (uint64_t)s.kvh << 57);
    };
    if (mode == 3) {
        int gw = W.gw, gh = W.gh;
        D.assign((size_t)gw * gh, 1e9f);
        std::vector<uint8_t> bl(W.g.begin(), W.g.end());
        for (auto &r : W.solids)
            for (int y = (int)std::floor((r.y - W.gy0) / 8); y < (r.y + r.h - W.gy0) / 8; y++)
                for (int x = (int)std::floor((r.x - W.gx0) / 8); x < (r.x + r.w - W.gx0) / 8; x++)
                    if (x >= 0 && y >= 0 && x < gw && y < gh)
                        bl[y * gw + x] = 1;
        const S &hx = H.n.back().s;
        float ox = hx.x + (want == 1   ? 12
                           : want == 2 ? -12
                                       : 0),
              oy = hx.y - 5 +
                   (want == 4   ? 12
                    : want == 3 ? -12
                                : 0);
        lite::R nr{W.bl - 1e5f, W.bt - 1e5f, 2e5f, 2e5f};
        for (auto &r : W.rms)
            if (ox >= r.x && ox < r.x + r.w && oy >= r.y && oy < r.y + r.h)
                nr = r;
        typedef std::pair<float, int> PI;
        std::vector<PI> hq;
        auto cmp = [](const PI &a, const PI &b) {
            return a.first > b.first;
        };
        for (int y = 0; y < gh; y++)
            for (int x = 0; x < gw; x++) {
                float px = W.gx0 + 8 * x + 4, py = W.gy0 + 8 * y + 4;
                bool at = want == 1   ? px >= W.br && px < W.br + 8
                          : want == 2 ? px < W.bl && px >= W.bl - 8
                          : want == 3 ? py < W.bt && py >= W.bt - 8
                                      : py >= W.bb && py < W.bb + 8;
                if (!at || bl[y * gw + x])
                    continue;
                if (vert ? (px < nr.x || px >= nr.x + nr.w) : (py < nr.y - 24 || py >= nr.y + nr.h))
                    continue;
                D[y * gw + x] = 0;
                hq.push_back({0, y * gw + x});
            }
        std::make_heap(hq.begin(), hq.end(), cmp);
        while (!hq.empty()) {
            std::pop_heap(hq.begin(), hq.end(), cmp);
            auto [d, i] = hq.back();
            hq.pop_back();
            if (d > D[i])
                continue;
            int x = i % gw, y = i / gw;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) {
                    if (!dx && !dy)
                        continue;
                    int u = x + dx, v = y + dy;
                    if (u < 0 || v < 0 || u >= gw || v >= gh || bl[v * gw + u])
                        continue;
                    if (dx && dy && (bl[y * gw + u] || bl[v * gw + x]))
                        continue;
                    float px = W.gx0 + 8 * u + 4, py = W.gy0 + 8 * v + 4;
                    if (px < W.bl - 24 || px > W.br + 24 || py < W.bt - 40 || py > W.bb + 24)
                        continue;
                    float nd = d + (dx && dy ? 11.314f : 8.f);
                    if (nd < D[v * gw + u]) {
                        D[v * gw + u] = nd;
                        hq.push_back({nd, v * gw + u});
                        std::push_heap(hq.begin(), hq.end(), cmp);
                    }
                }
        }
        int gx0 = W.gx0, gy0 = W.gy0;
        auto DD = [&D, gw, gh, gx0, gy0](float px, float py) {
            float fx = (px - gx0) / 8 - .5f, fy = (py - gy0) / 8 - .5f;
            int x = (int)std::floor(fx), y = (int)std::floor(fy);
            float a = fx - x, b = fy - y, s = 0, w = 0;
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 2; i++) {
                    int u = x + i, v = y + j;
                    if (u < 0 || v < 0 || u >= gw || v >= gh)
                        continue;
                    float d = D[v * gw + u];
                    if (d > 1e8f)
                        continue;
                    float q = (i ? a : 1 - a) * (j ? b : 1 - b) + 1e-4f;
                    s += q * d;
                    w += q;
                }
            return w > 0 ? s / w : 2000.f;
        };
        float al3 = F("al3", .12);
        c.score = [=](const Node &n) {
            const S &s = n.s;
            float px = s.x + s.rx, py = s.y + s.ry - 5, vx = VX(s), vy = VY(s);
            float d0 = DD(px, py), gx = (DD(px + 4, py) - DD(px - 4, py)) / 8,
                  gy = (DD(px, py + 4) - DD(px, py - 4)) / 8, l = std::max(.3f, std::sqrt(gx * gx + gy * gy));
            return -d0 - al3 * (vx * gx + vy * gy) / l + 6.f * s.dashes;
        };
        c.cell = [=](const Node &n) {
            const S &s = n.s;
            uint64_t h = 11;
            h = mix(h, (uint64_t)(int64_t)std::floor((s.x + s.rx) / 2 + j3));
            h = mix(h, (uint64_t)(int64_t)std::floor((s.y + s.ry) / 2 + j4));
            h = mix(h, (uint64_t)(int64_t)std::floor(s.vx / 20 + j5));
            h = mix(h, (uint64_t)(int64_t)std::floor(s.vy / 20 + j6));
            return mix(h, (uint64_t)s.st | (uint64_t)s.duck << 4 | (uint64_t)(s.dcd > DT) << 5 |
                              (uint64_t)std::min(4, fr(s.varT) / 3) << 6 | (uint64_t)(s.grace > DT) << 9 |
                              (uint64_t)s.coph << 10 | (uint64_t)(s.cow > 0) << 16 |
                              (uint64_t)(s.wrT > 0 ? 1 + (int)(std::fabs(s.wr) / 40) : 0) << 17 |
                              (uint64_t)(s.ddy > .1f) << 24 | (uint64_t)(s.datk > 0) << 25 | (uint64_t)n.pj << 26 |
                              (uint64_t)s.autoJ << 27 |
                              (uint64_t)std::min(4, (int)((std::max(0.f, s.stam) + .01f) / 27.5f)) << 28 |
                              (uint64_t)(s.wbT > 0) << 31 | (uint64_t)(uint8_t)(s.bop + 1) << 32 |
                              (uint64_t)s.hold << 40);
        };
        c.macro = [=](const Node &n) {
            return mix(mkey(n.s), n.s.dashes);
        };
        c.per = (int)F("per3", 1);
        c.prune = [&, tgt, slack](const Node &n) {
            const S &s = n.s;
            if (s.exit)
                return s.exit != want;
            if (s.igt > tgt)
                return true;
            for (int q = 0; q < 2; q++) {
                const HP &h = hp[std::min<int>(std::max(0, s.igt + q), (int)hp.size() - 1)];
                if (std::fabs(s.x + s.rx - h.x) <= 12 && std::fabs(s.y + s.ry - h.y) <= 12)
                    return false;
            }
            auto it = T0.find(mkey(s));
            if (it == T0.end())
                return false;
            for (int d = std::min<int>(3, s.dashes); d < 4; d++)
                if (it->second[d] + slack < s.igt)
                    return true;
            return false;
        };
    }
    std::mutex mu[64];
    std::unordered_set<uint64_t> seen[64];
    std::atomic<long> dup{0};
    c.goal = [&](const Node &n) -> int {
        const S &s = n.s;
        if (!s.exit)
            return 0;
        if (s.exit != want || !exitwin || good || s.igt > tgt)
            return -1;
        uint64_t h = 3;
        h = mix(h, (uint64_t)s.igt << 40 | (uint64_t)(uint16_t)(int)std::nearbyint(Lt(s)) << 20 |
                       (uint64_t)s.duck << 2 | (uint64_t)s.dashes);
        h = mix(h, (uint64_t)(int64_t)std::nearbyint(s.vx) << 20 ^ (uint64_t)(int64_t)std::nearbyint(s.vy));
        h = mix(h, (uint64_t)s.st | (uint64_t)fr(s.dcd) << 8 | (uint64_t)fr(s.varT) << 16 | (uint64_t)fr(s.datk) << 24 |
                       (uint64_t)fr(s.wrT) << 32 | (uint64_t)(int)std::fabs(s.wr) << 40);
        h = mix(h, fb(s.ddx) << 32 | fb(s.ddy));
        if (s.exit == 5)
            h = mix(h, (uint64_t)(uint32_t)s.x << 32 | (uint32_t)s.y);
        std::lock_guard<std::mutex> g(mu[h >> 58]);
        if (!seen[h >> 58].insert(h).second) {
            dup++;
            return -1;
        }
        return 1;
    };
    struct MG {
        uint32_t rec;
        int tau, igt;
        float o;
        double x, y;
        float vx, vy;
    };
    std::vector<MG> mg;
    std::unordered_set<uint64_t> mseen;
    std::vector<std::pair<float, uint32_t>> mv[108];
    std::vector<char> isT(hp.size() + 1, 0);
    if (auto q = get("taus"))
        for (auto &z : q->a)
            if (z.n >= 0 && z.n < (int)hp.size())
                isT[(int)z.n] = 1;
    static const bool PZ9 = !getenv("PZ0");
    if (PZ9)
        for (size_t t = 0; t < W.pz.size() && t < isT.size(); t++)
            if (W.pz[t])
                isT[t] = 0;
    int MM = (int)F("M", 60);
    float mo = F("mo", 2.5);
    auto off2 = [&](const S &s, const S &h) {
        if ((h.st == TFALL || s.st == TFALL) && (s.st != h.st || s.atN != h.atN))
            return 99.;
        if (h.hgt || s.hgt)
            return s.hgt && h.hgt ? .02 : 99.;
        if (h.st == BOOST || h.st == ATTRACT || h.st == DUM) {
            if (s.st != h.st || s.bi != h.bi || s.boN != h.boN || s.atN != h.atN || s.kvh != h.kvh)
                return 99.;
            return wdiff(s, h) + .02 +
                   (h.st == DUM ? .01 : .002) *
                       (std::fabs(s.x + s.rx - h.x - h.rx) + std::fabs(s.y + s.ry - h.y - h.ry));
        }  // 进了泡泡、碰到首领：位置速度会被归零，只看进去几帧
        bool ds = h.st == DASH && h.coph >= 1 && h.coph <= 2;
        double dx = std::fabs(s.x + s.rx - h.x - h.rx), dy = std::fabs(s.y + s.ry - h.y - h.ry),
               kx = ds || (h.og && s.y == h.y) ? .35 : 1, ky = ds ? .35 : 1;
        if (dx > (kx < 1 ? 7 : 3) || dy > (ky < 1 ? 7 : 3))
            return 99.;
        double d = kx * dx + ky * dy;
        if (ds)
            d += .5 * std::min(4., std::fabs(s.bdx - h.bdx) / 10.83);
        d += std::fabs(s.vx - h.vx) / 10.83 + std::fabs(s.vy - h.vy) / 15;
        if (d > 4)
            return 99.;
        d += wdiff(s, h);
        if (d > 4)
            return 99.;  // 刚起冲那一刻速度归零、站在地上时高度固定：位置放宽
        if (s.st != h.st || s.dashes < h.dashes || s.duck != h.duck || s.coph != h.coph)
            return 99.;
        if (h.st == STAR && CK9 && (h.sfN <= SFN || s.sfN <= SFN)) {
            if (s.sfN < h.sfN)
                return 99.;
            d += .3 * std::min(4, s.sfN - h.sfN);
        } /* 吃到羽毛变身那 27 帧冻在原地，看着都一样：落后于人类的不算早 */
        if (h.st == PICKUP) {
            auto pg = [](const S &q) {
                return q.pk < 1 ? -1.f / 60 : q.pk < 100 ? .16f - q.pkT : .16f + (q.pk - 99) / 60.f;
            };
            float e = pg(s) - pg(h);
            if (e < -.004f)
                return 99.;
            d += 18 * e + std::fabs(s.osx - h.osx) / 10.83 +
                 std::fabs(std::min(s.osy, 0.f) - std::min(h.osy, 0.f)) / 15 +
                 std::min(4, std::abs(fr(s.ovar) - fr(h.ovar))) * .3;
        } /* 抓东西那几帧人冻着不动，看着都一样：动画落后于人类的不算早，还要比抓完以后恢复的速度 */
        bool a = s.wrT > 0, b = h.wrT > 0;
        if (a || b)
            d += a && b
                     ? std::min(6., std::fabs(s.wr - h.wr) / 10.83) + std::min(3, std::abs(fr(s.wrT) - fr(h.wrT))) * .3
                     : .5;
        d += std::min(4, std::abs(fr(s.dcd) - fr(h.dcd))) * .3 + std::min(4, std::abs(fr(s.varT) - fr(h.varT))) * .3 +
             std::min(4, std::abs(fr(s.grace) - fr(h.grace))) * .2 + std::min(4, std::abs(fr(s.cow) - fr(h.cow))) * .5 +
             (std::fabs(s.ddx - h.ddx) + std::fabs(s.ddy - h.ddy) > .01 ? .5 : 0) + (s.autoJ != h.autoJ) * .3 +
             (s.face != h.face) * .2 + (s.datk > 0) * (h.datk <= 0) * .3;
        // 看不见但会影响后文的：刚抓上墙要等几帧传送带才带人、强制移动、贴墙跳加速、台速、预按、体力、贴墙翻越
        auto df = [&](float a, float b) {
            return std::min(4, std::abs(fr(a) - fr(b)));
        };
        if (s.st == CLIMB)
            d += df(s.cnm, h.cnm) * .7;
        if (s.fmT > 0 || h.fmT > 0)
            d += df(s.fmT, h.fmT) * .5 + (s.fmT > 0 && h.fmT > 0 && s.fmx != h.fmx);
        d += df(s.wbT, h.wbT) * .3 + df(s.jb, h.jb) * .3 + df(s.autoT, h.autoT) * .1 + (s.hopW != h.hopW) * .5 +
             std::min(1.f, std::fabs(s.maxFall - h.maxFall) / 80) + std::max(0.f, h.stam - s.stam) / 220;
        if (s.lT > 0 || h.lT > 0) {
            float a = s.lT > 0 ? s.llx : 0, b = s.lT > 0 ? s.lly : 0, c2 = h.lT > 0 ? h.llx : 0,
                  e2 = h.lT > 0 ? h.lly : 0;
            d += std::min(2.f, (std::fabs(a - c2) + std::fabs(b - e2)) / 40);
        }
        return d;
    };
    std::vector<double> best;
    auto el = [nt = std::max(1., (double)F("threads", 1))] {
        timespec z;
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &z);
        return (z.tv_sec + z.tv_nsec * 1e-9) / nt;
    }; /* 只算真正在跑的时间：进程用掉的 CPU 时间除以线程数，被暂停或排不上核的时候不走 */
    double t0 = el();
    const uint64_t st0 = LSim::nst,
                   stL = (uint64_t)F("steps", 0); /* steps：最多走多少步，和机器忙不忙无关 */
    size_t lastn = 0, mxn = 0;
    float budget = F("sec", 1e9);
    int stopT = 0;
    // 追踪一条已知解：每一层看它还在不在束里、排第几
    std::vector<Node> tr;
    if (auto q = get("trace")) {
        std::vector<std::string> in;
        for (auto &z : q->a)
            in.push_back(z.s);
        Keys kk = expandK(in);
        Node n = n0;
        if (auto rf = get("roots")) {
            std::ifstream in2(rf->s);
            std::string l;
            if (std::getline(in2, l) && l.find("\"same\"") == std::string::npos)
                n = rootN(l);
        }
        LSim m(W);
        unsigned pm = a ? kmask(k[a - 1]) : 0;
        for (auto &z : kk) {
            In i = toInK(z, pm);
            int g0 = n.s.igt;
            m.step(n.s, i);
            n.pj = i.jc;
            pm = kmask(z);
            if (n.s.igt == g0) {
                if (!tr.empty())
                    tr.back() = n;
                continue;
            }
            tr.push_back(n);
            if (c.adv) {
                S &q9 = tr.back().s;
                q9.hl =
                    tr.size() > 1 ? tr[tr.size() - 2].s.hl : (int8_t)std::min(120, std::max(0, -(q9.igt - 1) - lead));
                c.adv(tr.back());
            }
            if (n.s.dead || n.s.exit)
                break;
        }
    }
    if (F("path", 0)) {
        for (auto &q : tr)
            printf("%d %.4f %.4f %.3f %.3f st%d d%d duck%d og%d 出%d死%d\n", q.s.igt, q.s.x + q.s.rx, q.s.y + q.s.ry,
                   q.s.vx, q.s.vy, q.s.st, q.s.dashes, q.s.duck, q.s.og, q.s.exit, q.s.dead);
        return 0;
    }
    if (const float MC = F("mc", 0); MC > 0 && !trk && !W.osS && mode == 2 && c.both && !c.eq3) {
        const float MV = F("mv", 40);
        const int MN = std::max(1, (int)F("mcn", 2));
        auto b2 = c.both;
        c.both = [=](const Node &n, uint64_t *C, float *Z) {
            b2(n, C, Z);
            const S &s = n.s;
            const int ob = (int)(mix(C[1], 91) % MN);
            uint64_t q = mix(0x3c30 + ob, (uint64_t)(int64_t)std::floor((s.x + s.rx) / MC + j3));
            q = mix(q, (uint64_t)(int64_t)std::floor((s.y + s.ry) / MC + j4));
            q = mix(q, (uint64_t)(int64_t)std::floor(UX(s) / MV + j5));
            q = mix(q, (uint64_t)(int64_t)std::floor(UY(s) / MV + j6));
            q = mix(q, (uint64_t)s.st | (uint64_t)s.dashes << 5 | (uint64_t)s.hold << 8 | (uint64_t)(s.varT > 0) << 9 |
                           (uint64_t)(s.dcd > 0) << 10 | (uint64_t)(s.wrT > 0) << 11);
            C[2] = q;
            C[3] = mix(C[1], q);
            Z[2] = ob == 1 ? Z[0] : Z[1];
        };
        c.cell3 = [](const Node &) {
            return (uint64_t)0;
        };
        c.score3 = [](const Node &) {
            return 0.f;
        };
        c.cell4 = c.cell3;
        c.share3 = F("mcs", .6);
        c.share2 = (1 - c.share3) / 2;
        c.eq3 = true;
    }
    auto trace = [&](int t, Beam &f) {
        if (t >= (int)tr.size())
            return;
        const Node &q = tr[t];
        uint64_t cc = c.cell(q), ex = exact(q);
        int same = 0, hit = 0;
        float sc = mode == 2 ? c.score2(q) : c.score(q), mn = 1e9, bc = -1e9;
        size_t rk = 0;
        for (size_t i9 = 0; i9 < f.size(); i9++) {
            const Node &z = f[i9];
            float s = mode == 2 ? c.score2(z) : c.score(z);
            mn = std::min(mn, s);
            rk += s > sc;
            if (c.cell(z) == cc) {
                same++;
                bc = std::max(bc, s);
            }
            if (exact(z) == ex)
                hit++;
        }
        float nd = 1e9;
        size_t ni = 0;
        for (size_t i = 0; i < f.size(); i++) {
            auto &z = f[i].s;
            if (z.st != q.s.st || z.dashes != q.s.dashes || z.duck != q.s.duck || z.exit != q.s.exit)
                continue;
            float d = std::fabs(z.x + z.rx - q.s.x - q.s.rx) + std::fabs(z.y + z.ry - q.s.y - q.s.ry) +
                      std::fabs(z.vx - q.s.vx) / 10.83f + std::fabs(z.vy - q.s.vy) / 15 +
                      (z.wrT > 0 != q.s.wrT > 0) * .5f + std::fabs(z.varT - q.s.varT) * 10 +
                      std::fabs(std::max(0.f, z.dcd) - std::max(0.f, q.s.dcd)) * 10 +
                      (q.s.st == PICKUP ? std::fabs(z.osx - q.s.osx) / 10.83f + std::fabs(z.osy - q.s.osy) / 15 +
                                              std::fabs(z.pkT - q.s.pkT) * 60
                                        : 0.f) +
                      (!q.s.hold && q.s.th ? (z.th ? .2f * (std::fabs(z.tx - q.s.tx) + std::fabs(z.ty - q.s.ty)) : 20.f)
                                           : 0.f) +
                      (z.hold != q.s.hold) * 20.f;
            if (d < nd) {
                nd = d;
                ni = i;
            }
        }
        fprintf(stderr,
                "t %d hl%d 解 x %.3f y %.3f v %.1f %.1f st%d d%d 死%d | 分 %.2f 名次 %zu/%zu 门槛 %.2f 同格 %d(最好 "
                "%.2f) 同态 %d 剪%d 最近 %.3f(分 %.2f)\n",
                t + 1, (int)q.s.hl, q.s.x + q.s.rx, q.s.y + q.s.ry, q.s.vx, q.s.vy, q.s.st, q.s.dashes, q.s.dead, sc,
                rk, f.size(), mn, same, bc, hit, (int)c.prune(q), nd,
                f.empty() ? 0.f : (mode == 2 ? c.score2(f[ni]) : c.score(f[ni])));
        if (getenv("TRKD") && !f.empty()) {
            const S z = f[ni].s;
            auto p9 = [&](const char *nm, const S &s) {
                fprintf(
                    stderr,
                    "   %s hl%d x%.1f y%.1f v%.0f,%.0f st%d d%d 抱%d 奥%.0f,%.0f(%.0f,%.0f) 抓%.0f,%.0f %.3f duck%d\n",
                    nm, (int)s.hl, s.x + s.rx, s.y + s.ry, s.vx, s.vy, s.st, s.dashes, (int)s.hold, s.tx, s.ty, s.tvx,
                    s.tvy, s.osx, s.osy, s.pkT, s.duck);
            };
            p9("尺", q.s);
            p9("近", z);
            {
                const float z9 = along(q.s);
                size_t r9 = 0;
                for (size_t i = 0; i < f.size(); i++)
                    r9 += along(f[i].s) > z9;
                fprintf(stderr, "   尺A t%d 分%.1f 名次%zu/%zu\n", t + 1, z9, r9, f.size());
            }
        }
        if (hit == 0 && same > 0) {
            auto pr = [&](const char *nm, const S &a) {
                fprintf(stderr,
                        "      %s x%.4f y%.4f v%.2f,%.2f dcd%.3f drcd%.3f datk%.3f dd(%.2f,%.2f) varT%.3f varS%.1f "
                        "autoJ%d autoT%.3f grace%.3f wrT%.3f wr%.1f wbT%.3f wbD%d fmT%.3f fmx%d hopW%d hopS%.1f "
                        "nwT%.3f lT%.3f ll(%.1f,%.1f) stam%.3f maxF%.1f wsT%.3f wsD%d face%d moveX%d wasOg%d jb%.3f "
                        "cm%.2f,%.2f hot%d fbB%d,%d,%d minH%.2f dj%d wbg%d\n",
                        nm, a.x + a.rx, a.y + a.ry, a.vx, a.vy, a.dcd, a.drcd, a.datk, a.ddx, a.ddy, a.varT, a.varS,
                        a.autoJ, a.autoT, a.grace, a.wrT, a.wr, a.wbT, a.wbDir, a.fmT, a.fmx, a.hopW, a.hopS, a.nwT,
                        a.lT, a.llx, a.lly, a.stam, a.maxFall, a.wsT, a.wsDir, a.face, a.moveX, a.wasOg, a.jb, a.cmT[0],
                        a.cmT[1], a.hot, a.fbB[0], a.fbB[1], a.fbB[2], a.minHold, a.dj, a.wbg);
            };
            pr("解", q.s);
            int k9 = 0;
            for (size_t i9 = 0; i9 < f.size(); i9++)
                if (c.cell(f[i9]) == cc && k9++ < 4)
                    pr("束", f[i9].s);
        }
    };
    // 合并以后照抄人类后文，先在模型里走到窗口末尾（遇到暂停就停）：半路死的（多半是拍子错开、圆刺已经生效）排到最后、只留几个。tc=0 关掉
    static const int TF9 = getenv("TF") ? atoi(getenv("TF")) : 16;
    std::vector<int> ki;
    long tcN = 0, tcD = 0, tcF = 0;
    if (F("tc", 1) != 0 && (int)kc.size() > N) {
        ki.assign(N + 1, a - 1 + H.fz);
        for (int t = 1; t <= N; t++)
            ki[t] = ki[t - 1] + (a == 0 && t == 1 ? std::max(1, kc[t]) : kc[t]);
    }
    auto tailOK = [&](const Node &n, int tau) -> bool {
        int e9 = (int)H.n.size() - 1;
        if (ki.empty() || tau >= e9)
            return true;
        for (int t = tau + 1; t < (int)W.pz.size() && t <= e9; t++)
            if (W.pz[t])
                e9 = t - 1;
        Node q = n;
        LSim m(W);
        int i = ki[tau], last = ki[e9];
        unsigned h = i >= 0 ? kmask(k[i]) : 0,
                 pm = (h & ~(3u << 4)) | (q.pj ? (h >> 4 & 3 ? h & (3u << 4) : 1u << 4) : 0);
        tcN++;
        for (i++; i <= last && i < (int)k.size(); i++) {
            m.step(q.s, toInK(k[i], pm));
            pm = kmask(k[i]);
            if (q.s.dead) {
                tcD++;
                return false;
            }
            if (q.s.exit)
                return !exitwin || q.s.exit == want;
        }
        if (TF9 > 0 && std::abs(q.s.x - H.n[e9].s.x) + std::abs(q.s.y - H.n[e9].s.y) > TF9) {
            tcF++;
            return false;
        }
        return true;
    };
    if (MM > 0)
        c.see = [&](uint32_t i, const Node &n) {
            const int L0 = lead + (trk ? std::min(100, std::max(0, n.s.hl - 1)) : 0);
            for (int L = L0; L <= L0 + 2 + trk; L++) {
                int tau = n.s.igt + L;
                if (tau < 1 || tau >= (int)hp.size() || !isT[tau])
                    continue;
                float o = off2(n.s, H.n[tau].s);
                if (o <= mo)
                    mv[L - lead].push_back({o, i});
            }
        };  // 新一层每走出来一个就看它和人类再过 L 帧像不像
    c.hook = [&](int t, Beam &f) {
        if (mode == 3)
            for (size_t i9 = 0; i9 < f.size(); i9++) {
                const Node &z = f[i9];
                auto it = T0.try_emplace(mkey(z.s), std::array<int, 4>{1 << 29, 1 << 29, 1 << 29, 1 << 29}).first;
                int d = std::min<int>(3, z.s.dashes);
                it->second[d] = std::min(it->second[d], z.s.igt);
            }
        if (!tr.empty())
            trace(t, f);
        if (trk && getenv("TRKD")) {
            float b1 = -1e9f, b2 = -1e9f;
            S z1, z2;
            size_t nh = 0;
            for (size_t i = 0; i < f.size(); i++) {
                const S &s = f[i].s;
                const float z = along(s);
                if (z > b1)
                    b1 = z, z1 = s;
                if (s.hold) {
                    nh++;
                    if (z > b2)
                        b2 = z, z2 = s;
                }
            }
            auto p9 = [&](const char *nm, const S &s, float z) {
                fprintf(stderr, "   %s t%d hl%d 分%.1f x%.1f y%.1f v%.0f,%.0f st%d d%d 抱%d\n", nm, t + 1, (int)s.hl, z,
                        s.x + s.rx, s.y + s.ry, s.vx, s.vy, s.st, s.dashes, (int)s.hold);
            };
            if (f.size())
                p9("头名", z1, b1);
            if (nh)
                p9("抱着的头名", z2, b2);
        }
        lastn = f.size();
        mxn = std::max(mxn, lastn);
        stopT = t + 1;
        double q = (el() - t0);
        if (F("v", 0) && t % 10 == 9)
            fprintf(stderr, "t %d 状态 %zu 用 %.0f 秒\n", t + 1, f.size(), q);
        if (MM > 0)
            for (int L = lead; L <= lead + (trk ? 104 : 2); L++) {
                auto &v = mv[L - lead];
                if (v.empty())
                    continue;
                std::sort(v.begin(), v.end());
                int got = 0, nd9 = 0, nt9 = 0;
                for (auto &z : v) {
                    const S &hh = H.n[std::min<size_t>(f[z.second].s.igt + L, H.n.size() - 1)].s;
                    if (got >= (hh.st == DASH && hh.coph >= 1 && hh.coph <= 2 ? 3 * MM : MM))
                        break;
                    if (!mseen.insert(mix(exact(f[z.second], true), L)).second)
                        continue;
                    bool ok9 = tailOK(f[z.second], f[z.second].s.igt + L);
                    if (!ok9 && ++nd9 > std::max(1, MM / 4)) {
                        if (++nt9 >= 100)
                            break;
                        continue;
                    }
                    const S &s9 = f[z.second].s;
                    mg.push_back({f.bk.pin(f.rc[z.second]), s9.igt + L, s9.igt,
                                  z.first + (ok9 ? 0.f : 50.f) - (trk ? .1f * std::min(12, L - lead) : 0.f),
                                  s9.x + s9.rx, s9.y + s9.ry, s9.vx, s9.vy});
                    got += ok9;
                }
                v.clear();
            }
        if (q > budget || (stL && LSim::nst - st0 > stL))
            f.clear();
    };
    // 多个起点：上一间早出房的各种进房状态，一起往前推（igt 从 -早几帧 起，和人类的表对齐）
    std::vector<Node> roots;
    int maxL = 0;
    if (auto rf = get("roots")) {
        std::ifstream in(rf->s);
        std::string l;
        while (std::getline(in, l)) {
            roots.push_back(rootN(l));
            if (trk) {
                S &q9 = roots.back().s;
                q9.hl = (int8_t)std::min(120, std::max(0, -q9.igt - lead));
            }
            maxL = std::max(maxL, -roots.back().s.igt);
        }
    } else
        roots.push_back(n0);
    c.T = tgx + maxL;
    Result R;
    run(R, W, roots, c);
    std::vector<std::pair<double, size_t>> o;
    for (size_t i = 0; i < R.goals.size(); i++)
        o.push_back({gap(R.s(R.goals[i])) + .25 * oth(R.s(R.goals[i])), i});
    std::sort(o.begin(), o.end());
    if (F("chain", 0)) {
        std::vector<std::pair<double, size_t>> A, B, r;
        for (auto &z : o)
            (N - R.s(R.goals[z.second]).igt >= 1 ? A : B).push_back(z);
        size_t n = (size_t)F("n_out", 1500);
        std::vector<char> used(R.goals.size(), 0);
        auto put = [&](std::pair<double, size_t> z) {
            if (!used[z.second]) {
                used[z.second] = 1;
                r.push_back(z);
            }
        };
        if (c.nodash &&
            F("xcl", 1) !=
                0) {  // 不许冲刺：早几帧、出房的整数位置、留速大小和剩几帧、中立抓跳余量、脸朝哪边，这些不一样就算两类；大类先轮，每类先拿带速度的
            std::map<std::array<int, 5>, std::map<std::array<int, 4>, std::vector<std::pair<double, size_t>>>> K;
            for (auto &z : o) {
                const S &s = R.s(R.goals[z.second]);
                if (N - s.igt < 0)
                    continue;
                const int pp = vert ? s.x : s.y;
                const bool r = s.wrT > 0 && std::fabs(s.wr) > 1;
                K[{-(N - s.igt), (int)std::floor(pp / 4.), r ? (int)std::floor(s.wr / 24) : 99, s.wbT > 0 ? s.wbDir : 0,
                   s.face}][{pp, r ? (int)std::floor(s.wr / 4) : 99, r ? fr(s.wrT) : 0, s.wbT > 0 ? fr(s.wbT) : 0}]
                    .push_back({-std::fabs(vert ? VX(s) : s.vx), z.second});
            }
            std::vector<std::vector<std::pair<double, size_t>>> Q;
            for (auto &g : K) {
                std::vector<std::vector<std::pair<double, size_t>>> L;
                for (auto &f9 : g.second) {
                    std::sort(f9.second.begin(), f9.second.end());
                    L.push_back(f9.second);
                }
                std::stable_sort(L.begin(), L.end(), [](auto &x, auto &y) { return x[0].first < y[0].first; });
                std::vector<std::pair<double, size_t>> q;
                for (size_t k = 0; q.size() < 40; k++) {
                    bool any = false;
                    for (auto &l : L)
                        if (k < l.size())
                            q.push_back(l[k]), any = true;
                    if (!any)
                        break;
                }
                Q.push_back(q);
            }
            for (size_t k = 0; r.size() < n * 2 / 3; k++) {
                bool any = false;
                for (auto &q : Q)
                    if (k < q.size() && r.size() < n * 2 / 3)
                        put(q[k]), any = true;
                if (!any)
                    break;
            }
        }
        for (size_t i = 0; i < A.size() && i < n / 3; i++)
            put(A[i]);
        std::vector<std::pair<double, size_t>> v;
        for (auto &z : A) {
            auto &s = R.s(R.goals[z.second]);
            v.push_back({-(N - s.igt) * 1000. - sg * (vert ? s.vy : c.nodash ? VX(s) : s.vx), z.second});
        }
        std::sort(v.begin(), v.end());
        for (size_t i = 0; i < v.size() && i < n / 6; i++)
            put(v[i]);
        v.clear();
        for (auto &z : B) {
            auto &s = R.s(R.goals[z.second]);
            v.push_back({-sg * (vert       ? s.vy
                                : c.nodash ? VX(s)
                                           : s.vx) -
                             .5 * sg * (vert ? s.y + s.ry : s.x + s.rx),
                         z.second});
        }
        std::sort(v.begin(), v.end());
        for (size_t i = 0; i < v.size() && i < n / 6; i++)
            put(v[i]);
        for (size_t i = 0; i < B.size() && i < n / 6; i++)
            put(B[i]);
        uint64_t sd = 12345;
        for (size_t i = 0; i < n / 6 && o.size(); i++) {
            sd = mix(sd, i);
            put(o[sd % o.size()]);
        }
        o = r;
    } else if (W.evK) {
        std::map<int, std::vector<std::pair<double, size_t>>, std::greater<int>> K;
        for (auto &z : o)
            K[N - R.s(R.goals[z.second]).igt].push_back(z);
        std::vector<std::pair<double, size_t>> r;
        for (size_t i = 0; r.size() < o.size(); i++)
            for (auto &g : K)
                if (i < g.second.size())
                    r.push_back(g.second[i]);
        o = r;
    }  // 碰到剧情的：各种“早几帧”轮着来
    const int a9 = a + (get("roots") ? 0 : H.fz);
    auto outK = [&](int root, const std::vector<Act> &p) {
        Keys q = toKeys(W, roots[root], p, a9 ? kmask(k[a9 - 1]) : 0);
        q.insert(q.begin(), k.begin() + a, k.begin() + a9);
        return q;
    };
    int M = std::min<int>(F("n_out", 1500), o.size());
    std::map<int, int> cnt;
    for (auto &g : R.goals)
        cnt[N - R.s(g).igt]++;
    for (int i = 0; i < M; i++) {
        auto &g = R.goals[o[i].second];
        int root = 0;
        auto p = path(R, g.rec, &root);
        p.push_back(g.a);
        Keys q = outK(root, p);
        for (auto &z : q)
            z = anaStr(z);
        auto &s = R.s(g);
        fprintf(
            f,
            "{\"w\":%d,\"root\":%d,\"gap\":%.5f,\"oth\":%.3f,\"lead\":%d,\"exit\":[%.6f,%.6f,%.6f,%.6f],\"st\":%d,"
            "\"d\":%d,\"duck\":%d,\"dcd\":%d,\"varT\":%d,\"wrT\":%d,\"wr\":%.2f,\"dd\":[%.3f,%.3f],\"inputs\":%s}\n",
            wi, root, gap(s), oth(s), N - s.igt, s.x + s.rx, s.y + s.ry, s.vx, s.vy, s.st, s.dashes, s.duck, fr(s.dcd),
            fr(s.varT), fr(s.wrT), s.wr, s.ddx, s.ddy, inputs_json(compressK(q)).c_str());
    }
    std::sort(mg.begin(), mg.end(), [](const MG &a, const MG &b) { return a.o < b.o; });
    int MO = std::min<int>(mg.size(), (int)F("m_out", 600));
    for (int i = 0; i < MO; i++) {
        auto &z = mg[i];
        int root = 0;
        auto p = path(R, z.rec, &root);
        Keys q = outK(root, p);
        for (auto &z9 : q)
            z9 = anaStr(z9);
        fprintf(
            f,
            "{\"w\":%d,\"tau\":%d,\"off\":%.4f,\"root\":%d,\"lead\":%d,\"at\":[%.6f,%.6f,%.6f,%.6f],\"inputs\":%s}\n",
            wi, z.tau, z.o, root, z.tau - z.igt, z.x, z.y, z.vx, z.vy, inputs_json(compressK(q)).c_str());
    }
    printf(
        "{\"w\":%d,\"how\":\"%s\",\"good\":%d,\"merge\":%zu,\"moff\":%.3f,\"goals\":%zu,\"dup\":%ld,\"best\":%.4f,"
        "\"layers\":%d,\"maxw\":%zu,\"full\":%s,\"sec\":%.1f,\"steps\":%llu,\"leads\":{",
        wi, (how + (part.empty() ? "" : "；" + part)).c_str(), good, mg.size(), mg.empty() ? -1. : (double)mg[0].o,
        o.size(), dup.load(),
        [&] {
            double b = o.empty() ? -1. : 1e9;
            for (auto &z : o)
                b = std::min(b, gap(R.s(R.goals[z.second])));
            return b;
        }(),
        stopT, mxn, mxn >= (size_t)c.width ? "true" : "false", (el() - t0), (unsigned long long)(LSim::nst - st0));
    bool c1 = false;
    for (auto &z : cnt) {
        printf("%s\"%d\":%d", c1 ? "," : "", z.first, z.second);
        c1 = true;
    }
    printf("}}\n");

    return 0;
}
int main(int argc, char **argv) {
    JV J = jparse(read_file(argv[1]));
    auto F = [&](const char *k, double d) {
        auto p = J.get(k);
        return p ? (p->t == JV::BOOL ? (double)p->b : p->n) : d;
    };
    World W;
    {
        auto gx = [&](const JV &z) {
            if (auto r = z.get("rows"))
                for (auto &v : r->a)
                    if (v.a[0].n != 0) {
                        W.gxLo = std::min(W.gxLo, v.a[0].n);
                        W.gxHi = std::max(W.gxHi, v.a[0].n);
                    }
        };
        gx(J);
        if (auto ws = J.get("wins"))
            for (auto &w : ws->a)
                gx(w);
    }
    W.maxDash = (int)F("maxd", 1);
    W.core = F("core", 0) != 0;
    bool core = W.core;
    {
        auto ws = J.get("wins");
        W.xsOn = J.get("xs") || (ws && !ws->a.empty() && ws->a[0].get("xs"));
        W.fgOn = J.get("fg") || (ws && !ws->a.empty() && ws->a[0].get("fg"));
        W.bmOn = J.get("bf");
        if (ws)
            for (auto &w : ws->a)
                W.bmOn |= w.get("bf") != nullptr;
        W.gtOn = J.get("tg") || (ws && !ws->a.empty() && ws->a[0].get("tg"));
    }
    W.load(J["map"].s, J["room"].s);
    W.core = W.core || core;
    lite::setCP(W);
    Keys k = planKeys(J["plan"].s);
    FILE *f = fopen(argv[2], "w");
    int rc = 0;
    if (auto ws = J.get("wins")) {
        for (size_t i = 0; i < ws->a.size(); i++) {
            int r = window(J, ws->a[i], W, k, f, (int)i);
            if (r)
                printf("{\"w\":%d,\"err\":%d}\n", (int)i, r);
            fflush(stdout);
        }
    } else
        rc = window(J, JV(), W, k, f, 0);
    fclose(f);
    return rc;
}
