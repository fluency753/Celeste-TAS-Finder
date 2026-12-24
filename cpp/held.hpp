// 拿在手里的东西（水母、西奥）、浮空块、星星块、闪电、冲刺开关、太空房：窗口里要读的都在这儿读（ht/held.py 写的那些键），fp.cpp 只在几处各调一行
#pragma once
#include "beam2.hpp"
using namespace lite;
using beam2::Node;

// 世界那边：水母几只、镜头上沿、闪电、怪往哪边冲。返回窗口起点是从进房起的第几行（这些表都从进房那一刻起）
template <class G>
inline int heldWorld(World &W, const G &get) {
    if (auto q = get("gld"))
        W.glN = std::min<int>(2, std::max(q->a[0].a.size(), q->a[1].a.size()));
    lite::setCP(W);
    auto rows = [](const std::string &f, const std::function<void(std::stringstream &)> &g) {
        std::ifstream in(f);
        std::string l;
        while (std::getline(in, l)) {
            std::stringstream s(l);
            g(s);
        }
    };
    if (auto q = get("spc"))
        for (auto &z : q->a)
            W.spT.push_back((int)z.n);
    if (auto q = get("lt"))
        rows(q->s, [&](std::stringstream &g) {
            std::vector<R> v;
            float x, y, w, h;
            while (g >> x >> y >> w >> h)
                v.push_back({x, y, w, h});
            W.ltT.push_back(v);
        });
    if (auto q = get("skd"))
        rows(q->s, [&](std::stringstream &g) {
            std::vector<int8_t> v;
            int d;
            while (g >> d)
                v.push_back((int8_t)d);
            W.skD.push_back(v);
        });
    auto h = get("ho");
    W.hOff = h ? (int)h->n : 0;
    return W.hOff;
}
// 浮空块每块一行：[原位 x, y, yLerp, sinkTimer, sineWave, dashEase, 方向 x, y, 离原位几像素 x, y, 零头 x, y]；前 8 样只有组长的管用，后 4 样用来认出上一帧没跟上的块
inline void loadFg(S &s, const World &W, const JV &z) {
    auto fnd = [&](int i) {
        auto &r = W.fgp[i].r;
        for (auto &q : z.a)
            if (std::fabs(r.x - q.a[0].n) + std::fabs(r.y - q.a[1].n) < .5)
                return &q;
        return (const JV *)nullptr;
    };
    for (int g = 0, nl = 0; g < W.fgN && g < 14; g++) {
        auto q = fnd(W.fgr[g].first);
        if (!q)
            continue;
        auto &f = s.fg[g];
        f.yl = (float)q->a[2].n;
        f.sk = (float)q->a[3].n;
        f.sw = (float)q->a[4].n;
        f.de = (float)q->a[5].n;
        f.dx = (int8_t)q->a[6].n;
        f.dy = (int8_t)q->a[7].n;
        float yo = LSim::fgV(f);
        f.px = yo * f.dx * 8.f;
        f.py = LSim::fgY(f, yo * f.dy * 8.f);
        f.ox = (int16_t)rnd(f.px);
        f.oy = (int16_t)rnd((float)f.py);
        for (int i = W.fgr[g].first; i < W.fgr[g].second; i++)
            if (auto p = W.fgp[i].jt ? nullptr : fnd(i)) {
                double ex = p->a[8].n + p->a[10].n, ey = p->a[9].n + p->a[11].n;
                if (std::fabs(ex - f.px) + std::fabs(ey - f.py) < .02) {
                    if (i == W.fgr[g].first) {
                        f.ox = (int16_t)p->a[8].n;
                        f.oy = (int16_t)p->a[9].n;
                    }
                } else if (nl < 3) {
                    auto &l = s.fgl[nl++];
                    l.i = (int8_t)i;
                    l.ox = (int16_t)p->a[8].n;
                    l.oy = (int16_t)p->a[9].n;
                    l.px = (float)ex;
                    l.py = ey;
                }
            }
    }
}
// 状态那边：k = 0 进房那一刻，1 窗口起点
template <class G>
inline void heldState(S &s, const World &W, const G &get, int k) {
    if (auto z = get("mdl"))
        s.mdl = z->a[k].n != 0;
    if (auto z = get("fg"))
        loadFg(s, W, z->a[k]);
    if (k)
        if (auto z = get("ds"))
            for (auto &q : z->a)
                for (size_t i = 0; i < W.dsw.size(); i++)
                    if (std::fabs(W.dsw[i].r.x - q.a[0].n) + std::fabs(W.dsw[i].r.y - q.a[1].n) < 1) {
                        if (q.a[2].n != 0)
                            s.dsp |= 1 << i;
                        else if (W.dsw[i].dy > 0) {
                            s.dso = (float)q.a[3].n;
                            s.dsv = (float)q.a[4].n;
                            s.dsi = (int8_t)i;
                            s.dsm |= (rnd(s.dso) & 3) << (2 * i);
                        }
                    }
    if (auto q = get("ani")) {
        auto &z = q->a[k].a;
        s.ca = (int8_t)z[0].n;
        s.caF = (int8_t)z[1].n;
        s.caT = (float)z[2].n;
        s.scaleY = (float)z[3].n;
    }
    int i = 0;
    if (auto gl = get("gld"))
        for (auto &q : gl->a[k].a) {
            if (i >= 2)
                break;
            auto &g = s.gl[i];
            float v[20];
            for (int j = 0; j < 20; j++)
                v[j] = (float)q.a[j].n;
            g.ph = (int8_t)v[0];
            g.x = v[1];
            g.y = v[2];
            g.rx = v[3];
            g.ry = v[4];
            g.vx = v[5];
            g.vy = v[6];
            g.cT = v[7];
            g.gT = v[8];
            g.nT = v[9];
            g.fT = v[10];
            g.px = v[11];
            g.py = v[12];
            g.cx = v[13];
            g.cy = v[14];
            g.lx = v[15];
            g.ly = v[16];
            g.lT = v[17];
            g.bc = v[18];
            if (g.ph == 2) {
                s.gh = (int8_t)i;
                s.hold = true;
                s.tx = g.x;
                s.ty = g.y;
            }
            i++;
        }
}
// 搜索时比状态：手里拿的和人类那一刻不一样，算“该做的还没做”；没拿着的水母、西奥离人类那一遍多远，浮空块差几像素，折成分
inline int heldMiss(const S &s, const S &h) {
    return s.hold != h.hold || (h.hold && s.gh != h.gh);
}
inline double heldDiff(const World &W, const S &s, const S &h) {
    double d = 0;
    if (h.th && !h.hold)
        d += std::min(2., (std::fabs(s.tx + s.trx - h.tx - h.trx) + std::fabs(s.ty + s.try_ - h.ty - h.try_)) * .1 +
                              (std::fabs(s.tvx - h.tvx) + std::fabs(s.tvy - h.tvy)) * .005);
    for (int i = 0; i < W.glN && i < 2; i++) {
        auto &a = s.gl[i], &b = h.gl[i];
        d += a.ph != b.ph ? .7
             : b.ph == 1 ? std::min(1.5, (std::fabs(a.x + a.rx - b.x - b.rx) + std::fabs(a.y + a.ry - b.y - b.ry)) * .1)
                         : 0;
    }
    for (int g = 0; g < W.fgN && g < 14; g++)
        d += std::min(1., std::fabs(s.fg[g].py - h.fg[g].py) * .2 + std::fabs(s.fg[g].px - h.fg[g].px) * .2);
    return d;
}
// 乱按对拍：traces 里每串按键走一遍，逐帧打印
template <class G>
inline bool heldTraces(const World &W, const G &get, const Node &n0, unsigned pm0) {
    auto ts = get("traces");
    if (!ts)
        return false;
    for (auto &q : ts->a) {
        Node n = n0;
        unsigned pm = pm0;
        LSim m(W);
        std::vector<std::string> in;
        for (auto &z : q.a)
            in.push_back(z.s);
        printf("#\n");
        for (auto &z : expandK(in)) {
            m.step(n.s, toInK(z, pm));
            pm = kmask(z);
            auto &s = n.s;
            const S::GL *g = nullptr;
            for (auto &w : s.gl)
                if (w.ph == 1) {
                    g = &w;
                    break;
                }
            bool t = s.th || s.hold;
            printf("%d %.4f %.4f %.3f %.3f %d %d %d %d %d %d | %.4f %.4f %.3f %.3f\n", s.igt, s.x + s.rx, s.y + s.ry,
                   s.vx, s.vy, s.st, s.dashes, s.og, s.exit, s.dead, s.hold,
                   t   ? s.tx
                   : g ? g->x + g->rx
                       : 0.f,
                   t   ? s.ty
                   : g ? g->y + g->ry
                       : 0.f,
                   s.th ? s.tvx
                   : g  ? g->vx
                        : 0.f,
                   s.th ? s.tvy
                   : g  ? g->vy
                        : 0.f);
            if (W.casN && getenv("CASP")) {
                auto &c = s.cs;
                printf("$ %.9g %d %d %d", c.bt, c.bi, c.ci, c.fl);
                for (int i = 0; i < W.casN; i++)
                    printf(" %d",
                           (c.on >> i & 1) | (c.o1 >> i & 1) << 1 | (c.o2 >> i & 1) << 2 | (c.low >> i & 1) << 3);
                printf("\n");
            }
            if (getenv("SKP")) {
                printf("$");
                for (int i = 0; i < W.skN && W.skS; i++) {
                    auto &k = s.sk9.k[i];
                    printf(" %d %.4f %.4f %d", i, k.x + k.rx, k.y + k.ry, k.fl & 32 ? -1 : k.st);
                }
                printf(" |");
                for (size_t i = 0; i < W.gates.size(); i++)
                    printf(" %.0f %.0f %.0f", W.gates[i].x, W.gates[i].y, s.g[i].h);
                printf(" | %d %.6f\n", s.dsp, W.skS ? s.sk9.tr : 1.f);
            }
            if (s.dead || s.exit)
                break;
        }
    }
    return true;
}
