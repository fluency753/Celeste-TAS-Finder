// 雪球：窗口里的 snb（ext.py 写的）在这儿读，fp.cpp 只在几处各调一行。规则在 snow.inc
#pragma once
#include "osh.hpp"
// 一行：[x, 中心高, 正弦走到哪, 等了多久, 碰不碰得到, y]；空的是还没出来；[1] 是下一帧出来
inline SNB snRow(const JV *q) {
    SNB o;
    if (!q || q->a.empty())
        return o;
    if (q->a.size() < 6) {
        o.fl = LSim::NPD;
        return o;
    }
    auto v = [&](int i) {
        return (float)q->a[i].num();
    };
    o.x = v(0);
    o.ay = v(1);
    o.sc = v(2);
    o.rt = v(3);
    o.fl = LSim::NON | (v(4) != 0 ? LSim::NCO : 0);
    o.y = v(5);
    return o;
}
template <class G>
inline void snowWorld(World &W, const G &get) {
    W.snS = false;
    S::SN9 = false;
    auto q = get("snb");
    if (q && W.spx.on && !W.skN && !W.osS && !W.pfN && !getenv("SNOFF")) {
        W.snS = true;
        W.snE = snRow(q->get("e"));
        W.snA = snRow(q->get("a"));
    }
    lite::setCP(W);
}
inline void snowState(S &s, const World &W, int k) {
    if (W.snS)
        s.sn9 = k ? W.snA : W.snE;
}
// 对拍用：和底稿录的表比；差了就不能用这一套
inline bool snCheck(const S &s, const World &W) {
    if (W.snT.empty())
        return true;
    const int r = s.igt - s.t0 + W.bsOff;
    if (r < 0 || r >= (int)W.snT.size() || s.exit)
        return true;
    auto &q = W.snT[r];
    auto &o = s.sn9;
    const bool on = (o.fl & (LSim::NON | LSim::NCO)) == (LSim::NON | LSim::NCO);
    if (!q.id)
        return !on;
    return (o.fl & LSim::NON) && std::fabs(o.x - q.x) + std::fabs(o.y - q.y) < 2e-2f;
}
// 合并时比：还在人前面、碰得到的，差多少像素折成分
inline double snowDiff(const World &W, const S &s, const S &h) {
    if (!W.snS)
        return 0;
    auto &a = s.sn9, &b = h.sn9;
    const int f = LSim::NON | LSim::NCO;
    const bool x = (a.fl & f) == f && a.x > s.x - 24, y = (b.fl & f) == f && b.x > h.x - 24;
    if (!x && !y)
        return 0;
    if (x != y)
        return .3;
    return std::min(.5, (std::fabs(a.x - b.x) + std::fabs(a.y - b.y)) * .015);
}
