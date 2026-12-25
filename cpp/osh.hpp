// 大堂经理：窗口里的 osh（osh.py 写的）在这儿读，fp.cpp 只在几处各调一行。规则在 osh.inc
#pragma once
#include "seek.hpp"
// 一行：[x, y, 框的横向偏移, 状态, 冲的速度, 离镜头左边多远, 竖着追的速度, 协程还等多久, 协程第几步, 第几轮, 标记, 重新出现那段动画的计时, 第几张]；空的是还没出来
inline OSB osRow(const JV *q, double ta) {
    OSB o;
    o.ta = (float)ta;
    if (!q || q->a.size() < 13)
        return o;
    auto v = [&](int i) {
        return (float)q->a[i].num();
    };
    o.x = v(0);
    o.y = v(1);
    o.cx = v(2);
    o.st = (int8_t)v(3);
    o.spd = v(4);
    o.off = v(5);
    o.yap = v(6);
    o.wt = v(7);
    o.ph = (int8_t)v(8);
    o.ai = (int8_t)v(9);
    o.fl = (uint8_t)v(10);
    o.an = v(11);
    o.af = (int8_t)v(12);
    return o;
}
template <class G>
inline void oshWorld(World &W, const G &get) {
    W.osS = false;
    S::OS = false;
    auto q = get("osh");
    if (q && W.spx.on && !W.skN && !getenv("OSOFF")) {
        W.osS = true;
        W.osM = q->get("m")->n != 0;
        W.osE = osRow(q->get("e"), q->get("ta")->a[0].num());
        W.osA = osRow(q->get("a"), q->get("ta")->a[1].num());
        W.osC.clear();
        for (auto &z : q->get("tc")->a)
            W.osC.push_back((float)z.num());
        W.osG = R{0, 0, 0, 0};
        if (auto g = q->get("tg"))
            if (g->a.size() == 4)
                W.osG = R{(float)g->a[0].n, (float)g->a[1].n, (float)g->a[2].n, (float)g->a[3].n};
    }
    lite::setCP(W);
}
inline void oshState(S &s, const World &W, int k) {
    if (!W.osS)
        return;
    const float t = s.os9.tr;
    s.os9 = k ? W.osA : W.osE;
    s.os9.tr = t;
}  // k = 0 进房那一刻，1 窗口起点；慢动作倍率是读人物状态时带进来的
// 连间搜索的起点（上一间早 L 帧出房）：他换房一开始就在新的一间里等着，站的高度看人出房时多高；时钟早 L 帧
inline void oshRoot(S &s, const World &W, int L, float y0) {
    if (!W.osS)
        return;
    s.os9 = W.osA;
    s.os9.tr = 1.f;
    s.os9.ta -= L * 0.0166667f;
    if (s.os9.st == 4 && (s.os9.fl & LSim::OON))
        s.os9.y = std::max(W.bt + 8.f, std::min(W.bb - 8.f, s.os9.y + LSim::pcY(s) - y0));
}
// 对拍用：和人类那一遍录的比，第一处不一样打印出来
inline bool osCheck(const S &s, const World &W) {
    if (W.osT.empty())
        return true;
    const int r = s.igt - s.t0 + W.skOff;
    if (r < 0 || r >= (int)W.osT.size())
        return true;
    auto &q = W.osT[r];
    auto &o = s.os9;
    const bool on = o.fl & LSim::OON;
    if (!on && !q.id)
        return true;
    const bool ok = on && std::fabs(o.x - q.x) + std::fabs(o.y - q.y) < 2e-2f && o.st == q.st % 10 &&
                    std::fabs(o.cx - q.cx) < 1e-2f && ((o.fl & LSim::ORS) != 0) == (q.st >= 10) &&
                    ((o.fl & LSim::OCO) != 0) == q.on;
    if (!ok)
        fprintf(stderr,
                "大堂经理 第 %d 帧：模型 %.4f %.4f 框%.3f st%d 标%d 冲%.2f 偏%.3f 等%.4f 步%d 倍率%.4f 镜头%.3f｜真 "
                "%.4f %.4f 框%.3f st%d 碰%d\n",
                s.igt, o.x, o.y, o.cx, o.st, o.fl, o.spd, o.off, o.wt, o.ph, o.tr, s.cmx, q.x, q.y, q.cx, q.st,
                (int)q.on);
    return ok;
}
// 合并时比：他的状态、位置差多少，折成分。真正合不合得上，照抄后文放一遍才知道（tailOK）
inline double oshDiff(const World &W, const S &s, const S &h) {
    if (!W.osS)
        return 0;
    auto &a = s.os9, &b = h.os9;
    if (!((a.fl | b.fl) & LSim::OON))
        return 0;
    if (a.st != b.st)
        return .5;
    const double p = std::fabs(a.x - b.x) + std::fabs(a.y - b.y);
    return std::min(.5, p * .015 + std::fabs(a.wt - b.wt) * 2 + std::fabs(a.tr - b.tr));
}
